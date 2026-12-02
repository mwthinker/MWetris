#include "flags.h"

#include <gtest/gtest.h>

#include <chrono>
#include <initializer_list>
#include <limits>
#include <queue>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

	Flags parseFlags(const std::initializer_list<const char*> arguments) {
		return Flags{static_cast<int>(arguments.size()), arguments.begin()};
	}

	std::vector<std::string> outputs(std::queue<std::string> outputQueue) {
		std::vector<std::string> result;
		while (!outputQueue.empty()) {
			result.push_back(outputQueue.front());
			outputQueue.pop();
		}
		return result;
	}

}

TEST(FlagsTest, defaultsAreAppliedWhenNoArgumentsAreProvided) {
	// Given
	const std::vector<std::string> expectedOutputs{
		"time",
		"turns",
		"cleared-rows-1",
		"cleared-rows-2",
		"cleared-rows-3",
		"cleared-rows-4",
	};

	// When
	const auto flags = parseFlags({"TetrisEngine"});

	// Then
	EXPECT_EQ(std::chrono::milliseconds{0}, flags.delay_);
	EXPECT_EQ(1, flags.depth_);
	EXPECT_EQ(std::numeric_limits<int>::max(), flags.maxNbrBlocks_);
	EXPECT_EQ(std::numeric_limits<int>::max(), flags.maxClearedRows_);
	EXPECT_EQ(10, flags.width_);
	EXPECT_EQ(24, flags.height_);
	EXPECT_FALSE(flags.verbose_);
	EXPECT_FALSE(flags.play_);
	EXPECT_FALSE(flags.useRandomFile_);
	EXPECT_EQ(expectedOutputs, outputs(flags.outputOrder_));
}

TEST(FlagsTest, valuesAreParsedFromArguments) {
	// Given
	const auto arguments = {
		"TetrisEngine",
		"--delay", "25",
		"--depth", "2",
		"--max-nbr-blocks", "100",
		"--max-cleared-rows", "290",
		"--file-data", "blocks.txt",
		"--board-size", "12", "30",
		"--verbose",
		"--play",
	};

	// When
	const auto flags = parseFlags(arguments);

	// Then
	EXPECT_EQ(std::chrono::milliseconds{25}, flags.delay_);
	EXPECT_EQ(2, flags.depth_);
	EXPECT_EQ(100, flags.maxNbrBlocks_);
	EXPECT_EQ(290, flags.maxClearedRows_);
	EXPECT_EQ("blocks.txt", flags.randomFilePath_);
	EXPECT_TRUE(flags.useRandomFile_);
	EXPECT_EQ(12, flags.width_);
	EXPECT_EQ(30, flags.height_);
	EXPECT_TRUE(flags.verbose_);
	EXPECT_TRUE(flags.play_);
}

TEST(FlagsTest, repeatedOutputArgumentsPreserveOrder) {
	// Given
	const auto arguments = {
		"TetrisEngine",
		"--output", "cleared-rows-4",
		"-o", "time",
		"--output", "turns",
	};

	// When
	const auto flags = parseFlags(arguments);

	// Then
	EXPECT_EQ(
		(std::vector<std::string>{"cleared-rows-4", "time", "turns"}),
		outputs(flags.outputOrder_));
}

TEST(FlagsTest, namedAiWeightsAreParsedAndUnspecifiedWeightsRemainZero) {
	// Given
	const auto arguments = {
		"TetrisEngine",
		"--ai",
		"landingHeight=-1.5",
		"holes=-2",
		"holeDepth=0.25",
		"fourLineClear=10",
		"nonTetrisClear=-3",
		"tetrisWellDepth=2",
		"tetrisReadyCells=0.5",
		"wellObstructions=-4",
		"topOutRisk=-6",
	};

	// When
	const auto flags = parseFlags(arguments);
	const auto& weights = flags.ai_.getWeights();

	// Then
	EXPECT_FLOAT_EQ(-1.5f, weights.landingHeight);
	EXPECT_FLOAT_EQ(0.f, weights.erodedPieces);
	EXPECT_FLOAT_EQ(0.f, weights.rowTransitions);
	EXPECT_FLOAT_EQ(0.f, weights.columnTransitions);
	EXPECT_FLOAT_EQ(-2.f, weights.holes);
	EXPECT_FLOAT_EQ(0.f, weights.cumulativeWells);
	EXPECT_FLOAT_EQ(0.25f, weights.holeDepth);
	EXPECT_FLOAT_EQ(10.f, weights.fourLineClear);
	EXPECT_FLOAT_EQ(-3.f, weights.nonTetrisClear);
	EXPECT_FLOAT_EQ(2.f, weights.tetrisWellDepth);
	EXPECT_FLOAT_EQ(0.5f, weights.tetrisReadyCells);
	EXPECT_FLOAT_EQ(-4.f, weights.wellObstructions);
	EXPECT_FLOAT_EQ(-6.f, weights.topOutRisk);
}

TEST(FlagsTest, unknownArgumentIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--unknown"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, invalidOutputIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--output", "score"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, missingArgumentValueIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--depth"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, depthOutsideSupportedRangeIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--depth", "3"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, negativeDelayIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--delay", "-1"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, negativeMaximumTurnsIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--max-nbr-blocks", "-1"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, negativeMaximumClearedRowsIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--max-cleared-rows", "-1"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, boardWidthOutsideSupportedRangeIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--board-size", "4", "24"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, boardHeightOutsideSupportedRangeIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--board-size", "10", "100"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, aiWeightWithoutAssignmentIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--ai", "holes"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, unknownAiWeightIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--ai", "unknown=-1"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, duplicateAiWeightIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--ai", "holes=-1", "holes=-2"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}

TEST(FlagsTest, nonFiniteAiWeightIsRejected) {
	// Given
	const auto arguments = {"TetrisEngine", "--ai", "holes=nan"};

	// When / Then
	EXPECT_THROW(parseFlags(arguments), std::runtime_error);
}
