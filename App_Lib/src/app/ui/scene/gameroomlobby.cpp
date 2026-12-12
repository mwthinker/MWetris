#include "gameroomlobby.h"
#include "addplayer.h"
#include "tetriscontroller.h"

#include "game/devicemanager.h"
#include "game/tetrisgame.h"
#include "cnetwork/network.h"
#include "ui/imguiextra.h"
#include "ui/theme.h"
#include "util/auxiliary.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <format>
#include <variant>

namespace app::ui::scene {

	namespace {

		constexpr auto PopUpId = "CreatePopup";

		std::vector<game::PlayerPtr> createPlayersFromSlots(const std::vector<game::PlayerSlot>& playerSlots, const std::shared_ptr<ControlProfiles>& controlProfiles) {
			std::vector<game::PlayerPtr> players;
			for (const auto& playerSlot : playerSlots) {
				if (auto human = std::get_if<game::Human>(&playerSlot)) {
					spdlog::debug("[GameRoomLobby] Creating human '{}' with device '{}'.",
						human->name, human->device ? human->device->getName() : "<none>");
					auto player = game::createHumanPlayer(human->device, controlProfiles);
					player->setName(human->name);
					players.push_back(std::move(player));
				} else if (auto ai = std::get_if<game::Ai>(&playerSlot)) {
					auto player = game::createAiPlayer(ai->ai, ai->movementStyle, ai->depth);
					player->setName(ai->name);
					players.push_back(std::move(player));
				}
			}
			return players;
		}

		std::vector<game::DevicePtr> getUsedDevices(const std::vector<game::PlayerSlot>& playerSlots) {
			std::vector<game::DevicePtr> usedDevices;
			for (const auto& playerSlot : playerSlots) {
				if (auto human = std::get_if<game::Human>(&playerSlot)) {
					usedDevices.push_back(human->device);
				}
			}
			return usedDevices;
		}

		sdl::Color playerCardAccent(const game::PlayerSlot& playerSlot) {
			return std::visit([](const auto& slot) {
				using T = std::decay_t<decltype(slot)>;
				if constexpr (std::is_same_v<T, game::Human>) {
					return theme::Success;
				} else if constexpr (std::is_same_v<T, game::Ai> || std::is_same_v<T, game::Remote>) {
					return theme::Link;
				} else if constexpr (std::is_same_v<T, game::ClosedSlot>) {
					return sdl::Color::createU32(110, 110, 110);
				} else {
					return theme::LinkHovered;
				}
			}, playerSlot);
		}

		void drawPlayerCardDecoration(const game::PlayerSlot& playerSlot, int index, float scale) {
			const auto accent = playerCardAccent(playerSlot);
			const auto windowPos = ImGui::GetWindowPos();
			const auto windowSize = ImGui::GetWindowSize();
			auto* drawList = ImGui::GetWindowDrawList();
			if (std::holds_alternative<game::OpenSlot>(playerSlot)) {
				const auto color = ImGui::GetColorU32(ImGuiCol_Border);
				const auto end = windowPos + windowSize - ImVec2{scale, scale};
				for (float x = windowPos.x; x < end.x; x += 10.f * scale) {
					const float right = std::min(x + 6.f * scale, end.x);
					drawList->AddLine({x, windowPos.y}, {right, windowPos.y}, color, scale);
					drawList->AddLine({x, end.y}, {right, end.y}, color, scale);
				}
				for (float y = windowPos.y; y < end.y; y += 10.f * scale) {
					const float bottom = std::min(y + 6.f * scale, end.y);
					drawList->AddLine({windowPos.x, y}, {windowPos.x, bottom}, color, scale);
					drawList->AddLine({end.x, y}, {end.x, bottom}, color, scale);
				}
				return;
			}

			drawList->AddRectFilled(windowPos, windowPos + ImVec2{windowSize.x, 4.f * scale}, accent.toImU32());
			if (std::holds_alternative<game::ClosedSlot>(playerSlot)) {
				return;
			}
			constexpr std::array motifs{
				std::array{".#.", "###"},
				std::array{"#..", "###"},
				std::array{".##", "##."},
				std::array{"##", "##"},
			};
			const auto& motif = motifs[index % motifs.size()];
			const float pitch = std::min(windowSize.x * 0.14f, windowSize.y * 0.075f);
			const float size = pitch - 2.f * scale;
			const float left = (windowSize.x - std::string_view{motif.front()}.size() * pitch) * 0.5f;
			const auto color = ImGui::GetColorU32(accent.toImU32(), 0.4f);
			float y = windowSize.y * 0.62f - pitch;
			for (const auto* row : motif) {
				float x = left;
				for (char cell : std::string_view{row}) {
					if (cell == '#') {
						const auto pos = windowPos + ImVec2{x, y};
						drawList->AddRectFilled(pos, pos + ImVec2{size, size}, color, 2.f * scale);
					}
					x += pitch;
				}
				y += pitch;
			}
		}

	}

	GameRoomLooby::GameRoomLooby(std::shared_ptr<TetrisController> tetrisController, std::shared_ptr<game::DeviceManager> deviceManager, std::shared_ptr<ControlProfiles> controlProfiles)
		: tetrisController_{tetrisController}
		, controlProfiles_{std::move(controlProfiles)} {

		for (int i = 0; i < 4; ++i) {
			playerSlots_.push_back(game::OpenSlot{});
			playerSlotClientIds_.emplace_back();
		}

		connections_ += tetrisController_->tetrisEvent.connect([this](const TetrisEvent& tetrisEvent) {
			if (auto playerSlotEvent = std::get_if<PlayerSlotEvent>(&tetrisEvent)) {
				onPlayerSlotEvent(*playerSlotEvent);
			} else if (auto gameRoomConfigEvent = std::get_if<game::GameRoomConfigEvent>(&tetrisEvent)) {
				if (gameRoomSceneData_.type == GameRoomLoobyData::Type::Network) {
					gameRulesConfig_ = gameRoomConfigEvent->gameRulesConfig;
				}
			}
		});

		addPlayer_ = std::make_unique<AddPlayer>([this](AddPlayer& addPlayer) {
			auto player = addPlayer.getPlayer();
			tetrisController_->setPlayerSlot(player, addPlayer.getSlotIndex());
		}, deviceManager);
	}

	void GameRoomLooby::onPlayerSlotEvent(const PlayerSlotEvent& playerSlotEvent) {
		playerSlots_[playerSlotEvent.slot] = playerSlotEvent.playerSlot;
		playerSlotClientIds_[playerSlotEvent.slot] = playerSlotEvent.clientId;
		membersDirty_ = true;
	}

	void GameRoomLooby::updateLobbyMembers() {
		const auto& clients = tetrisController_->getGameRoomClients();
		if (!membersDirty_ && std::ranges::equal(clients, members_, {}, &network::GameRoomClient::clientId, &LobbyMember::clientId)) {
			return;
		}

		members_.resize(clients.size());
		int peer = 0;
		for (size_t i = 0; i < clients.size(); ++i) {
			auto& member = members_[i];
			member.clientId = clients[i].clientId;
			member.label = member.clientId == tetrisController_->getGameRoomClientId() ? "You" : std::format("Peer {}", ++peer);
			member.playerNames.clear();
			for (size_t slotIndex = 0; slotIndex < playerSlots_.size(); ++slotIndex) {
				if (playerSlotClientIds_[slotIndex] != member.clientId) {
					continue;
				}
				std::visit([&](const auto& slot) {
					if constexpr (requires { slot.name; }) {
						if (!member.playerNames.empty()) {
							member.playerNames += ", ";
						}
						member.playerNames += slot.name;
					}
				}, playerSlots_[slotIndex]);
			}
		}
		membersDirty_ = false;
	}

	void GameRoomLooby::imGuiUpdate(const DeltaTime& deltaTime) {
		const bool networkLobby = tetrisController_->isNetworkGame()
			|| gameRoomSceneData_.type == GameRoomLoobyData::Type::Network;
		const float scale = ImGui::GetUiScale();
		const auto& style = ImGui::GetStyle();
		ImGui::AlignTextToFramePadding();
		ImGui::PushFont(Configuration::getInstance().getImGuiSemiBoldFont(), 0.f);
		ImGui::TextUnformatted(networkLobby ? "Online Lobby" : "Local Multiplayer");
		ImGui::PopFont();
		const char* roomId = networkLobby ? tetrisController_->getGameRoomId() : "";
		const bool waitingForRoom = networkLobby && *roomId == '\0';
		if (networkLobby) {
			updateLobbyMembers();
			if (!waitingForRoom) {
				constexpr auto prefix = "Room code:  ";
				ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
				ImGui::SameLine();
				const float labelWidth = ImGui::CalcTextSize(prefix).x + ImGui::CalcTextSize(roomId).x;
				ImGui::AlignNextItemRight(labelWidth + style.ItemSpacing.x + 100.f * scale);
				ImGui::AlignTextToFramePadding();
				ImGui::Text("%s%s", prefix, roomId);
				ImGui::PopFont();
				ImGui::SameLine();
				if (ImGui::MediumButton("Copy code", {100.f * scale, 30.f * scale})) {
					ImGui::SetClipboardText(roomId);
				}
			}
		}
		ImGui::Spacing();

		auto drawConnectedDevices = [&]() {
			ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
			ImGui::TextUnformatted("Lobby Members");
			ImGui::PopFont();
			if (members_.empty()) {
				ImGui::SecondaryText("No players connected");
				return;
			}
			if (!ImGui::BeginTable("Clients", 3, ImGuiTableFlags_SizingStretchProp)) {
				return;
			}
			ImGui::TableSetupColumn("Client", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Peer 99").x);
			ImGui::TableSetupColumn("Players", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Not ready").x);
			for (const auto& member : members_) {
				const auto& playerNames = member.playerNames;
				const auto readyIt = tetrisController_->getNetworkClientReady().find(member.clientId);
				const bool ready = readyIt != tetrisController_->getNetworkClientReady().end() && readyIt->second;
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(member.label.c_str());
				ImGui::TableNextColumn();
				ImGui::SecondaryText("%s", playerNames.empty() ? "Choosing..." : playerNames.c_str());
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", playerNames.empty() ? "Choosing players..." : playerNames.c_str());
				}
				ImGui::TableNextColumn();
				if (ready) {
					ImGui::TextColored(static_cast<ImVec4>(theme::SuccessText), "Ready");
				} else {
					ImGui::SecondaryText("Not ready");
				}
			}
			ImGui::EndTable();
		};

		auto drawPlayerCards = [&]() {
			ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
			ImGui::TextUnformatted("Player Layout");
			ImGui::PopFont();
			const int columns = static_cast<int>(playerSlots_.size());
			const auto available = ImGui::GetContentRegionAvail();
			const float gap = style.ItemSpacing.x * (columns - 1);
			const float width = std::max(120.f * scale, std::min((available.x - gap) / columns, available.y * 0.5f));
			const float height = width * 2.f;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (available.x - width * columns - gap) * 0.5f));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f * scale, 10.f * scale});
			ImGui::PushStyleColor(ImGuiCol_ChildBg, Configuration::getInstance().getPlayerCardBackgroundColor().toImU32());
			ImGui::PushStyleColor(ImGuiCol_Border, Configuration::getInstance().getPlayerCardBorderColor().toImU32());
			ImGui::PushStyleColor(ImGuiCol_Text, Configuration::getInstance().getPlayerCardTextColor().toImU32());
			ImGui::BeginGroup();
				for (int i = 0; i < playerSlots_.size(); ++i) {
					auto& playerSlot = playerSlots_[i];
					const bool ownedByThisClient = !networkLobby
						|| playerSlotClientIds_[i] == tetrisController_->getGameRoomClientId();
					const bool canEdit = !networkLobby || !tetrisController_->isNetworkReady();
					const bool openSlot = std::holds_alternative<game::OpenSlot>(playerSlot);
					const bool canEditThisSlot = canEdit && (ownedByThisClient || openSlot);
					if (i > 0) {
						ImGui::SameLine();
					}
					ImGui::PushID(i);
					const auto flags = openSlot ? ImGuiChildFlags_AlwaysUseWindowPadding : ImGuiChildFlags_Borders;
					if (ImGui::BeginChild("Player card", {width, height}, flags, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
						drawPlayerCardDecoration(playerSlot, i, scale);
						ImGui::SecondaryText("P%d", i + 1);
						ImGui::SetCursorPosY(height * 0.18f);
						const float actionHeight = 32.f * scale;
						std::visit([&](const auto& slot) {
							using T = std::decay_t<decltype(slot)>;
							if constexpr (std::is_same_v<T, game::Human> || std::is_same_v<T, game::Ai> || std::is_same_v<T, game::Remote>) {
								ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
								const float nameWidth = ImGui::CalcTextSize(slot.name.c_str()).x;
								const bool clipped = nameWidth > ImGui::GetContentRegionAvail().x;
								ImGui::AlignNextItemCenter(nameWidth);
								ImGui::TextUnformatted(slot.name.c_str());
								ImGui::PopFont();
								if (clipped && ImGui::IsItemHovered()) {
									ImGui::SetTooltip("%s", slot.name.c_str());
								}
								ImGui::PushFont(Configuration::getInstance().getImGuiRegularSmallFont(), 0.f);
								auto centeredDetail = [](const char* text) {
									ImGui::AlignNextItemCenter(ImGui::CalcTextSize(text).x);
									ImGui::TextDisabled("%s", text);
								};
								if constexpr (std::is_same_v<T, game::Human>) {
									if (slot.device) {
										ImGui::DeviceLabel(*slot.device, true, true);
									} else {
										centeredDetail("No device");
									}
								} else if constexpr (std::is_same_v<T, game::Ai>) {
									centeredDetail(slot.movementStyle == game::AiMovementStyle::Blitz ? "AI - Blitz" : "AI - Human");
								} else {
									centeredDetail(slot.ai ? "Online AI" : "Online");
								}
								ImGui::PopFont();
								ImGui::SetCursorPosY(height - style.WindowPadding.y - actionHeight);
								if (ownedByThisClient && !std::is_same_v<T, game::Remote>) {
									ImGui::BeginDisabled(!canEditThisSlot);
									if (ImGui::MediumButton("Remove", {-1.f, actionHeight})) {
										tetrisController_->setPlayerSlot(game::OpenSlot{}, i);
									}
									ImGui::EndDisabled();
								} else {
									const auto member = std::ranges::find(members_, playerSlotClientIds_[i], &LobbyMember::clientId);
									ImGui::SecondaryText("%s", member == members_.end() ? "Online" : member->label.c_str());
								}
							} else if constexpr (std::is_same_v<T, game::ClosedSlot>) {
								ImGui::SecondaryText("Closed");
							} else if constexpr (std::is_same_v<T, game::OpenSlot>) {
								auto openAddPlayer = [&](bool addAi) {
									AddPlayerData data{};
									data.index = i;
									data.usedDevices = getUsedDevices(playerSlots_);
									data.addAi = addAi;
									addPlayer_->switchedTo(data);
									openPopUp_ = true;
								};
								ImGui::SecondaryText("Open");
								ImGui::SetCursorPosY((height - style.ItemSpacing.y) * 0.5f - actionHeight);
								ImGui::BeginDisabled(!canEditThisSlot);
								if (ImGui::MediumButton("+ Human", {-1.f, actionHeight})) {
									openAddPlayer(false);
								}
								if (ImGui::MediumButton("+ AI", {-1.f, actionHeight})) {
									openAddPlayer(true);
								}
								ImGui::EndDisabled();
							} else {
								static_assert(util::always_false_v<T>, "non-exhaustive visitor!");
							}
						}, playerSlot);
					}
					ImGui::EndChild();
					ImGui::PopID();
				}
			ImGui::EndGroup();
			ImGui::PopStyleColor(3);
			ImGui::PopStyleVar();
		};

		auto drawGameSettings = [&]() {
			ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
			ImGui::TextUnformatted("Game Settings");
			ImGui::PopFont();
			int rulesIndex = std::holds_alternative<game::DefaultGameRules::Config>(gameRulesConfig_) ? 0 : 1;
			const bool settingsEditable = !networkLobby
				|| (tetrisController_->isNetworkHost() && !tetrisController_->isNetworkReady());
			ImGui::BeginDisabled(!settingsEditable);
			ImGui::PushStyleColor(ImGuiCol_CheckMark, theme::Success.toImU32());
			if (ImGui::RadioButton("Classic", &rulesIndex, 0)) {
				gameRulesConfig_ = game::DefaultGameRules::Config{};
				tetrisController_->updateGameRulesConfig(gameRulesConfig_);
			}
			ImGui::SameLine();
			if (ImGui::RadioButton("Survival", &rulesIndex, 1)) {
				gameRulesConfig_ = game::SurvivalGameRules::Config{};
				tetrisController_->updateGameRulesConfig(gameRulesConfig_);
			}
			ImGui::PopStyleColor();
			int* startLevel = nullptr;
			if (auto* config = std::get_if<game::DefaultGameRules::Config>(&gameRulesConfig_)) {
				startLevel = &config->startLevel;
			} else if (auto* config = std::get_if<game::SurvivalGameRules::Config>(&gameRulesConfig_)) {
				startLevel = &config->startLevel;
			}
			if (startLevel) {
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted("Starting level");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(-1.f);
				if (ImGui::SliderInt("##Starting level", startLevel, 0, game::TetrisMaxLevel)) {
					tetrisController_->updateGameRulesConfig(gameRulesConfig_);
				}
			}
			ImGui::EndDisabled();
			if (networkLobby && !settingsEditable) {
				ImGui::SecondaryText(tetrisController_->isNetworkHost()
					? "Uncheck Ready to edit."
					: "Only the host can edit.");
			}

		};

		if (ImGui::BeginChild("Lobby content", {0.f, -65.f * scale}, 0, ImGuiWindowFlags_HorizontalScrollbar)) {
			const float panelHeight = 2.f * style.WindowPadding.y + ImGui::GetTextLineHeightWithSpacing()
				+ 2.f * ImGui::GetFrameHeightWithSpacing() + (networkLobby ? ImGui::GetTextLineHeightWithSpacing() : 0.f);
			const float available = ImGui::GetContentRegionAvail().x;
			const bool stacked = networkLobby && available < 660.f * scale;
			const float settingsWidth = networkLobby && !stacked ? (available - style.ItemSpacing.x) * 0.45f : available;
			if (ImGui::BeginChild("Settings", {settingsWidth, panelHeight}, ImGuiChildFlags_Borders)) {
				drawGameSettings();
			}
			ImGui::EndChild();
			if (networkLobby) {
				if (!stacked) {
					ImGui::SameLine();
				}
				if (ImGui::BeginChild("Connections", {0.f, panelHeight}, ImGuiChildFlags_Borders)) {
					drawConnectedDevices();
				}
				ImGui::EndChild();
			}
			ImGui::Spacing();
			drawPlayerCards();
		}
		ImGui::EndChild();

		ImGui::Separator();
		if (ImGui::MediumButton(networkLobby ? "Leave" : "Back", {90.f * scale, 40.f * scale})) {
			tetrisController_->leaveGameRoom();
			return;
		}
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		const int playerCount = playersInSlots(playerSlots_);
		const bool survivalGame = std::holds_alternative<game::SurvivalGameRules::Config>(gameRulesConfig_);
		const int minimumPlayers = survivalGame ? 2 : 1;
		const bool host = tetrisController_->isNetworkHost();
		const bool showStart = !networkLobby || host;
		const bool canStart = playerCount >= minimumPlayers && !waitingForRoom
			&& (!networkLobby || tetrisController_->areNetworkGuestsReady());
		if (waitingForRoom) {
			ImGui::SecondaryText("Waiting for the online room...");
		} else if (survivalGame && playerCount < minimumPlayers) {
			ImGui::SecondaryText("Survival requires at least two players.");
		} else if (playerCount < minimumPlayers) {
			ImGui::SecondaryText("Add at least one player to start.");
		} else if (networkLobby && host && !tetrisController_->areNetworkGuestsReady()) {
			const auto unreadyCount = std::ranges::count_if(tetrisController_->getNetworkClientReady(), [](const auto& client) {
				return !client.second;
			});
			ImGui::SecondaryText("%d client%s not ready", static_cast<int>(unreadyCount), unreadyCount == 1 ? "" : "s");
		} else {
			ImGui::Text("%d player%s ready", playerCount, playerCount == 1 ? "" : "s");
		}
		ImGui::SameLine();
		const float startButtonWidth = 140.f * scale;
		constexpr auto readyLabel = "Ready";
		const float readyWidth = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x
			+ ImGui::CalcTextSize(readyLabel).x;
		const float controlsWidth = networkLobby
			? readyWidth + (showStart ? ImGui::GetStyle().ItemSpacing.x + startButtonWidth : 0.f)
			: startButtonWidth;
		ImGui::AlignNextItemRight(controlsWidth);
		if (networkLobby) {
			bool ready = tetrisController_->isNetworkReady();
			if (ImGui::Checkbox(readyLabel, &ready)) {
				tetrisController_->setReady(ready);
			}
			if (showStart) {
				ImGui::SameLine();
			}
		}
		if (showStart) {
			ImGui::BeginDisabled(!canStart);
			if (ImGui::ConfirmationButton("Start Game", {startButtonWidth, 40.f * scale})) {
				if (networkLobby) {
					spdlog::info("[CreateGame] Starting network game.");
					tetrisController_->startNetworkGame();
				} else {
					spdlog::info("[CreateGame] Starting local game.");
					tetrisController_->startLocalGame(gameRulesConfig_, createPlayersFromSlots(playerSlots_, controlProfiles_));
				}
			}
			ImGui::EndDisabled();
		}

		if (openPopUp_) {
			openPopUp_ = false;
			ImGui::OpenPopup(PopUpId);
		}
		ImGui::SetNextModalWindow(addPlayer_->getSize());
		ImGui::PushContentStyle();
		ImGui::PopupModal(PopUpId, nullptr,
			ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar
				| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse, [&]() {
			auto pos = ImGui::GetCursorScreenPos();
			const auto closeButtonLength = ImGui::GetFrameHeight();
			const ImVec2 closeButtonSize{closeButtonLength, closeButtonLength};
			ImGui::SetCursorPosX(ImGui::GetWindowWidth() - closeButtonSize.x - ImGui::GetStyle().WindowPadding.x);
			if (ImGui::CloseIconButton(closeButtonSize) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
				ImGui::CloseCurrentPopup();
			}
			ImGui::SetCursorScreenPos(pos);
			addPlayer_->imGuiUpdate(deltaTime);
		});
		ImGui::PopContentStyle();
	}

	void GameRoomLooby::switchedTo(const SceneData& sceneData) {
		gameRulesConfig_ = tetrisController_->getGameRulesConfig();
		try {
			gameRoomSceneData_ = dynamic_cast<const GameRoomLoobyData&>(sceneData);
		} catch (const std::bad_cast& exp) {
			gameRoomSceneData_ = {};
			spdlog::error("Bug, should be type CreateGameData: {}", exp.what());
		}
		reset(playerSlots_);
		std::ranges::fill(playerSlotClientIds_, network::ClientId{});
		membersDirty_ = true;
	}

	void GameRoomLooby::switchedFrom() {
	}

}
