#include <gtest/gtest.h>

#include <app/game/defaultgamerules.h>

#include <vector>

namespace app::game {

	namespace {

		PlayerPtr createPlayerClearingRows(int rowsToClear, int clearedRows = 0, const DefaultPlayerData& playerData = {}) {
			constexpr int Width = 4;
			constexpr int Height = 8;
			std::vector<tetris::BlockType> board(Width * Height, tetris::BlockType::Empty);
			for (int row = 0; row < rowsToClear; ++row) {
				for (int column = 1; column < Width; ++column) {
					board[row * Width + column] = tetris::BlockType::J;
				}
			}

			auto player = createAiPlayer(
				tetris::Ai{},
				AiMovementStyle::Human,
				1,
				playerData,
				tetris::TetrisBoard{
					board,
					Width,
					Height,
					tetris::Block{tetris::BlockType::I, 0, 0},
					tetris::BlockType::O}
					);
			player->setClearedRows(clearedRows);
			return player;
		}

		DefaultPlayerData clearRows(int rowsToClear, int clearedRows = 0) {
			auto player = createPlayerClearingRows(rowsToClear, clearedRows);
			DefaultGameRules rules;
			rules.createGame({player});
			player->updateMove(tetris::Move::DownGravity);
			return std::get<DefaultPlayerData>(player->getPlayerData());
		}

	}

	TEST(DefaultGameRulesTest, startsAtLevelZero) {
		// Given
		auto player = createPlayerClearingRows(0);
		DefaultGameRules rules;

		// When
		rules.createGame({player});

		// Then
		const auto data = std::get<DefaultPlayerData>(player->getPlayerData());
		EXPECT_EQ(data.level, 0);
	}

	TEST(DefaultGameRulesTest, awardsFortyPointsForOneClearedRow) {
		// Given
		constexpr int RowsToClear{1};

		// When
		const auto data = clearRows(RowsToClear);

		// Then
		EXPECT_EQ(data.points, 40);
	}

	TEST(DefaultGameRulesTest, awardsOneHundredPointsForTwoClearedRows) {
		// Given
		constexpr int RowsToClear{2};

		// When
		const auto data = clearRows(RowsToClear);

		// Then
		EXPECT_EQ(data.points, 100);
	}

	TEST(DefaultGameRulesTest, awardsThreeHundredPointsForThreeClearedRows) {
		// Given
		constexpr int RowsToClear{3};

		// When
		const auto data = clearRows(RowsToClear);

		// Then
		EXPECT_EQ(data.points, 300);
	}

	TEST(DefaultGameRulesTest, awardsTwelveHundredPointsForFourClearedRows) {
		// Given
		constexpr int RowsToClear{4};

		// When
		const auto data = clearRows(RowsToClear);

		// Then
		EXPECT_EQ(data.points, 1200);
	}

	TEST(DefaultGameRulesTest, multipliesLineClearPointsByLevelPlusOne) {
		// Given
		constexpr int RowsToClear{3};
		constexpr int Level{2};

		// When
		const int points{calculateLineClearPoints(RowsToClear, Level)};

		// Then
		EXPECT_EQ(points, 900);
	}

	TEST(DefaultGameRulesTest, addsLineClearPointsToCurrentScore) {
		// Given
		constexpr int CurrentPoints{1200};

		// When
		const int points{CurrentPoints + calculateLineClearPoints(2, 1)};

		// Then
		EXPECT_EQ(points, 1400);
	}

	TEST(DefaultGameRulesTest, scoresAtOldLevelBeforeCrossingBoundary) {
		// Given
		constexpr int ClearedRows{9};

		// When
		const auto data = clearRows(1, ClearedRows);

		// Then
		EXPECT_EQ(data.points, 40);
		EXPECT_EQ(data.level, 1);
	}

	TEST(DefaultGameRulesTest, usesFortyEightFrameGravityAtLevelZero) {
		// Given
		constexpr int Level{0};

		// When
		const double gravity{calculateGravity(Level)};

		// Then
		EXPECT_DOUBLE_EQ(gravity, 60.0988 / 48);
	}

	TEST(DefaultGameRulesTest, keepsFiveFrameGravityFromLevelsTenThroughTwelve) {
		// Given
		constexpr double ExpectedGravity{60.0988 / 5};

		// When
		const std::array gravity{
			calculateGravity(10),
			calculateGravity(11),
			calculateGravity(12)
		};

		// Then
		EXPECT_EQ(gravity, (std::array{ExpectedGravity, ExpectedGravity, ExpectedGravity}));
	}

	TEST(DefaultGameRulesTest, capsGravityAtOneFrameForLevelsTwentyNineAndHigher) {
		// Given
		constexpr double ExpectedGravity{60.0988};

		// When
		const std::array gravity{
			calculateGravity(29),
			calculateGravity(40)
		};

		// Then
		EXPECT_EQ(gravity, (std::array{ExpectedGravity, ExpectedGravity}));
	}

	TEST(DefaultGameRulesTest, startsAtConfiguredLevel) {
		// Given
		auto player = createPlayerClearingRows(0);
		DefaultGameRules rules{{.startLevel = 9}};

		// When
		rules.createGame({player});

		// Then
		const auto data = std::get<DefaultPlayerData>(player->getPlayerData());
		EXPECT_EQ(data.level, 9);
	}

	TEST(DefaultGameRulesTest, restartReturnsToConfiguredLevel) {
		// Given
		auto player = createPlayerClearingRows(0);
		DefaultGameRules rules{{.startLevel = 12}};
		rules.createGame({player});

		// When
		rules.restart();

		// Then
		const auto data = std::get<DefaultPlayerData>(player->getPlayerData());
		EXPECT_EQ(data.level, 12);
	}

	TEST(DefaultGameRulesTest, appliesConfiguredFirstLevelTransition) {
		// Given
		constexpr int StartLevel{9};

		// When
		const std::array levels{
			levelForClearedRows(99, StartLevel),
			levelForClearedRows(100, StartLevel),
			levelForClearedRows(110, StartLevel)
		};

		// Then
		EXPECT_EQ(levels, (std::array{9, 10, 11}));
	}

	TEST(DefaultGameRulesTest, changingConfiguredStartLevelDoesNotAffectActiveGameProgression) {
		// Given
		auto player = createPlayerClearingRows(1);
		DefaultGameRules rules{{.startLevel = 0}};
		rules.createGame({player});
		rules.setConfig({.startLevel = 10});

		// When
		player->updateMove(tetris::Move::DownGravity);

		// Then
		const auto data = std::get<DefaultPlayerData>(player->getPlayerData());
		EXPECT_EQ(data.level, 0);
		EXPECT_EQ(data.startLevel, 0);
	}

	TEST(DefaultGameRulesTest, scoresBoundaryClearAtConfiguredStartingLevel) {
		// Given
		auto player = createPlayerClearingRows(1, 99);
		DefaultGameRules rules{{.startLevel = 9}};
		rules.createGame({player});

		// When
		player->updateMove(tetris::Move::DownGravity);

		// Then
		const auto data = std::get<DefaultPlayerData>(player->getPlayerData());
		EXPECT_EQ(data.points, 400);
		EXPECT_EQ(data.level, 10);
	}

	TEST(DefaultGameRulesTest, keepsLastClassicPlayerActiveAfterOpponentFinishes) {
		// Given
		auto finishedPlayer = createPlayerClearingRows(0);
		auto activePlayer = createPlayerClearingRows(0);
		DefaultGameRules rules;
		rules.createGame({finishedPlayer, activePlayer});

		// When
		finishedPlayer->updateMove(tetris::Move::GameOver);

		// Then
		EXPECT_TRUE(finishedPlayer->isGameOver());
		EXPECT_FALSE(activePlayer->isGameOver());
	}

	TEST(DefaultGameRulesTest, assignsFinalClassicPositionsByScoreAfterAllPlayersFinish) {
		// Given
		auto firstPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{
			.level = 0,
			.points = 1000,
			.position = 0,
			.startLevel = 0
		});
		auto secondPlayer = createPlayerClearingRows(4);
		DefaultGameRules rules{{.resume = true}};
		rules.createGame({firstPlayer, secondPlayer});
		firstPlayer->updateMove(tetris::Move::GameOver);
		secondPlayer->updateMove(tetris::Move::DownGravity);

		// When
		secondPlayer->updateMove(tetris::Move::GameOver);

		// Then
		const auto firstPlayerData = std::get<DefaultPlayerData>(firstPlayer->getPlayerData());
		const auto secondPlayerData = std::get<DefaultPlayerData>(secondPlayer->getPlayerData());
		EXPECT_EQ(firstPlayerData.position, 2);
		EXPECT_EQ(secondPlayerData.position, 1);
	}

	TEST(DefaultGameRulesTest, assignsClassicPositionBeforeAllPlayersFinishWhenGuaranteed) {
		// Given
		auto fourthPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 100});
		auto thirdPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 200});
		auto secondPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 300});
		auto firstPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 400});
		DefaultGameRules rules{{.resume = true}};
		rules.createGame({fourthPlayer, thirdPlayer, secondPlayer, firstPlayer});

		// When
		fourthPlayer->updateMove(tetris::Move::GameOver);

		// Then
		const auto data = std::get<DefaultPlayerData>(fourthPlayer->getPlayerData());
		EXPECT_EQ(data.position, 4);
		EXPECT_FALSE(thirdPlayer->isGameOver());
	}

	TEST(DefaultGameRulesTest, leavesClassicPositionUndecidedWhileActivePlayerCanOvertake) {
		// Given
		auto finishedPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 100});
		auto activePlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 0});
		DefaultGameRules rules{{.resume = true}};
		rules.createGame({finishedPlayer, activePlayer});

		// When
		finishedPlayer->updateMove(tetris::Move::GameOver);

		// Then
		const auto data = std::get<DefaultPlayerData>(finishedPlayer->getPlayerData());
		EXPECT_EQ(data.position, 0);
	}

	TEST(DefaultGameRulesTest, assignsClassicPositionWhenActivePlayerOvertakes) {
		// Given
		auto finishedPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 1000});
		auto activePlayer = createPlayerClearingRows(4);
		DefaultGameRules rules{{.resume = true}};
		rules.createGame({finishedPlayer, activePlayer});
		finishedPlayer->updateMove(tetris::Move::GameOver);

		// When
		activePlayer->updateMove(tetris::Move::DownGravity);

		// Then
		const auto data = std::get<DefaultPlayerData>(finishedPlayer->getPlayerData());
		EXPECT_EQ(data.position, 2);
		EXPECT_FALSE(activePlayer->isGameOver());
	}

	TEST(DefaultGameRulesTest, usesPlayerOrderToResolveGuaranteedTie) {
		// Given
		auto activePlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 100});
		auto finishedPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 100});
		DefaultGameRules rules{{.resume = true}};
		rules.createGame({activePlayer, finishedPlayer});

		// When
		finishedPlayer->updateMove(tetris::Move::GameOver);

		// Then
		const auto data = std::get<DefaultPlayerData>(finishedPlayer->getPlayerData());
		EXPECT_EQ(data.position, 2);
	}

	TEST(DefaultGameRulesTest, leavesTieUndecidedWhenActivePlayerRanksBehind) {
		// Given
		auto finishedPlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 100});
		auto activePlayer = createPlayerClearingRows(0, 0, DefaultPlayerData{.points = 100});
		DefaultGameRules rules{{.resume = true}};
		rules.createGame({finishedPlayer, activePlayer});

		// When
		finishedPlayer->updateMove(tetris::Move::GameOver);

		// Then
		const auto data = std::get<DefaultPlayerData>(finishedPlayer->getPlayerData());
		EXPECT_EQ(data.position, 0);
	}

}
