#include <gtest/gtest.h>

#include <tetris/ai.h>

using namespace tetris;

namespace {

	constexpr int TetrisWidth = 10;
	constexpr int TetrisHeight = 24;

}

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

void rotateBlock(Block& block, int rotation) {
	if (rotation > 0) {
		for (int i = 0; i < rotation; ++i) {
			block.rotateLeft();
		}
	} else {
		rotation = -1 * rotation;
		for (int i = 0; i < rotation; ++i) {
			block.rotateRight();
		}
	}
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

namespace {

	TetrisBoard createAiTestBoard() {
		const Block current{BlockType::I, 4, 20};
		const int intBoard[] = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
		0, 0, 0, 0, 0, 0, 0, 1, 0, 1,
		0, 0, 1, 1, 0, 0, 1, 1, 1, 1,
		1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
		0, 1, 1, 1, 0, 0, 1, 1, 0, 1,
		1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
		0, 1, 1, 1, 0, 1, 1, 1, 1, 1,
		0, 1, 1, 1, 1, 1, 0, 1, 1, 1,
		1, 1, 0, 1, 1, 0, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1, 0, 1, 0,
		0, 1, 1, 0, 1, 0, 1, 0, 1, 1,
		0, 1, 1, 0, 1, 1, 1, 1, 0, 1,
		1, 1, 1, 1, 0, 1, 1, 1, 0, 0,
		1, 0, 1, 1, 0, 1, 1, 1, 1, 1,
		0, 1, 1, 1, 1, 1, 1, 0, 0, 0};
		std::vector<BlockType> boardBlockTypes;

		// Take the lowest row first, and so forth.
		for (int y = 0; y < 16; ++y) {
			for (int x = 0; x < 10; ++x) {
				const int index = x + (15 - y) * 10;
				boardBlockTypes.push_back(intBoard[index] == 0 ? BlockType::Empty : BlockType::I);
			}
		}

		TetrisBoard board{boardBlockTypes, TetrisWidth, TetrisHeight, current, BlockType::Z};
		board.update(Move::DownGround);
		return board;
	}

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
	Ai ai{"-1*holes", true};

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

TEST_F(TetrisTest, aiCalculatesBoardFeatures) {
	auto board = createAiTestBoard();

	EXPECT_EQ(15, calculateHighestUsedRow(board));
	EXPECT_EQ(8, calculateLandingHeight(board.getBlock()));
	EXPECT_EQ(4, calculateErodedPieces(board));

	board.update(Move::DownGravity);
	EXPECT_EQ(13, calculateHighestUsedRow(board));
	EXPECT_EQ(58, calculateRowTransitions(board));
	EXPECT_EQ(54, calculateColumnTransitions(board));
	EXPECT_EQ(17, calculateNumberOfHoles(board));
	EXPECT_EQ(8, calculateCumulativeWells(board));
	EXPECT_EQ(62, calculateHoleDepth(board));
	EXPECT_EQ(9, calculateRowHoles(board));
}

TEST_F(TetrisTest, transitionsCountBothSidesOfEmptyRegions) {
	std::vector<BlockType> squares(5 * 5, BlockType::I);
	squares[2 + 2 * 5] = BlockType::Empty;
	const Block current{BlockType::I, 2, 10};
	const TetrisBoard board{squares, 5, 5, current, BlockType::I};

	EXPECT_EQ(2, calculateRowTransitions(board));
	EXPECT_EQ(12, calculateColumnTransitions(board));
}
