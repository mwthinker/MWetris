#include "settings.h"

#include "ui/controlspresenter.h"
#include "ui/imguiextra.h"
#include "ui/theme.h"
#include "audio/audioengine.h"

#include <IconsFontAwesome6.h>
#include <sdl/color.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <string>

namespace app::ui::scene {

	namespace {
		bool drawResetButton(const char* id) {
			ImGui::PushID(id);
			ImGui::PushFont(Configuration::getInstance().getImGuiDefaultFont(), 0.f);
			const bool reset = ImGui::SmallButton(ICON_FA_ARROW_ROTATE_LEFT);
			ImGui::PopFont();
			if (ImGui::IsItemHovered()) {
				ImGui::PushFont(Configuration::getInstance().getImGuiRegularSmallFont(), 0.f);
				ImGui::SetTooltip("Restore default");
				ImGui::PopFont();
			}
			ImGui::PopID();
			return reset;
		}

		void settingsTable(const char* id, std::invocable auto&& content) {
			const float scale = ImGui::GetUiScale();
			if (ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_PadOuterX)) {
				ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 165.f * scale);
				ImGui::TableSetupColumn("Control", ImGuiTableColumnFlags_WidthStretch);
				ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, 36.f * scale);
				content();
				ImGui::EndTable();
			}
		}

		template<typename T>
		void settingRow(const char* label, T& value, const T* defaultValue, std::invocable auto&& control) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(label);
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::PushID(label);
			control();
			ImGui::PopID();
			ImGui::TableNextColumn();
			if (defaultValue && value != *defaultValue && drawResetButton(label)) {
				value = *defaultValue;
			}
		}

		template<typename T, typename A, typename B>
		void pairedRow(const char* label, T& settings, const T* defaults, A T::*first, B T::*second, std::invocable<A&, B&> auto&& control) {
			std::pair values{settings.*first, settings.*second};
			const std::pair baseline = defaults ? std::pair{defaults->*first, defaults->*second} : values;
			settingRow(label, values, defaults ? &baseline : nullptr, [&]() {
				control(values.first, values.second);
			});
			settings.*first = values.first;
			settings.*second = values.second;
		}

		bool colorEdit(const char* label, sdl::Color& color) {
			ImVec4 value = color;
			bool changed = ImGui::ColorEdit4(label, &value.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs);
			if (changed) {
				color = sdl::Color{value.x, value.y, value.z, value.w};
			}
			return changed;
		}

		void restartOnlyLabel() {
			ImGui::SameLine();
			ImGui::SecondaryText("(restart required)");
		}

		void aiCombo(const char* label, std::string& selected, const std::vector<Configuration::AiDefinition>& definitions) {
			ImGui::ComboScoped(label, selected.c_str(), [&]() {
				auto drawOption = [&](const std::string& name) {
					bool isSelected = selected == name;
					if (ImGui::Selectable(name.c_str(), isSelected)) {
						selected = name;
					}
					if (isSelected) {
						ImGui::SetItemDefaultFocus();
					}
				};
				for (const auto& definition : definitions) {
					drawOption(definition.name);
				}
			});
		}

	}

	Settings::Settings(std::shared_ptr<ControlsPresenter> controlsPresenter, std::shared_ptr<app::audio::AudioEngine> audioEngine, std::function<void()> requestRestart)
		: controlsPresenter_{std::move(controlsPresenter)}
		, audioEngine_{std::move(audioEngine)}
		, requestRestart_{std::move(requestRestart)} {
	}

	void Settings::switchedTo(const SceneData&) {
		page_ = Page::General;
		defaults_.reset();
		defaultsError_.clear();
		error_.clear();
		restartReasons_.clear();
		auto defaults = Configuration::getInstance().getDefaultEditableSettings();
		if (defaults) {
			defaults_ = std::move(*defaults);
		} else {
			defaultsError_ = defaults.error();
		}
		try {
			committed_ = Configuration::getInstance().getEditableSettings();
			for (auto& name : committed_.activeAiNames) {
				bool exists = std::ranges::find(committed_.ais, name, &Configuration::AiDefinition::name) != committed_.ais.end();
				if (!exists) {
					name = "Default";
				}
			}
			draft_ = committed_;
			syncAiBaselines();
			loaded_ = true;
		} catch (const std::exception& exception) {
			error_ = exception.what();
			loaded_ = false;
		}
	}

	void Settings::switchedFrom() {
		if (loaded_ && audioEngine_) audioEngine_->previewSettings(committed_);
		committed_ = {};
		draft_ = {};
		aiBaselines_.clear();
		defaults_.reset();
		defaultsError_.clear();
		error_.clear();
		restartReasons_.clear();
		loaded_ = false;
	}

	ImVec2 Settings::getSize() const {
		return {860.f, 760.f};
	}

	void Settings::drawAiSelectors() {
		ImGui::SeparatorText("AI players");
		const auto* defaults = defaults_ ? &*defaults_ : nullptr;
		settingsTable("AI player settings", [&]() {
			for (int index = 0; index < std::ssize(draft_.activeAiNames); ++index) {
				auto label = "AI " + std::to_string(index + 1);
				settingRow(label.c_str(), draft_.activeAiNames[index], defaults ? &defaults->activeAiNames[index] : nullptr, [&]() {
					aiCombo("##Value", draft_.activeAiNames[index], draft_.ais);
				});
			}
		});
	}

	void Settings::drawColorSchemeSelector() {
		auto schemes = Configuration::getColorSchemes();
		auto selected = std::ranges::find(schemes, draft_.board.colorScheme, &Configuration::ColorSchemeInfo::id);
		const char* preview = selected == schemes.end() ? "Custom" : selected->name.data();

		settingsTable("Color scheme setting", [&]() {
			auto baseline = defaults_ ? defaults_->board : draft_.board;
			baseline.borderSize = draft_.board.borderSize;
			baseline.showDownBlock = draft_.board.showDownBlock;
			baseline.effects = draft_.board.effects;
			settingRow("Color scheme", draft_.board, defaults_ ? &baseline : nullptr, [&]() {
				ImGui::ComboScoped("##Value", preview, [&]() {
					for (const auto& scheme : schemes) {
						bool isSelected = draft_.board.colorScheme == scheme.id;
						if (ImGui::Selectable(scheme.name.data(), isSelected)) {
							Configuration::applyColorScheme(draft_.board, scheme.id);
						}
						if (isSelected) {
							ImGui::SetItemDefaultFocus();
						}
					}
				});
			});
		});
		ImGui::SecondaryText("Individual color changes create a Custom scheme.");
	}

	void Settings::drawAppearanceSettings() {
		const auto* defaults = defaults_ ? &*defaults_ : nullptr;
		ImGui::SeparatorText("Board");
		drawColorSchemeSelector();
		using Board = Configuration::BoardSettings;
		settingsTable("Board settings", [&]() {
			settingRow("Border size", draft_.board.borderSize, defaults ? &defaults->board.borderSize : nullptr, [&]() {
				ImGui::SliderFloat("##Value", &draft_.board.borderSize, 0.f, 20.f, "%.1f px", ImGuiSliderFlags_AlwaysClamp);
			});
			pairedRow("Ghost block", draft_.board, defaults ? &defaults->board : nullptr, &Board::showDownBlock, &Board::downBlockColor, [](bool& enabled, sdl::Color& color) {
				ImGui::Checkbox("Enabled", &enabled);
				if (enabled) {
					ImGui::SameLine();
					colorEdit("Color", color);
				}
			});
		});
		ImGui::SeparatorText("Effects");
		settingsTable("Board effects settings", [&]() {
			auto effect = [&](const char* label, bool BoardEffectsSettings::*member) {
				auto& value = draft_.board.effects.*member;
				settingRow(label, value, defaults ? &(defaults->board.effects.*member) : nullptr, [&]() {
					ImGui::Checkbox("##Value", &value);
				});
			};
			effect("Hard drop trails", &BoardEffectsSettings::hardDropTrails);
			effect("Line clear flashes", &BoardEffectsSettings::lineClearFlashes);
			effect("Line clear particles", &BoardEffectsSettings::lineClearParticles);
		});
		drawColors();
		draft_.board.colorScheme = Configuration::detectColorScheme(draft_.board);
	}

	void Settings::drawAudioSettings() {
		ImGui::SeparatorText("Audio");
		using Audio = Configuration::AudioSettings;
		settingsTable("Audio settings", [&]() {
			const auto* defaults = defaults_ ? &defaults_->audio : nullptr;
			auto channel = [](bool& enabled, float& volume) {
				ImGui::Checkbox("##Enabled", &enabled);
				ImGui::SameLine();
				ImGui::SetNextItemWidth(-FLT_MIN);
				float percent = volume * 100.f;
				if (ImGui::SliderFloat("##Volume", &percent, 0.f, 100.f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) {
					volume = percent / 100.f;
				}
			};
			pairedRow("Master", draft_.audio, defaults, &Audio::masterEnabled, &Audio::masterVolume, channel);
			pairedRow("Music", draft_.audio, defaults, &Audio::musicEnabled, &Audio::musicVolume, channel);
			pairedRow("Effects", draft_.audio, defaults, &Audio::effectsEnabled, &Audio::effectsVolume, channel);
		});
		if (audioEngine_) {
			ImGui::SecondaryText("%s", audioEngine_->getStatus().data());
		}
	}

	void Settings::drawCustomAis() {
		if (!ImGui::SemiBoldCollapsingHeader("AI definitions")) {
			return;
		}
		for (int index = 0; index < std::ssize(draft_.ais); ++index) {
			auto& definition = draft_.ais[index];
			auto& baseline = aiBaselines_[index];
			ImGui::PushID(index);
			ImGui::PushFont(Configuration::getInstance().getImGuiSemiBoldFont(), 0.f);
			ImGui::SeparatorText(definition.name.empty() ? "Unnamed AI" : definition.name.c_str());
			ImGui::PopFont();
			if (index != 0) {
				ImGui::InputText("Name", &definition.name);
			}
			constexpr float weightStep = 0.1f;
			ImGui::BeginDisabled(index == 0);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("Search depth");
			ImGui::SameLine();
			ImGui::PushID("Search depth");
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2.f * ImGui::GetUiScale(), ImGui::GetStyle().ItemSpacing.y});
			auto depthButton = [&](int depth) {
				const bool selected = definition.depth == depth;
				if (selected) {
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
					ImGui::PushStyleColor(ImGuiCol_Text, theme::Success.toImU32());
				}
				if (ImGui::Button(std::to_string(depth).c_str(), {40.f * ImGui::GetUiScale(), 0.f})) {
					definition.depth = depth;
				}
				if (selected) {
					ImGui::PopStyleColor(2);
				}
			};
			depthButton(1);
			ImGui::SameLine();
			depthButton(2);
			ImGui::PopStyleVar();
			ImGui::PopID();
			if (ImGui::BeginTable("Weights", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings)) {
				auto inputWeight = [&](const char* label, float& value) {
					ImGui::TableNextColumn();
					ImGui::TextUnformatted(label);
					ImGui::SetNextItemWidth(-FLT_MIN);
					ImGui::PushID(label);
					ImGui::InputScalar("##Value", ImGuiDataType_Float, &value, &weightStep);
					ImGui::PopID();
				};
				inputWeight("Landing height", definition.weights.landingHeight);
				inputWeight("Eroded pieces", definition.weights.erodedPieces);
				inputWeight("Row transitions", definition.weights.rowTransitions);
				inputWeight("Column transitions", definition.weights.columnTransitions);
				inputWeight("Holes", definition.weights.holes);
				inputWeight("Cumulative wells", definition.weights.cumulativeWells);
				inputWeight("Hole depth", definition.weights.holeDepth);
				inputWeight("Four-line clear", definition.weights.fourLineClear);
				inputWeight("Non-Tetris clear", definition.weights.nonTetrisClear);
				inputWeight("Tetris well depth", definition.weights.tetrisWellDepth);
				inputWeight("Tetris-ready cells", definition.weights.tetrisReadyCells);
				inputWeight("Well obstructions", definition.weights.wellObstructions);
				inputWeight("Top-out risk", definition.weights.topOutRisk);
				ImGui::EndTable();
			}
			ImGui::EndDisabled();
			bool inUse = std::ranges::find(draft_.activeAiNames, definition.name) != draft_.activeAiNames.end();
			bool removed = false;
			ImGui::BeginDisabled(index == 0 || inUse);
			if (ImGui::MediumButton(baseline ? "Delete" : "Discard")) {
				draft_.ais.erase(draft_.ais.begin() + index);
				aiBaselines_.erase(aiBaselines_.begin() + index);
				--index;
				removed = true;
			}
			ImGui::EndDisabled();
			if (removed) {
				ImGui::PopID();
				continue;
			}
			if (index == 0) {
				ImGui::SameLine();
				ImGui::SecondaryText("The default AI cannot be edited or deleted.");
			} else if (inUse) {
				ImGui::SameLine();
				ImGui::SecondaryText("Remap active AI slots before removing.");
			}
			if (baseline && definition != *baseline) {
				ImGui::SameLine();
				if (ImGui::MediumButton("Revert changes")) {
					for (auto& activeName : draft_.activeAiNames) {
						if (activeName == definition.name) {
							activeName = baseline->name;
						}
					}
					definition = *baseline;
				}
			}
			ImGui::PopID();
		}
		if (ImGui::MediumButton("Add custom AI")) {
			std::string name{"Custom AI"};
			for (int suffix = 2; std::ranges::find(draft_.ais, name, &Configuration::AiDefinition::name) != draft_.ais.end(); ++suffix) {
				name = "Custom AI " + std::to_string(suffix);
			}
			draft_.ais.push_back({
				.name = std::move(name),
				.weights = {
					.landingHeight = -0.4f,
					.holes = -1.f,
					.cumulativeWells = 0.f,
					.holeDepth = 0.f,
				},
				.depth = 1,
			});
			aiBaselines_.push_back(std::nullopt);
		}
	}

	void Settings::syncAiBaselines() {
		aiBaselines_.clear();
		for (const auto& definition : draft_.ais) {
			auto saved = std::ranges::find(committed_.ais, definition.name, &Configuration::AiDefinition::name);
			if (saved == committed_.ais.end()) {
				aiBaselines_.push_back(std::nullopt);
			} else {
				aiBaselines_.push_back(*saved);
			}
		}
	}

	void Settings::drawGeneralSettings() {
		using Window = Configuration::WindowSettings;
		auto& window = draft_.window;
		const auto* defaults = defaults_ ? &defaults_->window : nullptr;
		ImGui::SeparatorText("Window");
		settingsTable("Dimensions", [&]() {
			auto dimensions = [](int& width, int& height) {
				const float fieldWidth = std::min(110.f * ImGui::GetUiScale(),
					(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("xpx").x - 3.f * ImGui::GetStyle().ItemSpacing.x) / 2.f);
				ImGui::SetNextItemWidth(fieldWidth);
				ImGui::InputInt("##Width", &width, 0);
				ImGui::SameLine();
				ImGui::TextUnformatted("x");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(fieldWidth);
				ImGui::InputInt("##Height", &height, 0);
				ImGui::SameLine();
				ImGui::TextUnformatted("px");
			};
			pairedRow("Window size", window, defaults, &Window::width, &Window::height, dimensions);
			pairedRow("Minimum size", window, defaults, &Window::minWidth, &Window::minHeight, dimensions);
		});
		window.width = std::clamp(window.width, 320, 7680);
		window.height = std::clamp(window.height, 320, 4320);
		window.minWidth = std::clamp(window.minWidth, 200, 7680);
		window.minHeight = std::clamp(window.minHeight, 200, 4320);

		const int columns = ImGui::GetContentRegionAvail().x >= 510.f * ImGui::GetUiScale() ? 2 : 1;
		if (ImGui::BeginTable("Window behavior", columns, ImGuiTableFlags_SizingStretchSame)) {
			auto option = [&](const char* label, bool Window::*member) {
				ImGui::TableNextColumn();
				ImGui::Checkbox(label, &(window.*member));
				if (defaults && window.*member != defaults->*member) {
					ImGui::SameLine();
					if (drawResetButton(label)) {
						window.*member = defaults->*member;
					}
				}
			};
			option("Resizable", &Window::resizable);
			option("Window border", &Window::bordered);
			option("Start maximized", &Window::maximized);
			option("Drag window", &Window::moveWindowByHoldingDownMouse);
			option("Fullscreen on double-click", &Window::fullscreenOnDoubleClick);
			option("Pause on focus loss", &Window::pauseOnLostFocus);
			ImGui::EndTable();
		}

		ImGui::SeparatorText("Rendering");
		settingsTable("Rendering settings", [&]() {
			settingRow("UI scale", window.uiScale, defaults ? &defaults->uiScale : nullptr, [&]() {
				ImGui::SliderFloat("##Value", &window.uiScale, 0.5f, 2.f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
			});
			settingRow("VSync", window.vsync, defaults ? &defaults->vsync : nullptr, [&]() {
				ImGui::Checkbox("##Value", &window.vsync);
				restartOnlyLabel();
			});
			settingRow("Limit FPS", window.limitFps, defaults ? &defaults->limitFps : nullptr, [&]() {
				ImGui::Checkbox("##Value", &window.limitFps);
			});
		});
	}

	void Settings::drawColors() {
		const auto* defaults = defaults_ ? &*defaults_ : nullptr;
		if (ImGui::SemiBoldCollapsingHeader("Board colors")) {
			settingsTable("Graphics board settings", [&]() {
				auto color = [&](const char* label, sdl::Color& value, const sdl::Color* defaultValue) {
					settingRow(label, value, defaultValue, [&]() { colorEdit("##Value", value); });
				};
				color("Board border", draft_.board.borderColor, defaults ? &defaults->board.borderColor : nullptr);
				color("Start area", draft_.board.startAreaColor, defaults ? &defaults->board.startAreaColor : nullptr);
				color("Outer squares", draft_.board.outerSquareColor, defaults ? &defaults->board.outerSquareColor : nullptr);
				color("Inner squares", draft_.board.innerSquareColor, defaults ? &defaults->board.innerSquareColor : nullptr);
				color("Player card", draft_.board.playerCardBackgroundColor, defaults ? &defaults->board.playerCardBackgroundColor : nullptr);
				color("Player card border", draft_.board.playerCardBorderColor, defaults ? &defaults->board.playerCardBorderColor : nullptr);
				color("Sidebar", draft_.board.sidebarBackgroundColor, defaults ? &defaults->board.sidebarBackgroundColor : nullptr);
				color("Sidebar border", draft_.board.sidebarBorderColor, defaults ? &defaults->board.sidebarBorderColor : nullptr);
				color("Next preview", draft_.board.previewBackgroundColor, defaults ? &defaults->board.previewBackgroundColor : nullptr);
				color("Next preview border", draft_.board.previewBorderColor, defaults ? &defaults->board.previewBorderColor : nullptr);
				color("Player text", draft_.board.playerCardTextColor, defaults ? &defaults->board.playerCardTextColor : nullptr);
			});
		}

		if (ImGui::SemiBoldCollapsingHeader("Interface colors")) {
			settingsTable("Appearance settings", [&]() {
				auto color = [&](const char* label, sdl::Color& value, const sdl::Color* defaultValue) {
					settingRow(label, value, defaultValue, [&]() { colorEdit("##Value", value); });
				};
				color("Heading text", draft_.appearance.labelTextColor, defaults ? &defaults->appearance.labelTextColor : nullptr);
				color("Button text", draft_.appearance.buttonTextColor, defaults ? &defaults->appearance.buttonTextColor : nullptr);
				color("Button background", draft_.appearance.buttonBackgroundColor, defaults ? &defaults->appearance.buttonBackgroundColor : nullptr);
				color("Button hover", draft_.appearance.buttonHoverColor, defaults ? &defaults->appearance.buttonHoverColor : nullptr);
				color("Button active", draft_.appearance.buttonFocusColor, defaults ? &defaults->appearance.buttonFocusColor : nullptr);
				color("Button border", draft_.appearance.buttonBorderColor, defaults ? &defaults->appearance.buttonBorderColor : nullptr);
			});
		}

	}

	void Settings::drawNetworkSettings() {
		const auto* defaults = defaults_ ? &defaults_->network : nullptr;
		ImGui::SeparatorText("Network");
		settingsTable("Network settings", [&]() {
			auto server = [](const char* label, Configuration::Endpoint& endpoint, const Configuration::Endpoint* baseline) {
				settingRow(label, endpoint, baseline, [&]() {
					const float portWidth = 80.f * ImGui::GetUiScale();
					ImGui::SetNextItemWidth(-portWidth - ImGui::CalcTextSize(":").x - 2.f * ImGui::GetStyle().ItemSpacing.x);
					ImGui::InputText("##Address", &endpoint.ip);
					ImGui::SameLine();
					ImGui::TextUnformatted(":");
					ImGui::SameLine();
					ImGui::SetNextItemWidth(portWidth);
					ImGui::InputInt("##Port", &endpoint.port, 0);
					endpoint.port = std::clamp(endpoint.port, 1, 65535);
				});
			};
			server("Global server", draft_.network.global, defaults ? &defaults->global : nullptr);
			server("Game server", draft_.network.server, defaults ? &defaults->server : nullptr);
		});
		ImGui::SecondaryText("Changes require restart.");
	}

	void Settings::drawAssetSettings() {
		const auto* defaults = defaults_ ? &*defaults_ : nullptr;
		auto path = [&](const char* label, std::string& value, const std::string* defaultValue) {
			settingRow(label, value, defaultValue, [&]() { ImGui::InputText("##Value", &value); });
		};
		ImGui::SeparatorText("Assets");
		if (ImGui::SemiBoldCollapsingHeader("Fonts and graphics", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::SecondaryText("Changes require restart.");
			settingsTable("Asset theme settings", [&]() {
				path("UI font", draft_.assets.windowFont, defaults ? &defaults->assets.windowFont : nullptr);
				path("Board font", draft_.assets.boardFont, defaults ? &defaults->assets.boardFont : nullptr);
				path("Window icon", draft_.assets.icon, defaults ? &defaults->assets.icon : nullptr);
				path("Background", draft_.assets.background, defaults ? &defaults->assets.background : nullptr);
				constexpr std::array labels{"I sprite", "J sprite", "L sprite", "O sprite", "S sprite", "T sprite", "Z sprite"};
				for (int index = 0; index < std::ssize(labels); ++index) {
					path(labels[index], draft_.assets.blockSprites[index], defaults ? &defaults->assets.blockSprites[index] : nullptr);
				}
			});
		}
		if (ImGui::SemiBoldCollapsingHeader("Audio assets")) {
			settingsTable("Audio asset settings", [&]() {
				path("Music", draft_.audioAssets.music, defaults ? &defaults->audioAssets.music : nullptr);
				path("UI click", draft_.audioAssets.ui.click, defaults ? &defaults->audioAssets.ui.click : nullptr);
				path("UI confirm", draft_.audioAssets.ui.confirm, defaults ? &defaults->audioAssets.ui.confirm : nullptr);
				path("UI error", draft_.audioAssets.ui.error, defaults ? &defaults->audioAssets.ui.error : nullptr);
				path("Move", draft_.audioAssets.game.move, defaults ? &defaults->audioAssets.game.move : nullptr);
				path("Hard drop", draft_.audioAssets.game.hardDrop, defaults ? &defaults->audioAssets.game.hardDrop : nullptr);
				path("Lock", draft_.audioAssets.game.lock, defaults ? &defaults->audioAssets.game.lock : nullptr);
				path("Line clear", draft_.audioAssets.game.lineClear, defaults ? &defaults->audioAssets.game.lineClear : nullptr);
				path("Tetris", draft_.audioAssets.game.lineClear4, defaults ? &defaults->audioAssets.game.lineClear4 : nullptr);
				path("Level up", draft_.audioAssets.game.levelUp, defaults ? &defaults->audioAssets.game.levelUp : nullptr);
				path("Garbage", draft_.audioAssets.game.garbage, defaults ? &defaults->audioAssets.game.garbage : nullptr);
				path("Countdown", draft_.audioAssets.game.countdown, defaults ? &defaults->audioAssets.game.countdown : nullptr);
				path("Go", draft_.audioAssets.game.go, defaults ? &defaults->audioAssets.game.go : nullptr);
				path("Pause", draft_.audioAssets.game.pause, defaults ? &defaults->audioAssets.game.pause : nullptr);
				path("Resume", draft_.audioAssets.game.resume, defaults ? &defaults->audioAssets.game.resume : nullptr);
				path("Game over", draft_.audioAssets.game.gameOver, defaults ? &defaults->audioAssets.game.gameOver : nullptr);
			});
		}
	}

	void Settings::apply() {
		auto result = Configuration::getInstance().persistEditableSettings(draft_);
		if (!result) {
			error_ = result.error();
			return;
		}
		committed_ = draft_;
		syncAiBaselines();
		error_.clear();
		restartReasons_ = result->restartReasons;
		if (restartReasons_.empty()) {
			close();
		}
	}

	void Settings::imGuiUpdate(const DeltaTime&) {
		auto labelColor = Configuration::getInstance().getLabelTextColor();
		ImGui::PushFont(Configuration::getInstance().getImGuiSemiBoldFont(), 0.f);
		ImGui::TextColored(labelColor, "Preferences");
		ImGui::PopFont();

		if (!loaded_) {
			ImGui::TextWrapped("%s", error_.c_str());
			return;
		}

		ImGui::Separator();
		const float scale = ImGui::GetUiScale();
		constexpr std::array pages{"General", "Appearance", "Audio", "Controls", "AI players", "Network", "Assets"};
		const bool sidebar = ImGui::GetContentRegionAvail().x >= 650.f * scale;
		auto navigation = [&]() {
			for (int index = 0; index < std::ssize(pages); ++index) {
				const auto page = static_cast<Page>(index);
				if (page == Page::Network) {
					ImGui::Separator();
				}
				if (ImGui::Selectable(pages[index], page_ == page, sidebar ? ImGuiSelectableFlags_NoAutoClosePopups : ImGuiSelectableFlags_None)) {
					page_ = page;
				}
				if (sidebar && page_ == page) {
					const auto min = ImGui::GetItemRectMin();
					const auto max = ImGui::GetItemRectMax();
					ImGui::GetWindowDrawList()->AddRectFilled(min, {min.x + 3.f * scale, max.y}, ImGui::GetColorU32(ImGuiCol_SliderGrabActive));
				}
			}
		};
		if (sidebar) {
			ImGui::BeginChild("Settings navigation", {145.f * scale, -ImGui::ModalFooterHeight()}, true);
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8.f * scale, 14.f * scale});
			ImGui::PushStyleColor(ImGuiCol_Header, ImGui::GetColorU32(ImGuiCol_SliderGrabActive, 0.3f));
			navigation();
			ImGui::PopStyleColor();
			ImGui::PopStyleVar();
			ImGui::EndChild();
			ImGui::SameLine();
		} else {
			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::ComboScoped("##Page", pages[static_cast<int>(page_)], navigation);
		}
		auto draftBeforeRendering = draft_;
		ImGui::PushID(static_cast<int>(page_));
		ImGui::BeginModalBody("SettingsContent", true);
		switch (page_) {
		case Page::General:
			drawGeneralSettings();
			break;
		case Page::Appearance:
			drawAppearanceSettings();
			break;
		case Page::Audio:
			drawAudioSettings();
			break;
		case Page::Controls:
			ImGui::SeparatorText("Controls");
			controlsPresenter_->drawMenu();
			ImGui::SecondaryText("Control profile changes are saved immediately.");
			break;
		case Page::AiPlayers:
			drawAiSelectors();
			drawCustomAis();
			break;
		case Page::Network:
			drawNetworkSettings();
			break;
		case Page::Assets:
			drawAssetSettings();
			break;
		}
		if (draft_ != draftBeforeRendering) {
			error_.clear();
		}

		auto validation = Configuration::getInstance().validateEditableSettings(draft_);
		if (!error_.empty()) {
			ImGui::TextColored(theme::ErrorText, "%s", error_.c_str());
		}
		if (!validation) {
			ImGui::TextColored(theme::ErrorText, "%s", validation.error().c_str());
		}
		bool dirty = draft_ != committed_;
		if (!restartReasons_.empty()) {
			ImGui::TextUnformatted("Saved. Restart required for:");
			ImGui::SameLine();
			ImGui::BeginDisabled(dirty || !requestRestart_);
			if (ImGui::MediumButton("Restart now", {120.f * scale, 30.f * scale})) {
				requestRestart_();
			}
			ImGui::EndDisabled();
			for (const auto& reason : restartReasons_) {
				ImGui::BulletText("%s", reason.c_str());
			}
		}
		ImGui::EndModalBody();
		ImGui::PopID();

		const float restoreButtonWidth = 140.f * scale;
		const float applyButtonWidth = 100.f * scale;
		ImGui::BeginDisabled(!defaults_);
		if (ImGui::MediumButton("Restore Defaults", {restoreButtonWidth, 0.f})) {
			draft_ = *defaults_;
			syncAiBaselines();
			error_.clear();
		}
		ImGui::EndDisabled();
		if (!defaults_ && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::PushFont(Configuration::getInstance().getImGuiRegularSmallFont(), 0.f);
			ImGui::SetTooltip("Defaults unavailable: %s", defaultsError_.c_str());
			ImGui::PopFont();
		}
		ImGui::SameLine();
		const float actionWidth = 2.f * applyButtonWidth + ImGui::GetStyle().ItemSpacing.x;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, ImGui::GetContentRegionAvail().x - actionWidth));
		if (ImGui::MediumButton("Cancel", {applyButtonWidth, 0.f})) {
			close();
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(!dirty || !validation);
		if (ImGui::ConfirmationButton("Apply", {applyButtonWidth, 0.f})) {
			apply();
		}
		ImGui::EndDisabled();

		controlsPresenter_->drawProfileDialog();
		controlsPresenter_->drawBindingDialog();
	}

}
