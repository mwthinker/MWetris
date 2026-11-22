#include <gtest/gtest.h>

#include <tetris/ai.h>

#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tetris;

namespace {

	constexpr int TetrisWidth = 10;
	constexpr int TetrisHeight = 24;

	bool blockEqual(const Block& block1, const Block& block2) {
		if (block1.getSize() != block2.getSize()) {
			return false;
		}
		for (int i = 0; i < block1.getSize(); ++i) {
			if (block1[i] != block2[i]) {
				return false;
			}
		}
		if (block1.getBlockType() != block2.getBlockType()) {
			return false;
		}
		if (block1.getNumberOfRotations() != block2.getNumberOfRotations()) {
			return false;
		}
		if (block1.getCurrentRotation() != block2.getCurrentRotation()) {
			return false;
		}
		if (block1.getStartColumn() != block2.getStartColumn()) {
			return false;
		}
		if (block1.getRotationSquare() != block2.getRotationSquare()) {
			return false;
		}
		return true;
	}

	// Diagram rows are top-first: X is occupied and _ is empty.
	TetrisBoard boardFromDiagram(std::string_view diagram, int boardHeight = 0, 
		std::optional<Block> currentBlock = std::nullopt, BlockType nextBlock = BlockType::I) {
		
		std::vector<std::string> rows;
		std::string row;
		for (const char cell : diagram) {
			switch (cell) {
				case 'X':
					[[fallthrough]];
				case '_':
					row.push_back(cell);
					break;
				case '\n':
					if (!row.empty()) {
						rows.push_back(std::move(row));
						row.clear();
					}
					break;
				case ' ':
					[[fallthrough]];
				case '\t':
					[[fallthrough]];
				case '\r':
					break;
				default:
					throw std::invalid_argument{"Board diagram accepts only X and _ cells"};
			}
		}
		if (!row.empty()) {
			rows.push_back(std::move(row));
		}
		if (rows.empty()) {
			throw std::invalid_argument{"Board diagram must contain at least one row"};
		}

		const int width = static_cast<int>(rows.front().size());
		for (const auto& diagramRow : rows) {
			if (std::ssize(diagramRow) != width) {
				throw std::invalid_argument{"Board diagram rows must have equal width"};
			}
		}
		const int actualHeight = boardHeight == 0
			? static_cast<int>(rows.size())
			: boardHeight;
		if (actualHeight < std::ssize(rows)) {
			throw std::invalid_argument{"Board height cannot be smaller than the diagram"};
		}

		std::vector<BlockType> squares;
		squares.reserve(width * rows.size());
		for (const auto& diagramRow : rows | std::views::reverse) {
			for (const char cell : diagramRow) {
				squares.push_back(cell == 'X' ? BlockType::I : BlockType::Empty);
			}
		}

		const Block actualCurrentBlock = currentBlock.value_or(
			Block{BlockType::I, width / 2, actualHeight + 4});
		return TetrisBoard{squares, width, actualHeight, actualCurrentBlock, nextBlock};
	}

	TetrisBoard createAiTestBoard() {
		const Block current{BlockType::I, 4, 20};
		auto board = boardFromDiagram(R"board(
			_________X
			_________X
			_______X_X
			__XX__XXXX
			XXXX_XXXXX
			_XXX__XX_X
			XXXX_XXXXX
			_XXX_XXXXX
			_XXXXX_XXX
			XX_XX_XXXX
			XXXXXXX_X_
			_XX_X_X_XX
			_XX_XXXX_X
			XXXX_XXX__
			X_XX_XXXXX
			_XXXXXX___
		)board", TetrisHeight, current, BlockType::Z);
		board.update(Move::DownGround);
		return board;
	}

}

class TetrisTest : public ::testing::Test {
protected:

	TetrisTest() {

	}

	~TetrisTest() override {}

	void SetUp() override {}

	void TearDown() override {}
};

TEST_F(TetrisTest, squareConstructorGiveCorrectResult) {
	const Square sq{1, 5};

	EXPECT_EQ(1, sq.column);
	EXPECT_EQ(5, sq.row);
}

TEST_F(TetrisTest, squareCopy) {
	const Square sq{1, 5};
	const Square sqCopy = sq;
	EXPECT_EQ(sq.column, sqCopy.column);
	EXPECT_EQ(sq.row, sqCopy.row);
}

TEST_F(TetrisTest, squareEquality) {
	const Square sq{1, 5};
	Square sqCopy = sq;
	++sqCopy.row;

	EXPECT_TRUE(sqCopy != sq);
	EXPECT_TRUE(!(sqCopy == sq));

	sqCopy = sq;
	++sqCopy.column;

	EXPECT_TRUE(sqCopy != sq);
	EXPECT_TRUE(!(sqCopy == sq));
}

TEST_F(TetrisTest, moveBlockDown) {
	Block block{BlockType::J, 0, 0};

	block.moveDown();
	Block tmpBlock{BlockType::J, 0, -1};
	EXPECT_TRUE(blockEqual(tmpBlock, block));

	block.moveDown();
	block.moveDown();
	tmpBlock = Block{BlockType::J, 0, -3};
	EXPECT_TRUE(blockEqual(tmpBlock, block));
}

TEST_F(TetrisTest, moveBlockLeft) {
	Block block{BlockType::J, 0, 0};

	block.moveLeft();
	Block tmpBlock{BlockType::J, -1, 0};
	EXPECT_TRUE(blockEqual(tmpBlock, block));

	block.moveLeft();
	block.moveLeft();
	tmpBlock = Block{BlockType::J, -3, 0};
	EXPECT_TRUE(blockEqual(tmpBlock, block));
}

TEST_F(TetrisTest, moveBlockRight) {
	Block block{BlockType::J, 0, 0};

	block.moveRight();
	Block tmpBlock{BlockType::J, 1, 0};
	EXPECT_TRUE(blockEqual(tmpBlock, block));;

	block.moveRight();
	block.moveRight();
	tmpBlock = Block{BlockType::J, 3, 0};
	EXPECT_TRUE(blockEqual(tmpBlock, block));;
}

TEST_F(TetrisTest, rotateBlockClockwise) {
	Block block{BlockType::J, 0, 0};
	EXPECT_EQ(4, block.getNumberOfRotations());

	Block tmpBlock = block;
	block.rotateLeft();
	EXPECT_TRUE(!blockEqual(block, tmpBlock));
	block.rotateLeft();
	EXPECT_TRUE(!blockEqual(block, tmpBlock));
	block.rotateLeft();
	EXPECT_TRUE(!blockEqual(block, tmpBlock));
	block.rotateLeft();
	EXPECT_TRUE(blockEqual(block, tmpBlock));
}

TEST_F(TetrisTest, rotateBlockCounterClockwise) {
	Block block{BlockType::J, 0, 0};
	EXPECT_EQ(4, block.getNumberOfRotations());

	Block tmpBlock = block;
	block.rotateRight();
	EXPECT_TRUE(!blockEqual(block, tmpBlock));
	block.rotateRight();
	EXPECT_TRUE(!blockEqual(block, tmpBlock));
	block.rotateRight();
	EXPECT_TRUE(!blockEqual(block, tmpBlock));
	block.rotateRight();
	EXPECT_TRUE(blockEqual(block, tmpBlock));
}

TEST_F(TetrisTest, rotateBlockInBothDirection1_3) {
	Block block{BlockType::J, 0, 0};
	EXPECT_EQ(4, block.getNumberOfRotations());

	const Block copyBlock = block;
	Block rightBlock = block;
	rightBlock.rotateRight();
	rightBlock.rotateRight();
	rightBlock.rotateRight();
	block.rotateLeft(); // One step.
	EXPECT_TRUE(!blockEqual(block, copyBlock));
	EXPECT_TRUE(!blockEqual(rightBlock, copyBlock));
	EXPECT_TRUE(blockEqual(block, rightBlock));
}

TEST_F(TetrisTest, rotateBlockInBothDirection2_2) {
	Block block{BlockType::J, 0, 0};
	EXPECT_EQ(4, block.getNumberOfRotations());

	const Block copyBlock = block;
	Block rightBlock = block;
	rightBlock.rotateRight();
	rightBlock.rotateRight();
	block.rotateLeft(); // One step.
	block.rotateLeft(); // Two step.
	EXPECT_TRUE(!blockEqual(block, copyBlock));
	EXPECT_TRUE(!blockEqual(rightBlock, copyBlock));
	EXPECT_TRUE(blockEqual(block, rightBlock));
}

TEST_F(TetrisTest, boardIsGameOver) {
	const BlockType firstNextBlockType = BlockType::L;
	const BlockType firstCurrentBlockType = BlockType::S;
	TetrisBoard board{TetrisWidth, TetrisHeight, firstCurrentBlockType, firstNextBlockType};

	EXPECT_FALSE(board.isGameOver());
	EXPECT_EQ(TetrisWidth, board.getColumns());
	EXPECT_EQ(TetrisHeight, board.getRows());
	//EXPECT_EQ(firstCurrentBlockType, board.getBlockType());
	EXPECT_EQ(firstNextBlockType, board.getNextBlockType());

	const BlockType newBlockType = BlockType::I;
	EXPECT_TRUE(newBlockType != board.getNextBlockType());
	board.setNextBlock(newBlockType);
	EXPECT_EQ(newBlockType, board.getNextBlockType());
}

TEST_F(TetrisTest, gravityLocksHardDroppedBlock) {
	TetrisBoard board{TetrisWidth, TetrisHeight, BlockType::O, BlockType::Z};
	const Block startBlock = board.getBlock();

	board.update(Move::DownGround);
	EXPECT_FALSE(blockEqual(startBlock, board.getBlock()));
	board.update(Move::DownGravity);

	EXPECT_EQ(BlockType::Z, board.getCurrentBlockType());
}

TEST_F(TetrisTest, aiEvaluationLocksCandidateBeforeScoringBoard) {
	TetrisBoard board{TetrisWidth, TetrisHeight, BlockType::O, BlockType::Z};
	Ai ai{AiWeights{
		.landingHeight = 0.f,
		.holes = -1.f,
		.cumulativeWells = 0.f,
		.holeDepth = 0.f,
	}};

	ai.moveBlockToGroundCalculateValue({}, board);

	int occupiedSquares = 0;
	for (const auto square : board.getBoardVector()) {
		if (square != BlockType::Empty) {
			++occupiedSquares;
		}
	}
	EXPECT_EQ(4, occupiedSquares);
	EXPECT_EQ(BlockType::Z, board.getCurrentBlockType());
}

TEST_F(TetrisTest, aiEvaluationAppliesConfiguredFeatureWeights) {
	// Given
	TetrisBoard board{TetrisWidth, TetrisHeight, BlockType::O, BlockType::Z};
	auto expectedBoard = board;
	moveBlockToBeforeImpact(Ai::State{}, expectedBoard);
	const float expectedValue = 2.f * calculateBlockMeanHeight(expectedBoard.getBlock());
	Ai ai{AiWeights{
		.landingHeight = 2.f,
		.holes = 0.f,
		.cumulativeWells = 0.f,
		.holeDepth = 0.f,
	}};

	// When
	const float value = ai.moveBlockToGroundCalculateValue({}, board);

	// Then
	EXPECT_FLOAT_EQ(expectedValue, value);
}

TEST_F(TetrisTest, aiCalculatesBoardFeatures) {
	auto board = createAiTestBoard();

	EXPECT_EQ(15, calculateHighestUsedRow(board));
	EXPECT_FLOAT_EQ(9.5f, calculateBlockMeanHeight(board.getBlock()));
	EXPECT_EQ(4, calculateErodedPieces(board));

	board.update(Move::DownGravity);
	EXPECT_EQ(13, calculateHighestUsedRow(board));
	EXPECT_EQ(78, calculateRowTransitions(board));
	EXPECT_EQ(54, calculateColumnTransitions(board));
	EXPECT_EQ(22, calculateNumberOfHoles(board));
	EXPECT_EQ(8, calculateCumulativeWells(board));
	EXPECT_EQ(62, calculateHoleDepth(board));
	EXPECT_EQ(9, calculateRowHoles(board));
}

TEST_F(TetrisTest, transitionsCountBothSidesOfEmptyRegions) {
	const auto board = boardFromDiagram(R"board(
		XXXXX
		XXXXX
		XX_XX
		XXXXX
		XXXXX
	)board");

	EXPECT_EQ(2, calculateRowTransitions(board));
	EXPECT_EQ(12, calculateColumnTransitions(board));
}

TEST_F(TetrisTest, numberOfHolesCountsEveryBuriedEmptyCell) {
	const auto board = boardFromDiagram(R"board(
		XXXXX
		XX_XX
		XX_XX
		XX_XX
		XXXXX
	)board");

	EXPECT_EQ(3, calculateNumberOfHoles(board));
}

TEST_F(TetrisTest, cumulativeWellsUsesTriangularDepthSum) {
	const auto board = boardFromDiagram(R"board(
		_____
		XX_XX
		XX_XX
		XX_XX
		XX_XX
	)board");

	EXPECT_EQ(10, calculateCumulativeWells(board));
}

TEST_F(TetrisTest, cumulativeWellsCountsSegmentsSeparatedByIrregularSides) {
	const auto board = boardFromDiagram(R"board(
		XX_XX
		XX_XX
		X___X
		X___X
		XX_XX
		XX_XX
	)board");

	EXPECT_EQ(6, calculateCumulativeWells(board));
}

TEST_F(TetrisTest, highestUsedRowIsNegativeForEmptyBoard) {
	const TetrisBoard board{TetrisWidth, TetrisHeight, BlockType::I, BlockType::I};

	EXPECT_EQ(-1, calculateHighestUsedRow(board));
}

TEST_F(TetrisTest, blockMeanHeightUsesPieceVerticalMidpoint) {
	TetrisBoard verticalBoard{TetrisWidth, TetrisHeight, BlockType::I, BlockType::I};
	verticalBoard.update(Move::DownGround);

	TetrisBoard horizontalBoard{TetrisWidth, TetrisHeight, BlockType::I, BlockType::I};
	horizontalBoard.update(Move::RotateLeft);
	horizontalBoard.update(Move::DownGround);

	EXPECT_FLOAT_EQ(1.5f, calculateBlockMeanHeight(verticalBoard.getBlock()));
	EXPECT_FLOAT_EQ(0.0f, calculateBlockMeanHeight(horizontalBoard.getBlock()));
}
