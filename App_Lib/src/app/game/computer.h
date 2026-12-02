#ifndef APP_GAME_COMPUTER_H
#define APP_GAME_COMPUTER_H

#include "input.h"
#include "aimovementstyle.h"

#include <tetris/ai.h>
#include <tetris/block.h>
#include <tetris/random.h>
#include <tetris/tetrisboard.h>

#include <memory>
#include <vector>

namespace app::game {

	class Computer;
	using ComputerPtr = std::shared_ptr<Computer>;

	class Computer {
	public:
		Computer(const tetris::Ai& ai, AiMovementStyle movementStyle, int depth);

		Input update(const tetris::TetrisBoard& board, double deltaTime);
		std::vector<InputAction> takeBlitzActions();
		void reset();

		void onGameboardEvent(const tetris::TetrisBoard& board, tetris::BoardEvent, int value);

	private:
		void startMove(const tetris::TetrisBoard& board);
		Input updateHumanInput(const tetris::TetrisBoard& board, double deltaTime);
		void startHumanMove(const tetris::TetrisBoard& board);
		void prepareBlitzMove();

		tetris::Ai::State state_{};
		tetris::Ai ai_;
		AiMovementStyle movementStyle_;
		int depth_;
		tetris::Random random_;
		std::vector<InputAction> blitzActions_;
		bool moveInitialized_ = false;
		double actionDelay_ = 0.0;
		bool hasTarget_ = false;
		bool releaseInput_ = false;
		int targetColumn_ = 0;
		int targetRotation_ = 0;
		enum class DropMode {
			Hard,
			SoftThenHard,
			Soft
		};
		DropMode dropMode_ = DropMode::Hard;
		int softDropMovesRemaining_ = 0;
	};

}

#endif
