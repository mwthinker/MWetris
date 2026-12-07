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
#include <map>
#include <concepts> 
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

		void drawPlayerCardDecoration(const game::PlayerSlot& playerSlot, float scale) {
			const auto accent = playerCardAccent(playerSlot);
			const auto windowPos = ImGui::GetWindowPos();
			const auto windowSize = ImGui::GetWindowSize();
			const float blockSize = 5.f * scale;
			const float blockGap = 2.f * scale;
			const float blockPitch = blockSize + blockGap;
			const float motifWidth = 3.f * blockPitch - blockGap;
			const float motifX = windowPos.x + windowSize.x - 12.f * scale - motifWidth;
			const float motifY = windowPos.y + 8.f * scale;
			auto* drawList = ImGui::GetWindowDrawList();

			drawList->AddRectFilled(windowPos, windowPos + ImVec2{windowSize.x, 4.f * scale}, accent.toImU32());

			const std::array motif{
				ImVec2{0.f, 0.f},
				ImVec2{blockPitch, 0.f},
				ImVec2{2.f * blockPitch, 0.f},
				ImVec2{blockPitch, blockPitch},
			};
			for (const auto& offset : motif) {
				const ImVec2 blockPos{motifX + offset.x, motifY + offset.y};
				drawList->AddRectFilled(blockPos, blockPos + ImVec2{blockSize, blockSize}, accent.toImU32());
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
			}
		});

		addPlayer_ = std::make_unique<AddPlayer>([this](AddPlayer& addPlayer) {
			auto player = addPlayer.getPlayer();
			playerSlots_[addPlayer.getSlotIndex()] = player;
			tetrisController_->setPlayerSlot(player, addPlayer.getSlotIndex());
		}, deviceManager);
	}

	void GameRoomLooby::onPlayerSlotEvent(const PlayerSlotEvent& playerSlotEvent) {
		playerSlots_[playerSlotEvent.slot] = playerSlotEvent.playerSlot;
		playerSlotClientIds_[playerSlotEvent.slot] = playerSlotEvent.clientId;
	}

	void GameRoomLooby::imGuiUpdate(const DeltaTime& deltaTime) {
		const bool networkLobby = gameRoomSceneData_.type == GameRoomLoobyData::Type::Network;
		const float scale = ImGui::GetUiScale();
		const float backButtonWidth = 90.f * scale;

		ImGui::PushFont(Configuration::getInstance().getImGuiSemiBoldFont(), 0.f);
		ImGui::TextUnformatted(networkLobby ? "Online Lobby" : "Local Multiplayer");
		ImGui::PopFont();
		ImGui::SameLine();
		ImGui::SetCursorPosX(ImGui::GetWindowWidth() - backButtonWidth - ImGui::GetStyle().WindowPadding.x);
		if (ImGui::MediumButton("Back", {backButtonWidth, 30.f * scale})) {
			tetrisController_->leaveGameRoom();
		}
		ImGui::Spacing();
		ImGui::SecondaryText(networkLobby ? "Invite players and configure the match." : "Add local players and configure the match.");
		ImGui::Dummy({0.f, 10.f});

		auto drawOnlineInvite = [&]() {
			gameRoomId_ = tetrisController_->getGameRoomId();

			if (!gameRoomId_.empty()) {
				ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
				ImGui::AlignTextToFramePadding();
				ImGui::Text("Room code:  %s", gameRoomId_.c_str());
				ImGui::PopFont();
				ImGui::SameLine();
				if (ImGui::MediumButton("Copy code", {100.f * scale, 30.f * scale})) {
					ImGui::SetClipboardText(gameRoomId_.c_str());
				}
				ImGui::SecondaryText("Share this code so others can join.");
			}
		};

		auto drawConnectedDevices = [&]() {
			const auto& clients = tetrisController_->getGameRoomClients();
			ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
			ImGui::TextUnformatted("Players Online");
			ImGui::PopFont();
			if (clients.empty()) {
				ImGui::SecondaryText("No players connected");
				return;
			}
			const float namesColumnX = ImGui::GetCursorPosX() + 140.f * scale;
			for (const auto& client : clients) {
				std::string playerNames;
				for (int i = 0; i < playerSlots_.size(); ++i) {
					if (playerSlotClientIds_[i] != client.clientId) {
						continue;
					}
					std::visit([&](const auto& slot) {
						using T = std::decay_t<decltype(slot)>;
						if constexpr (std::is_same_v<T, game::Human> || std::is_same_v<T, game::Ai> || std::is_same_v<T, game::Remote>) {
							if (!playerNames.empty()) {
								playerNames += ", ";
							}
							playerNames += slot.name;
						}
					}, playerSlots_[i]);
				}

				const bool thisClient = client.clientId == tetrisController_->getGameRoomClientId();
				ImGui::TextUnformatted(thisClient ? "You" : "Another player");
				ImGui::SameLine(namesColumnX);
				ImGui::SecondaryText(playerNames.empty() ? "Choosing players..." : playerNames.c_str());
			}
		};

		auto drawPlayerCards = [&]() {
			ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
			ImGui::TextUnformatted("Player Layout");
			ImGui::PopFont();
			ImGui::SecondaryText("Players appear in this left-to-right order during the game.");
			ImGui::Dummy({0.f, 6.f});

			const int columns = static_cast<int>(playerSlots_.size());
			const bool compactCards = ImGui::GetContentRegionAvail().x / columns < 150.f * scale;
			if (ImGui::BeginTable("Player cards", columns, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
				for (int i = 0; i < playerSlots_.size(); ++i) {
					auto& playerSlot = playerSlots_[i];
					const bool ownedByThisClient = !networkLobby
						|| playerSlotClientIds_[i] == tetrisController_->getGameRoomClientId();
					ImGui::TableNextColumn();
					ImGui::PushID(i);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.f * scale, 10.f * scale});
					ImGui::PushStyleColor(ImGuiCol_ChildBg, Configuration::getInstance().getPlayerCardBackgroundColor().toImU32());
					ImGui::PushStyleColor(ImGuiCol_Border, Configuration::getInstance().getPlayerCardBorderColor().toImU32());
					ImGui::PushStyleColor(ImGuiCol_Text, Configuration::getInstance().getPlayerCardTextColor().toImU32());
					if (ImGui::BeginChild("Player card", {0.f, 180.f * scale}, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
						drawPlayerCardDecoration(playerSlot, scale);
						bool hasPlayerName = false;
						std::visit([&](const auto& slot) {
							using T = std::decay_t<decltype(slot)>;
							if constexpr (std::is_same_v<T, game::Human> || std::is_same_v<T, game::Ai> || std::is_same_v<T, game::Remote>) {
								ImGui::TextUnformatted(slot.name.c_str());
								hasPlayerName = true;
							}
						}, playerSlot);
						if (!hasPlayerName) {
							ImGui::Text(compactCards ? "P%d" : "Player %d", i + 1);
						}
						ImGui::Spacing();
						std::visit([&](auto&& slot) {
							using T = std::decay_t<decltype(slot)>;
							if constexpr (std::is_same_v<T, game::Human>) {
								ImGui::SecondaryText(ownedByThisClient ? "Your player" : "Online player");
								if (!ownedByThisClient) {
									ImGui::SecondaryText("Managed by another player");
								}
								ImGui::PushFont(Configuration::getInstance().getImGuiRegularSmallFont(), 0.f);
								ImGui::TextDisabled("Human -");
								ImGui::SameLine();
								if (slot.device) {
									ImGui::DeviceLabel(*slot.device, true);
								} else {
									ImGui::TextDisabled("No device");
								}
								ImGui::PopFont();
								if (ownedByThisClient && ImGui::MediumButton(compactCards ? "Remove##Human" : "Remove", {-1.f, 28.f * scale})) {
									playerSlot = game::OpenSlot{};
									tetrisController_->setPlayerSlot(playerSlot, i);
								}
							} else if constexpr (std::is_same_v<T, game::Ai>) {
								ImGui::SecondaryText(ownedByThisClient ? "Your player" : "Online computer");
								if (ownedByThisClient) {
									ImGui::SecondaryText(slot.movementStyle == game::AiMovementStyle::Blitz
										? "Computer player - Blitz style"
										: "Computer player - Human style");
								} else {
									ImGui::SecondaryText("Managed by another player");
								}
								if (ownedByThisClient && ImGui::MediumButton(compactCards ? "Remove##Ai" : "Remove", {-1.f, 28.f * scale})) {
									playerSlot = game::OpenSlot{};
									tetrisController_->setPlayerSlot(playerSlot, i);
								}
							} else if constexpr (std::is_same_v<T, game::Remote>) {
								ImGui::SecondaryText(slot.ai ? "Online computer" : "Online player");
								ImGui::SecondaryText("Managed by another player");
							} else if constexpr (std::is_same_v<T, game::ClosedSlot>) {
								ImGui::BeginDisabled();
								ImGui::MediumButton("Closed", {-1.f, 65.f * scale});
								ImGui::EndDisabled();
							} else if constexpr (std::is_same_v<T, game::OpenSlot>) {
								auto openAddPlayer = [&](bool addAi) {
									AddPlayerData data{};
									data.index = i;
									data.usedDevices = getUsedDevices(playerSlots_);
									data.addAi = addAi;
									addPlayer_->switchedTo(data);
									openPopUp_ = true;
								};
								const float buttonWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
								if (ImGui::MediumButton(compactCards ? "Human" : "Add Human", {buttonWidth, 65.f * scale})) {
									openAddPlayer(false);
								}
								ImGui::SameLine();
								if (ImGui::MediumButton(compactCards ? "AI" : "Add AI", {buttonWidth, 65.f * scale})) {
									openAddPlayer(true);
								}
							} else {
								static_assert(util::always_false_v<T>, "non-exhaustive visitor!");
							}
						}, playerSlot);
					}
					ImGui::EndChild();
					ImGui::PopStyleColor(3);
					ImGui::PopStyleVar();
					ImGui::PopID();
				}
				ImGui::EndTable();
			}
		};

		auto drawGameSettings = [&]() {
			ImGui::PushFont(Configuration::getInstance().getImGuiMediumFont(), 0.f);
			ImGui::TextUnformatted("Game Settings");
			ImGui::PopFont();
			int rulesIndex = std::holds_alternative<game::DefaultGameRules::Config>(gameRulesConfig_) ? 0 : 1;
			ImGui::PushStyleColor(ImGuiCol_CheckMark, theme::Success.toImU32());
			if (ImGui::RadioButton("Classic", &rulesIndex, 0)) {
				gameRulesConfig_ = game::DefaultGameRules::Config{};
			}
			ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
			ImGui::SecondaryText("Clear lines and increase your score.");
			if (ImGui::RadioButton("Survival", &rulesIndex, 1)) {
				gameRulesConfig_ = game::SurvivalGameRules::Config{};
			}
			ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
			ImGui::PopStyleColor();
			ImGui::SecondaryText("Outlast the other players.");
			int* startLevel = nullptr;
			if (auto* config = std::get_if<game::DefaultGameRules::Config>(&gameRulesConfig_)) {
				startLevel = &config->startLevel;
			} else if (auto* config = std::get_if<game::SurvivalGameRules::Config>(&gameRulesConfig_)) {
				startLevel = &config->startLevel;
			}
			if (startLevel) {
				ImGui::Spacing();
				ImGui::SetNextItemWidth(220.f * scale);
				ImGui::SliderInt("Starting level", startLevel, 0, game::TetrisMaxLevel);
			}

		};

		if (ImGui::BeginChild("Lobby content", {0.f, -65.f * scale})) {
			if (networkLobby) {
				drawOnlineInvite();
				ImGui::Dummy({0.f, 14.f});
			}
			drawPlayerCards();
			ImGui::Dummy({0.f, 14.f});
			drawGameSettings();
			if (networkLobby) {
				ImGui::Dummy({0.f, 14.f});
				drawConnectedDevices();
			}
		}
		ImGui::EndChild();

		ImGui::Separator();
		const int playerCount = playersInSlots(playerSlots_);
		const bool waitingForRoom = networkLobby && gameRoomId_.empty();
		const bool survivalGame = std::holds_alternative<game::SurvivalGameRules::Config>(gameRulesConfig_);
		const int minimumPlayers = survivalGame ? 2 : 1;
		const bool canStart = playerCount >= minimumPlayers && !waitingForRoom;
		if (waitingForRoom) {
			ImGui::SecondaryText("Waiting for the online room...");
		} else if (survivalGame && playerCount < minimumPlayers) {
			ImGui::SecondaryText("Survival requires at least two players.");
		} else if (playerCount < minimumPlayers) {
			ImGui::SecondaryText("Add at least one player to start.");
		} else {
			ImGui::Text("%d player%s ready", playerCount, playerCount == 1 ? "" : "s");
		}
		ImGui::SameLine();
		const float startButtonWidth = 140.f * scale;
		ImGui::AlignNextItemRight(startButtonWidth);
		ImGui::BeginDisabled(!canStart);
		if (ImGui::ConfirmationButton("Start Game", {startButtonWidth, 40.f * scale})) {
			if (networkLobby) {
				spdlog::info("[CreateGame] Starting network game.");
				tetrisController_->startNetworkGame(gameRulesConfig_, game::TetrisWidth, game::TetrisHeight);
			} else {
				spdlog::info("[CreateGame] Starting local game.");
				tetrisController_->startLocalGame(gameRulesConfig_, createPlayersFromSlots(playerSlots_, controlProfiles_));
			}
		}
		ImGui::EndDisabled();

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
		gameRulesConfig_ = game::DefaultGameRules::Config{};
		try {
			gameRoomSceneData_ = dynamic_cast<const GameRoomLoobyData&>(sceneData);
		} catch (const std::bad_cast& exp) {
			gameRoomSceneData_ = {};
			spdlog::error("Bug, should be type CreateGameData: {}", exp.what());
		}
		reset(playerSlots_);
		std::ranges::fill(playerSlotClientIds_, network::ClientId{});
	}

	void GameRoomLooby::switchedFrom() {
	}

}
