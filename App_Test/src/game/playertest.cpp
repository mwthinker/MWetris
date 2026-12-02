#include <gtest/gtest.h>

#include <app/controlprofiles.h>
#include <app/game/devicemanager.h>
#include <app/game/player.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <optional>

namespace app::game {

	namespace {

		SDL_Event keyboardEvent(SDL_Keycode key, SDL_EventType type) {
			SDL_Event event{};
			event.key = {
				.type = type,
				.key = key,
			};
			return event;
		}

		int countMoves(Player& player, tetris::Move expectedMove) {
			int count = 0;
			mw::signals::ScopedConnection connection = player.playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
				if (const auto* move = std::get_if<UpdateMove>(&event); move && move->move == expectedMove) {
					++count;
				}
			});
			player.update(0.0);
			return count;
		}

	}

	TEST(PlayerTest, initializesFromPersistentDeviceDefaultAndRejectsInvalidProfiles) {
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto device = devices.getDefaultDevice1();
		ASSERT_TRUE(profiles->assignProfile(device->getGuid(), ControlProfiles::FastProfileId));

		auto player = createHumanPlayer(device, profiles);

		EXPECT_EQ(player->getDevice(), device);
		EXPECT_EQ(player->getProfileId(), ControlProfiles::FastProfileId);
		EXPECT_FALSE(player->setProfileId(ProfileId{"missing"}));
		EXPECT_EQ(player->getProfileId(), ControlProfiles::FastProfileId);
		EXPECT_FALSE(player->setDevice(nullptr));
		EXPECT_EQ(player->getDevice(), device);
	}

	TEST(PlayerTest, deviceReplacementRetainsProfileChangesInputSourceAndClearsHeldRepeat) {
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto device1 = devices.getDefaultDevice1();
		auto device2 = devices.getDefaultDevice2();
		auto player = createHumanPlayer(device1, profiles);
		ASSERT_TRUE(player->setProfileId(ControlProfiles::FastProfileId));

		devices.eventUpdate(keyboardEvent(SDLK_LEFT, SDL_EVENT_KEY_DOWN));
		EXPECT_EQ(countMoves(*player, tetris::Move::Left), 1);
		devices.tick();
		player->update(0.09);

		ASSERT_TRUE(player->setDevice(device2));
		EXPECT_EQ(player->getProfileId(), ControlProfiles::FastProfileId);
		EXPECT_EQ(countMoves(*player, tetris::Move::Left), 0);
		devices.eventUpdate(keyboardEvent(SDLK_A, SDL_EVENT_KEY_DOWN));
		EXPECT_EQ(countMoves(*player, tetris::Move::Left), 1);

		devices.tick();
		player->update(0.09);
		ASSERT_TRUE(player->setDevice(device1));
		EXPECT_EQ(countMoves(*player, tetris::Move::Left), 0);
		int repeatedMoves = 0;
		mw::signals::ScopedConnection connection = player->playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
			if (const auto* move = std::get_if<UpdateMove>(&event); move && move->move == tetris::Move::Left) {
				++repeatedMoves;
			}
		});
		player->update(0.02);
		EXPECT_EQ(repeatedMoves, 0);
		player->update(0.08);
		EXPECT_EQ(repeatedMoves, 0);
	}

	TEST(PlayerTest, deletedRuntimeProfileFallsBackToBalancedOnUpdate) {
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto customProfile = profiles->duplicateProfile(
			devices.getDefaultDevice1()->getGuid(),
			ControlProfiles::BalancedProfileId,
			"Custom",
			{200, 40});
		ASSERT_TRUE(customProfile);
		auto player = createHumanPlayer(devices.getDefaultDevice1(), profiles);
		EXPECT_EQ(player->getProfileId(), *customProfile);

		ASSERT_TRUE(profiles->deleteProfile(*customProfile));
		player->update(0.0);

		EXPECT_EQ(player->getProfileId(), ControlProfiles::BalancedProfileId);
	}

	TEST(PlayerTest, aiAndRemotePlayersHaveNoRuntimeControls) {
		auto device = std::make_shared<Device>(
			"Test Device", "test-device", DeviceKind::Gamepad, DeviceColors[0]);
		auto ai = createAiPlayer(tetris::Ai{}, AiMovementStyle::Human);
		auto remote = createRemotePlayer();

		for (const auto& player : {ai, remote}) {
			EXPECT_FALSE(player->getDevice());
			EXPECT_FALSE(player->setDevice(device));
			EXPECT_FALSE(player->getProfileId());
			EXPECT_FALSE(player->setProfileId(ControlProfiles::FastProfileId));
		}
	}

	TEST(PlayerTest, blitzAiUsesQueuedHardDropDispatch) {
		// Given
		auto player = createAiPlayer(tetris::Ai{}, AiMovementStyle::Blitz);
		player->setGravity(1000.0);
		int hardDrops = 0;
		mw::signals::ScopedConnection connection = player->playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
			if (const auto* move = std::get_if<UpdateMove>(&event); move && move->move == tetris::Move::DownGround) {
				++hardDrops;
			}
		});

		// When
		player->update(0.0);
		const int firstUpdateHardDrops = hardDrops;
		for (int update = 0; update < 100; ++update) {
			player->update(0.02);
		}

		// Then
		EXPECT_EQ(firstUpdateHardDrops, 1);
		EXPECT_GT(hardDrops, 1);
	}

	TEST(PlayerTest, aiExecutesEveryRotationNeededForTargetPlacement) {
		// Given
		tetris::Ai ai{tetris::AiWeights{
			.landingHeight = -4.500158825f,
			.erodedPieces = 3.41812681f,
			.rowTransitions = -3.217888286f,
			.columnTransitions = -9.348695305f,
			.holes = -7.899265427f,
			.cumulativeWells = -3.385597224f,
			.holeDepth = 0.f,
		}};
		constexpr tetris::BlockType blockTypes[]{
			tetris::BlockType::I,
			tetris::BlockType::J,
			tetris::BlockType::L,
			tetris::BlockType::O,
			tetris::BlockType::S,
			tetris::BlockType::T,
			tetris::BlockType::Z,
		};
		std::optional<tetris::TetrisBoard> selectedBoard;
		int expectedRotations = 0;
		for (const auto current : blockTypes) {
			for (const auto next : blockTypes) {
				const tetris::Block block{current, TetrisWidth / 2 - 1, 0};
				tetris::TetrisBoard board{{}, TetrisWidth, TetrisHeight, block, next};
				board.update(tetris::Move::DownGravity);
				const auto state = ai.calculateBestState(board, 1);
				if (state.rotationLeft >= 2 && state.rotationLeft <= 3) {
					selectedBoard = board;
					expectedRotations = state.rotationLeft;
					break;
				}
			}
			if (selectedBoard) {
				break;
			}
		}
		ASSERT_TRUE(selectedBoard);

		auto player = createAiPlayer(
			ai,
			AiMovementStyle::Blitz,
			1,
			DefaultPlayerData{},
			std::move(*selectedBoard));
		int rotations = 0;
		mw::signals::ScopedConnection connection = player->playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
			if (const auto* move = std::get_if<UpdateMove>(&event); move && move->move == tetris::Move::RotateLeft) {
				++rotations;
			}
		});

		// When
		player->update(1.0);
		player->update(0.5);
		for (int update = 0; update < expectedRotations + 1; ++update) {
			player->update(0.0);
		}

		// Then
		EXPECT_EQ(expectedRotations, rotations);
	}

	TEST(PlayerTest, aiUsesConfiguredSearchDepth) {
		// Given
		tetris::Ai ai{tetris::AiWeights{
			.landingHeight = -9.0283509f,
			.rowTransitions = -10.0274359f,
			.columnTransitions = -20.f,
			.holes = -20.f,
			.cumulativeWells = 0.30675884f,
			.nonTetrisClear = -15.8187891f,
			.tetrisWellDepth = 0.868612966f,
			.tetrisReadyCells = 8.f,
			.wellObstructions = -16.8209823f,
			.topOutRisk = -3.91938847f,
		}};
		constexpr tetris::BlockType blockTypes[]{
			tetris::BlockType::I,
			tetris::BlockType::J,
			tetris::BlockType::L,
			tetris::BlockType::O,
			tetris::BlockType::S,
			tetris::BlockType::T,
			tetris::BlockType::Z,
		};
		std::optional<tetris::TetrisBoard> selectedBoard;
		tetris::Ai::State expectedState;
		for (const auto current : blockTypes) {
			for (const auto next : blockTypes) {
				const tetris::Block block{current, TetrisWidth / 2 - 1, 0};
				tetris::TetrisBoard board{{}, TetrisWidth, TetrisHeight, block, next};
				board.update(tetris::Move::DownGravity);
				const auto depthOne = ai.calculateBestState(board, 1);
				const auto depthTwo = ai.calculateBestState(board, 2);
				if (depthOne.left != depthTwo.left || depthOne.rotationLeft != depthTwo.rotationLeft) {
					selectedBoard = board;
					expectedState = depthTwo;
					break;
				}
			}
			if (selectedBoard) {
				break;
			}
		}
		ASSERT_TRUE(selectedBoard);
		auto player = createAiPlayer(
			ai,
			AiMovementStyle::Blitz,
			2,
			DefaultPlayerData{},
			std::move(*selectedBoard));
		int rotations = 0;
		int movesLeft = 0;
		int movesRight = 0;
		mw::signals::ScopedConnection connection = player->playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
			const auto* move = std::get_if<UpdateMove>(&event);
			if (!move) {
				return;
			}
			rotations += move->move == tetris::Move::RotateLeft;
			movesLeft += move->move == tetris::Move::Left;
			movesRight += move->move == tetris::Move::Right;
		});

		// When
		player->update(0.0);

		// Then
		EXPECT_EQ(rotations, expectedState.rotationLeft);
		EXPECT_EQ(movesLeft, std::max(expectedState.left, 0));
		EXPECT_EQ(movesRight, std::max(-expectedState.left, 0));
	}

	TEST(PlayerTest, sharedProfileEditsUpdateTimingForEveryHuman) {
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto device = devices.getDefaultDevice1();
		auto customProfile = profiles->duplicateProfile(
			device->getGuid(),
			ControlProfiles::BalancedProfileId,
			"Shared",
			{300, 40});
		ASSERT_TRUE(customProfile);
		auto player1 = createHumanPlayer(device, profiles);
		auto player2 = createHumanPlayer(device, profiles);
		ASSERT_EQ(player1->getProfileId(), *customProfile);
		ASSERT_EQ(player2->getProfileId(), *customProfile);

		devices.eventUpdate(keyboardEvent(SDLK_LEFT, SDL_EVENT_KEY_DOWN));
		EXPECT_EQ(countMoves(*player1, tetris::Move::Left), 1);
		EXPECT_EQ(countMoves(*player2, tetris::Move::Left), 1);
		devices.tick();
		player1->update(0.15);
		player2->update(0.15);

		ASSERT_TRUE(profiles->editProfile(*customProfile, "Shared Edited", {100, 40}));
		int player1Moves = 0;
		int player2Moves = 0;
		mw::signals::ScopedConnection connection1 = player1->playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
			if (const auto* move = std::get_if<UpdateMove>(&event); move && move->move == tetris::Move::Left) {
				++player1Moves;
			}
		});
		mw::signals::ScopedConnection connection2 = player2->playerBoardUpdate.connect([&](const PlayerBoardEvent& event) {
			if (const auto* move = std::get_if<UpdateMove>(&event); move && move->move == tetris::Move::Left) {
				++player2Moves;
			}
		});
		player1->update(0.11);
		player2->update(0.11);

		EXPECT_EQ(player1Moves, 1);
		EXPECT_EQ(player2Moves, 1);
	}

	TEST(PlayerTest, rapidPressesAreDeliveredIndependentlyToPlayersSharingDevice) {
		// Given
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto device = devices.getDefaultDevice1();
		auto player1 = createHumanPlayer(device, profiles);
		auto player2 = createHumanPlayer(device, profiles);
		devices.eventUpdate(keyboardEvent(SDLK_LEFT, SDL_EVENT_KEY_DOWN));
		devices.eventUpdate(keyboardEvent(SDLK_LEFT, SDL_EVENT_KEY_UP));
		devices.tick();
		devices.tick();
		devices.eventUpdate(keyboardEvent(SDLK_LEFT, SDL_EVENT_KEY_DOWN));

		// When
		const auto player1Moves = countMoves(*player1, tetris::Move::Left);
		const auto player2Moves = countMoves(*player2, tetris::Move::Left);

		// Then
		EXPECT_EQ(player1Moves, 2);
		EXPECT_EQ(player2Moves, 2);
	}

	TEST(PlayerTest, restartDiscardsQueuedCommands) {
		// Given
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto player = createHumanPlayer(devices.getDefaultDevice1(), profiles);
		devices.eventUpdate(keyboardEvent(SDLK_UP, SDL_EVENT_KEY_DOWN));

		// When
		player->updateRestart(tetris::BlockType::O, tetris::BlockType::T);

		// Then
		EXPECT_EQ(countMoves(*player, tetris::Move::RotateLeft), 0);
	}

	TEST(PlayerTest, inputResetDiscardsQueuedCommands) {
		// Given
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto player = createHumanPlayer(devices.getDefaultDevice1(), profiles);
		devices.eventUpdate(keyboardEvent(SDLK_UP, SDL_EVENT_KEY_DOWN));

		// When
		devices.clearInput();

		// Then
		EXPECT_EQ(countMoves(*player, tetris::Move::RotateLeft), 0);
		EXPECT_EQ(devices.getDefaultDevice1()->getInput(), Input{});
	}

	TEST(PlayerTest, deviceSwitchAndRemappingDiscardQueuedCommands) {
		// Given
		auto profiles = std::make_shared<ControlProfiles>();
		DeviceManager devices;
		auto player = createHumanPlayer(devices.getDefaultDevice1(), profiles);
		devices.eventUpdate(keyboardEvent(SDLK_UP, SDL_EVENT_KEY_DOWN));

		// When
		ASSERT_TRUE(player->setDevice(devices.getDefaultDevice2()));
		devices.eventUpdate(keyboardEvent(SDLK_W, SDL_EVENT_KEY_DOWN));
		devices.beginMapping(*devices.getDefaultDevice2());

		// Then
		EXPECT_EQ(countMoves(*player, tetris::Move::RotateLeft), 0);
	}

}
