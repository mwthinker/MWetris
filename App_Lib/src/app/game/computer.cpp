#include "computer.h"

#include <tetris/tetrisboard.h>

namespace app::game {

	Computer::Computer(const tetris::Ai& ai, AiMovementStyle movementStyle, int depth)
		: ai_{ai}
		, movementStyle_{movementStyle}
		, depth_{depth} {
	}

	Input Computer::update(const tetris::TetrisBoard& board, double deltaTime) {
		if (!moveInitialized_) {
			startMove(board);
		}
		if (movementStyle_ == AiMovementStyle::Human) {
			return updateHumanInput(board, deltaTime);
		}
		return {};
	}

	std::vector<InputAction> Computer::takeBlitzActions() {
		std::vector<InputAction> actions;
		actions.swap(blitzActions_);
		return actions;
	}

	void Computer::reset() {
		blitzActions_.clear();
		moveInitialized_ = false;
		hasTarget_ = false;
		releaseInput_ = false;
	}

	void Computer::onGameboardEvent(const tetris::TetrisBoard& board, tetris::BoardEvent event, int value) {
		if (event == tetris::BoardEvent::CurrentBlockUpdated) {
			startMove(board);
		}
	}

	void Computer::startMove(const tetris::TetrisBoard& board) {
		state_ = ai_.calculateBestState(board, depth_);
		moveInitialized_ = true;
		if (movementStyle_ == AiMovementStyle::Human) {
			startHumanMove(board);
		} else {
			prepareBlitzMove();
		}
	}

	void Computer::prepareBlitzMove() {
		blitzActions_.clear();
		for (int rotation = 0; rotation < state_.rotationLeft; ++rotation) {
			blitzActions_.push_back(InputAction::Rotate);
		}
		for (int step = 0; step < state_.left; ++step) {
			blitzActions_.push_back(InputAction::Left);
		}
		for (int step = 0; step < -state_.left; ++step) {
			blitzActions_.push_back(InputAction::Right);
		}
		blitzActions_.push_back(InputAction::HardDrop);
	}

	Input Computer::updateHumanInput(const tetris::TetrisBoard& board, double deltaTime) {
		if (!hasTarget_) {
			return {};
		}
		if (releaseInput_) {
			releaseInput_ = false;
			return {};
		}

		actionDelay_ -= deltaTime;
		if (actionDelay_ > 0.0) {
			return {};
		}

		const auto& block = board.getBlock();
		const bool rotationDone = block.getCurrentRotation() == targetRotation_;
		const int currentColumn = block.getRotationSquare().column;
		const bool horizontalDone = currentColumn == targetColumn_;
		Input next{};

		if (!rotationDone || !horizontalDone) {
			bool rotate = !rotationDone;
			if (!rotationDone && !horizontalDone) {
				rotate = random_.generateBool();
				if (!rotate) {
					auto candidate = block;
					if (currentColumn > targetColumn_) {
						candidate.moveLeft();
					} else {
						candidate.moveRight();
					}
					bool rotationPathIsClear = !board.collision(candidate);
					for (int rotation = 0; rotationPathIsClear && candidate.getCurrentRotation() != targetRotation_ && rotation <= candidate.getNumberOfRotations(); ++rotation) {
						candidate.rotateLeft();
						rotationPathIsClear = !board.collision(candidate);
					}
					rotate = !rotationPathIsClear || candidate.getCurrentRotation() != targetRotation_;
				}
			}
			if (rotate) {
				next.rotate = true;
			} else if (currentColumn > targetColumn_) {
				next.left = true;
			} else {
				next.right = true;
			}
		} else if (dropMode_ == DropMode::Hard || (dropMode_ == DropMode::SoftThenHard && softDropMovesRemaining_ <= 0)) {
			next.downGround = true;
			hasTarget_ = false;
		} else {
			next.down = true;
			if (dropMode_ == DropMode::SoftThenHard) {
				--softDropMovesRemaining_;
			}
		}

		releaseInput_ = true;
		actionDelay_ = random_.generateDouble(0.03, 0.10);
		return next;
	}

	void Computer::startHumanMove(const tetris::TetrisBoard& board) {
		const auto& current = board.getBlock();
		auto target = current;
		for (int rotation = 0; rotation < state_.rotationLeft; ++rotation) {
			target.rotateLeft();
		}
		targetColumn_ = target.getRotationSquare().column - state_.left;
		targetRotation_ = target.getCurrentRotation();

		const int dropChoice = random_.generateInt(0, 99);
		if (dropChoice < 70) {
			dropMode_ = DropMode::Hard;
		} else if (dropChoice < 90) {
			dropMode_ = DropMode::SoftThenHard;
			softDropMovesRemaining_ = random_.generateInt(2, 6);
		} else {
			dropMode_ = DropMode::Soft;
		}
		actionDelay_ = random_.generateDouble(0.06, 0.18);
		hasTarget_ = true;
		releaseInput_ = false;
	}

}
