#include "flags.h"

#include <tetris/tetrisboard.h>
#include <tetris/helper.h>
#include <tetris/ai.h>

#include <fmt/core.h>

#include <array>
#include <fstream>
#include <sstream>
#include <thread>
#include <limits>
#include <queue>
#include <thread>
#include <chrono>
#include <iomanip>

using namespace std::chrono_literals;
using namespace tetris;

BlockType badRandomBlockType() {
	static auto blockType = BlockType::Z;
	if (blockType == BlockType::Z) {
		blockType = BlockType::S;
	} else {
		blockType = BlockType::Z;
	}
	return blockType;
}

BlockType readBlockType(std::ifstream& infile) {
	int data = -1;
	if (infile.is_open()) {
		if (!(infile >> data)) {
			// Restart, read from the start again.
			infile.clear();
			infile.seekg(0, std::ios::beg);
			infile >> data;
		}
	}
	if (data >= 0 && data <= 6) {
		constexpr std::array blockTypes{
			BlockType::I,
			BlockType::J,
			BlockType::L,
			BlockType::O,
			BlockType::S,
			BlockType::T,
			BlockType::Z,
		};
		return blockTypes[data];
	}
	// In order for the ai to fail.
	return badRandomBlockType();
}

struct Tetris {
	Tetris(TetrisBoard& tetrisBoard, const Flags& flags, std::ifstream& infile)
		: tetrisBoard{tetrisBoard}
		, flags{flags}
		, infile{infile} {
	}

	void updateNextBlock() {
		if (flags.useRandomFile_) {
			try {
				tetrisBoard.setNextBlock(readBlockType(infile));
			} catch (const std::ifstream::failure& error) {
				fmt::println(stderr, "Failed to read {}", flags.randomFilePath_);
				if (flags.verbose_) {
					fmt::println(stderr, "{}", error.what());
				}
				std::exit(1);
			}
		} else {
			tetrisBoard.setNextBlock(randomBlockType());
		}
	}
	
	void operator()(BoardEvent gameEvent, int value) {
		switch (gameEvent) {
			case tetris::BoardEvent::BlockLocked:
				switch (value) {
					case 1:
						++clearedOneRows;
						break;
					case 2:
						++clearedTwoRows;
						break;
					case 3:
						++clearedThreeRows;
						break;
					case 4:
						++clearedFourRows;
						break;
				}
				break;
			case tetris::BoardEvent::CurrentBlockUpdated:
				++turns;
				updateNextBlock();
				break;
			case tetris::BoardEvent::PlayerMovedBlock:
				break;
			case tetris::BoardEvent::PlayerRotatedBlock:
				break;
			case tetris::BoardEvent::PlayerSoftDroppedBlock:
				break;
			case tetris::BoardEvent::PlayerHardDroppedBlock:
				break;
			case tetris::BoardEvent::GravityMovedBlock:
				break;
			case tetris::BoardEvent::RowToBeRemoved:
				break;
			case tetris::BoardEvent::GameOver:
				break;
			default:
				break;
		}
	}

	TetrisBoard& tetrisBoard;
	Flags flags;
	std::ifstream& infile;
	int turns{};
	int clearedOneRows{};
	int clearedTwoRows{};
	int clearedThreeRows{};
	int clearedFourRows{};

	int getClearedRows() const {
		return clearedOneRows + clearedTwoRows * 2 + clearedThreeRows * 3 + clearedFourRows * 4;
	}
};

void printBoard(const TetrisBoard& board) {
	const std::vector<BlockType>& squares = board.getBoardVector();
	int rows = board.getRows();
	int columns = board.getColumns();
	Block block = board.getBlock();
	fmt::print("\n|");
	for (int row = rows - 3; row > -1; --row) {
		for (int column = 0; column < columns; ++column) {
			if (column == 0 && row < rows - 3) {
				// Add new row.
				fmt::print("  {}\n|", row + 2);
			}

			bool newSquare = false;
			for (const auto& sq : block) {
				if (sq.column == column && sq.row == row) {
					fmt::print("X|");
					newSquare = true;
					break;
				}
			}
			if (newSquare) {
				continue;
			}

			if (BlockType::Empty == squares[row * columns + column]) {
				fmt::print(" |");
			} else {
				fmt::print("X|");
			}
		}
	}

	fmt::println("  1");
	for (int i = 0; i < columns; ++i) {
		fmt::print("--");
	}
	fmt::println("-\n");
}

void printAiWeights(const AiWeights& weights) {
	fmt::println(
		"AI weights: landingHeight={} erodedPieces={} rowTransitions={} columnTransitions={} "
		"holes={} cumulativeWells={} holeDepth={} fourLineClear={} nonTetrisClear={} "
		"tetrisWellDepth={} tetrisReadyCells={} wellObstructions={} topOutRisk={}",
		weights.landingHeight, weights.erodedPieces, weights.rowTransitions, weights.columnTransitions,
		weights.holes, weights.cumulativeWells, weights.holeDepth, weights.fourLineClear,
		weights.nonTetrisClear, weights.tetrisWellDepth, weights.tetrisReadyCells,
		weights.wellObstructions, weights.topOutRisk);
}

void printGameResult(const Tetris& tetris, const Flags& flags, const std::chrono::duration<double>& gameTime) {
	std::queue<std::string> outputOrder = flags.outputOrder_;
	
	if (flags.play_) {
		printBoard(tetris.tetrisBoard);
		printAiWeights(flags.ai_.getWeights());
		fmt::println("Turns: {}", tetris.turns);
		fmt::println("Time in seconds: {:.{}f}", gameTime.count(), 2);
	}

	while (!outputOrder.empty()) {
		const auto& flag = outputOrder.front();
		if (flag == "time") {
			if (flags.verbose_) {
				fmt::print("time = ");
			}
			fmt::print("{:.{}f}", gameTime.count(), 2);
			if (flags.verbose_) {
				fmt::print("s");
			}
			fmt::print("\t");
		} else if (flag == "turns") {
			if (flags.verbose_) {
				fmt::print("turns = ");
			}
			fmt::print("{}\t", tetris.turns);
		} else if (flag == "cleared-rows") {
			if (flags.verbose_) {
				fmt::print("cleared-rows = ");
			}
			fmt::print("{}\t", tetris.getClearedRows());
		} else if (flag == "cleared-rows-1") {
			if (flags.verbose_) {
				fmt::print("cleared-rows-1 = ");
			}
			fmt::print("{}\t", tetris.clearedOneRows);
		} else if (flag == "cleared-rows-2") {
			if (flags.verbose_) {
				fmt::print("cleared-rows-2 = ");
			}
			fmt::print("{}\t", tetris.clearedTwoRows);
		} else if (flag == "cleared-rows-3") {
			if (flags.verbose_) {
				fmt::print("cleared-rows-3 = ");
			}
			fmt::print("{}\t", tetris.clearedThreeRows);
		} else if (flag == "cleared-rows-4") {
			if (flags.verbose_) {
				fmt::print("cleared-rows-4 = ");
			}
			fmt::print("{}\t", tetris.clearedFourRows);
		}
		outputOrder.pop();
	}

	fmt::println("");
}

void runGame(Tetris& tetris) {
	auto time = std::chrono::high_resolution_clock::now();

	auto& flags = tetris.flags;
	auto& tetrisBoard = tetris.tetrisBoard;

	Ai ai = flags.ai_;
	TetrisBoard playBoard{tetrisBoard};
	while (!tetrisBoard.isGameOver()
		&& tetris.turns < flags.maxNbrBlocks_
		&& tetris.getClearedRows() < flags.maxClearedRows_) {
		auto state = ai.calculateBestState(tetrisBoard, flags.depth_);

		if (flags.play_) {
			printAiWeights(ai.getWeights());
			fmt::println("Turns: {}", tetris.turns);
			playBoard = tetrisBoard;
		}

		auto tmp = tetrisBoard;
		auto value = ai.moveBlockToGroundCalculateValue(state, tmp);
		moveBlockToBeforeImpact(state, tetrisBoard);

		if (flags.play_) {
			fmt::println("Value: {}", value);
			printBoard(playBoard);
		}
		
		tetrisBoard.update(Move::DownGravity, tetris);
		if (flags.delay_ > 1ms) {
			std::this_thread::sleep_for(flags.delay_);
		}
	}

	printGameResult(tetris, flags, std::chrono::high_resolution_clock::now() - time);
}

int main(const int argc, const char* const argv[]) {
	Flags flags;
	try {
		flags = Flags{argc, argv};
	} catch (const std::exception& e) {
		fmt::println(stderr, "{}", e.what());
		return 1;
	}

	auto start = randomBlockType();
	auto next = randomBlockType();

	std::ifstream infile;
	infile.exceptions(std::ifstream::badbit| std::ifstream::failbit);

	if (flags.useRandomFile_) {
		try {
			infile.open(flags.randomFilePath_);
		} catch (const std::ifstream::failure& e) {
			fmt::println(stderr, "Failed to open file: {}", flags.randomFilePath_);
			if (flags.verbose_) {
				fmt::println(stderr, "{}", e.what());
			}
			std::exit(1);
		}
		start = readBlockType(infile);
		next = readBlockType(infile);
	}

	TetrisBoard tetrisBoard{flags.width_, flags.height_, start, next};

	Tetris tetris{tetrisBoard, flags, infile};

	runGame(tetris);
	
	return 0;
}
