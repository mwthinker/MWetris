#include "ai.h"

#include <limits>
#include <cmath>

namespace tetris {

	namespace {

		// Calculate and return all possible states for the block provided.
		std::vector<Ai::State> calculateAllPossibleStates(const TetrisBoard& board, Block block) {
			std::vector<Ai::State> states;

			// Valid block position?
			if (!board.collision(block)) {
				// Go through all rotations for the block.
				for (int rotationLeft = 0; rotationLeft <= block.getNumberOfRotations(); ++rotationLeft, block.rotateLeft()) {
					// Go left.
					Block horizontal = block;
					horizontal.moveLeft();

					int stepsLeft = 1;
					while (!board.collision(horizontal)) { // Go left until obstacle.
						Block vertical = horizontal;
						int stepsDown = 1;
						vertical.moveDown();
						while (!board.collision(vertical)) {
							++stepsDown;
							vertical.moveDown();
						}
						states.push_back(Ai::State{stepsLeft, rotationLeft});

						++stepsLeft;
						horizontal.moveLeft();
					}

					stepsLeft = 0;

					horizontal = block;
					while (!board.collision(horizontal)) { // Go right until obstacle.
						Block vertical = horizontal;
						int stepsDown = 1;
						vertical.moveDown();
						while (!board.collision(vertical)) {
							++stepsDown;
							vertical.moveDown();
						}
						states.push_back(Ai::State{stepsLeft, rotationLeft});

						--stepsLeft;
						horizontal.moveRight();
					}
				}
			}
			return states;
		}

		bool isAtLeastOneFilledSquareAbowe(int x, int y, const TetrisBoard& board, size_t highestRow) {
			for (++y; y <= highestRow; ++y) {
				if (board.getBlockType(x, y) != BlockType::Empty) {
					return true;
				}
			}
			return false;
		}

	}

	RowRoughness calculateRowRoughness(const TetrisBoard& board, int highestUsedRow) {
		RowRoughness rowRoughness{};
		int holes = 0;
		for (int row = 0; row < highestUsedRow; ++row) {
			bool lastHole = board.getBlockType(0, row) == BlockType::Empty;
			for (int column = 0; column < board.getColumns(); ++column) {
				bool hole = board.getBlockType(column, row) == BlockType::Empty;
				if (lastHole != hole) {
					rowRoughness.holes += 1;
					lastHole = hole;
				}
				if (!hole) {
					rowRoughness.rowSum += row;
					++holes;
				}
			}
		}
		return rowRoughness;
	}

	ColumnRoughness calculateColumnHoles(const TetrisBoard& board, int highestUsedRow) {
		ColumnRoughness roughness{};
		int lastColumnNbr;
		for (int column = 0; column < board.getColumns(); ++column) {
			bool lastHole = board.getBlockType(column, 0) == BlockType::Empty;
			int columnNbr = lastHole ? 0 : 1;
			for (int row = 1; row < highestUsedRow; ++row) {
				bool hole = board.getBlockType(column, row) == BlockType::Empty;
				if (lastHole != hole) {
					roughness.holes += 1;
					lastHole = hole;
				}
				if (!hole) {
					++columnNbr;
				}
			}
			if (column != 0) {
				roughness.bumpiness += std::abs(lastColumnNbr - columnNbr);
			}
			lastColumnNbr = columnNbr;
		}
		return roughness;
	}

	// Dellacherie landing height (f1), calculated before the block is locked.
	float calculateBlockMeanHeight(const Block& block) {
		int blockMeanHeight = 0;
		for (const auto& sq : block) {
			blockMeanHeight += sq.row;
		}
		return (float)blockMeanHeight / block.getSize();
	}

	// Calculate the cleared lines times the current blocks square contribution to the cleared lines. 
	// Calculation is perfomed before the block is part of the board.
	int calculateErodedPieces(const TetrisBoard& board) { // f2
		int w = board.getColumns();
		int h = board.getRows();
		const Block& block = board.getBlock();

		int clearedLines = 0;
		int contribution = 0;
		for (int y = 0; y < 4; ++y) {
			int row = block.getLowestRow() + y;
			int filled = board.calculateSquaresFilled(row);
			int rowContribution = 0;
			for (const Square& sq : block) {
				if (sq.row == row) {
					++rowContribution;
				}
			}
			if (filled + rowContribution == w) {
				// Line is full.
				clearedLines += 1;
				contribution += rowContribution;
			}
		}
		return clearedLines * contribution;
	}

	// Calculate the number of filled cells adjacent to empty cells summed of all rows.
	int calculateRowTransitions(const TetrisBoard& board) { // f3
		const int w = board.getColumns();
		const int h = board.getRows();

		int holes = 0;
		for (int y = 0; y < h; ++y) {
			bool lastFilled = true; // Left wall counts as filled.
			for (int x = 0; x < w; ++x) {
				bool filled = board.getBlockType(x, y) != BlockType::Empty;
				if (lastFilled != filled) {
					++holes;
				}
				lastFilled = filled;
			}
			if (!lastFilled) {
				++holes;
			}
		}
		return holes;
	}

	// Calculate the number of filled cells adjacent to empty cells summed of all columns.
	int calculateColumnTransitions(const TetrisBoard& board) { // f4
		const int w = board.getColumns();
		const int h = board.getRows();
		const auto highestRow = calculateHighestUsedRow(board) + 1; // One higher, should be a empty square.

		int holes = 0;
		for (int x = 0; x < w; ++x) {
			bool lastFilled = true; // Upper limit counts as filled.
			for (int y = 0; y <= highestRow; ++y) {
				bool filled = board.getBlockType(x, y) != BlockType::Empty;
				if (lastFilled != filled) {
					++holes;
				}
				lastFilled = filled;
			}
			if (!lastFilled) {
				++holes;
			}
		}
		return holes;
	}

	// Calculate the number of holes, the number of empty cells with at least one filled cell above.
	int calculateNumberOfHoles(const TetrisBoard& board) { // f5
		const auto w = board.getColumns();
		const auto h = board.getRows();
		const auto highestRow = calculateHighestUsedRow(board);

		int holes = 0;
		for (int x = 0; x < w; ++x) {
			bool foundFirstFilled = false; // Is always empty at the top. No hole.
			for (int y = highestRow; y >= 0; --y) {
				bool empty = board.getBlockType(x, y) == BlockType::Empty;
				if (!empty) {
					foundFirstFilled = true;
				}
				if (empty && foundFirstFilled) {
					++holes;
				}
			}
		}
		return holes;
	}

	// Calculate the sum of the accumulated depths of the wells.
	int calculateCumulativeWells(const TetrisBoard& board) { // f6
		auto w = board.getColumns();
		auto h = board.getRows();

		int cumulativeWells = 0;
		for (int x = 0; x < w; ++x) {
			int cumulative = 0;
			for (int y = h - 1; y >= 0; --y) {
				bool empty = board.getBlockType(x, y) == BlockType::Empty;
				bool neighborsFilled = board.getBlockType(x - 1, y) != BlockType::Empty && board.getBlockType(x + 1, y) != BlockType::Empty;
				if (!empty) {
					break;
				}
				if (neighborsFilled) {
					++cumulative;
				} else {
					cumulativeWells += cumulative * (cumulative + 1) / 2;
					cumulative = 0;
				}
			}
			cumulativeWells += cumulative * (cumulative + 1) / 2;
		}
		return cumulativeWells;
	}

	// Calculate the number of filled cells above holes summed over all columns.
	int calculateHoleDepth(const TetrisBoard& board) { // f7
		int w = board.getColumns();
		int h = board.getRows();
		const auto highestRow = calculateHighestUsedRow(board);

		int filled = 0;
		for (int x = 0; x < w; ++x) {
			bool foundEmpty = false;
			for (int y = 0; y <= highestRow; ++y) {
				bool empty = board.getBlockType(x, y) == BlockType::Empty;
				if (empty) {
					foundEmpty = true;
				}
				if (foundEmpty && !empty) {
					++filled;
				}
			}
		}
		return filled;
	}

	// Calculate the number of rows containing at least one hole.
	int calculateRowHoles(const TetrisBoard& board) { // f8
		int w = board.getColumns();
		int h = board.getRows();
		const auto highestRow = calculateHighestUsedRow(board);

		int rows = 0;
		for (int y = 0; y <= highestRow; ++y) {
			for (int x = 0; x < w; ++x) {
				bool empty = board.getBlockType(x, y) == BlockType::Empty;
				if (empty && isAtLeastOneFilledSquareAbowe(x, y, board, highestRow)) {
					++rows;
					break;
				}
			}
		}
		return rows;
	}

	int calculateCompletedRows(const TetrisBoard& board) {
		int completedRows = 0;
		for (int row = 0; row < board.getRows(); ++row) {
			int occupied = board.calculateSquaresFilled(row);
			for (const auto& square : board.getBlock()) {
				if (square.row == row) {
					++occupied;
				}
			}
			if (occupied == board.getColumns()) {
				++completedRows;
			}
		}
		return completedRows;
	}

	TetrisWellFeatures calculateTetrisWellFeatures(const TetrisBoard& board, int wellColumn) {
		TetrisWellFeatures features{};
		const int rows = std::min(4, board.getRows());
		for (int row = 0; row < rows; ++row) {
			const bool wellOccupied = board.getBlockType(wellColumn, row) != BlockType::Empty;
			if (!wellOccupied && features.depth == row) {
				++features.depth;
			}
			if (wellOccupied) {
				++features.obstructions;
			}
			for (int column = 0; column < board.getColumns(); ++column) {
				if (column != wellColumn && board.getBlockType(column, row) != BlockType::Empty) {
					++features.readyCells;
				}
			}
		}
		return features;
	}

	int calculateTopOutRisk(const TetrisBoard& board) {
		int occupied = 0;
		const int firstRow = std::max(0, board.getRows() - 4);
		for (int row = firstRow; row < board.getRows(); ++row) {
			occupied += board.calculateSquaresFilled(row);
		}
		return occupied;
	}

	int calculateHighestUsedRow(const TetrisBoard& board) {
		const auto& v = board.getBoardVector();
		auto it = std::find_if(v.rbegin(), v.rend(), [](BlockType blockType) {
			return BlockType::Empty != blockType;
		});
		if (it == v.rend()) {
			return -1;
		}
		const auto index = std::distance(v.begin(), std::prev(it.base()));
		return static_cast<int>(index / board.getColumns());
	}

	int calculateBlockEdges(const TetrisBoard& board, const Block& block) {
		int edges = 0;
		for (const auto& sq : block) {
			board.getBlockType(sq.column - 1, sq.row) != BlockType::Empty ? ++edges : 0;
			board.getBlockType(sq.column, sq.row - 1) != BlockType::Empty ? ++edges : 0;
			board.getBlockType(sq.column + 1, sq.row) != BlockType::Empty ? ++edges : 0;
		}
		return edges;
	}
	
	Ai::State Ai::calculateBestState(const TetrisBoard& board, int depth) {
		if (depth >= 2) {
			return calculateBestStateRecursive(board, 2);
		} else if (depth == 1) {
			return calculateBestStateRecursive(board, 1);
		} else {
			return calculateBestStateRecursive(board, 0);
		}
	}

	Ai::State Ai::calculateBestStateRecursive(const TetrisBoard& board, int depth) {
		Ai::State bestState;

		if (depth > 0) {
			std::vector<Ai::State> states = calculateAllPossibleStates(board, board.getBlock());

			for (const auto& state : states) {
				TetrisBoard childBoard{board};

				if (depth == 2) {
					moveBlockToBeforeImpact(state, childBoard);

					// Impact, the block is now a part of the board.
					childBoard.update(Move::DownGravity);

					State childState = calculateBestStateRecursive(childBoard, 1);

					if (childState.value > bestState.value) {
						bestState = state;
						// Only updating the value from the child.
						bestState.value = childState.value;
					}
				} else {
					float value = moveBlockToGroundCalculateValue(state, childBoard);
					if (value > bestState.value) {
						bestState = state;
						bestState.value = value;
					}
				}
			}
		}
		return bestState;
	}

	float Ai::moveBlockToGroundCalculateValue(const State& state, TetrisBoard& board) {
		moveBlockToBeforeImpact(state, board);
		float value = 0.f;
		if (weights_.landingHeight != 0.f) {
			value += weights_.landingHeight * calculateBlockMeanHeight(board.getBlock());
		}
		if (weights_.erodedPieces != 0.f) {
			value += weights_.erodedPieces * static_cast<float>(calculateErodedPieces(board));
		}
		const int completedRows = calculateCompletedRows(board);
		if (weights_.fourLineClear != 0.f && completedRows == 4) {
			value += weights_.fourLineClear;
		}
		if (weights_.nonTetrisClear != 0.f && completedRows >= 1 && completedRows <= 3) {
			value += weights_.nonTetrisClear * static_cast<float>(completedRows);
		}
		board.update(Move::DownGravity);
		if (weights_.rowTransitions != 0.f) {
			value += weights_.rowTransitions * static_cast<float>(calculateRowTransitions(board));
		}
		if (weights_.columnTransitions != 0.f) {
			value += weights_.columnTransitions * static_cast<float>(calculateColumnTransitions(board));
		}
		if (weights_.holes != 0.f) {
			value += weights_.holes * static_cast<float>(calculateNumberOfHoles(board));
		}
		if (weights_.cumulativeWells != 0.f) {
			value += weights_.cumulativeWells * static_cast<float>(calculateCumulativeWells(board));
		}
		if (weights_.holeDepth != 0.f) {
			value += weights_.holeDepth * static_cast<float>(calculateHoleDepth(board));
		}
		if (weights_.tetrisWellDepth != 0.f || weights_.tetrisReadyCells != 0.f || weights_.wellObstructions != 0.f) {
			const auto calculateWellValue = [this, &board](int column) {
				const auto features = calculateTetrisWellFeatures(board, column);
				return weights_.tetrisWellDepth * static_cast<float>(features.depth)
					+ weights_.tetrisReadyCells * static_cast<float>(features.readyCells)
					+ weights_.wellObstructions * static_cast<float>(features.obstructions);
			};
			value += std::max(calculateWellValue(0), calculateWellValue(board.getColumns() - 1));
		}
		if (weights_.topOutRisk != 0.f) {
			value += weights_.topOutRisk * static_cast<float>(calculateTopOutRisk(board));
		}
		return value;
	}

}
