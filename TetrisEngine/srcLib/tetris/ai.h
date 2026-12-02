#ifndef TETRIS_AI_H
#define TETRIS_AI_H

#include "tetrisboard.h"

#include <limits>

namespace tetris {

	struct RowRoughness {
		int holes;
		int rowSum;
	};

	struct ColumnRoughness {
		int holes;
		int bumpiness;
	};

	struct TetrisWellFeatures {
		int depth;
		int readyCells;
		int obstructions;

		bool operator==(const TetrisWellFeatures&) const = default;
	};

	RowRoughness calculateRowRoughness(const TetrisBoard& board, int highestUsedRow);
	ColumnRoughness calculateColumnHoles(const TetrisBoard& board, int highestUsedRow);
	int calculateHighestUsedRow(const TetrisBoard& board);
	float calculateBlockMeanHeight(const Block& block);
	int calculateBlockEdges(const TetrisBoard& board, const Block& block);

	int calculateErodedPieces(const TetrisBoard& board);
	int calculateRowTransitions(const TetrisBoard& board);
	int calculateColumnTransitions(const TetrisBoard& board);
	int calculateNumberOfHoles(const TetrisBoard& board);
	int calculateCumulativeWells(const TetrisBoard& board);
	int calculateHoleDepth(const TetrisBoard& board);
	int calculateRowHoles(const TetrisBoard& board);
	int calculateCompletedRows(const TetrisBoard& board);
	TetrisWellFeatures calculateTetrisWellFeatures(const TetrisBoard& board, int wellColumn);
	int calculateTopOutRisk(const TetrisBoard& board);

	struct AiWeights {
		float landingHeight;
		float erodedPieces;
		float rowTransitions;
		float columnTransitions;
		float holes;
		float cumulativeWells;
		float holeDepth;
		float fourLineClear;
		float nonTetrisClear;
		float tetrisWellDepth;
		float tetrisReadyCells;
		float wellObstructions;
		float topOutRisk;

		bool operator==(const AiWeights&) const = default;
	};

	class Ai {
	public:
		Ai() = default;
		
		explicit Ai(AiWeights weights)
			: weights_{weights} {
		}

		const AiWeights& getWeights() const {
			return weights_;
		}

		struct State {
			int left = 0;
			int rotationLeft = 0;
			float value = std::numeric_limits<float>::lowest();
		};

		State calculateBestState(const TetrisBoard& board, int depth);
		float moveBlockToGroundCalculateValue(const State& state, TetrisBoard& board);

	private:
		State calculateBestStateRecursive(const TetrisBoard& board, int depth);
		
		AiWeights weights_{};
	};

	template <typename Board>
	void moveBlockToBeforeImpact(const Ai::State& state, Board& board) {
		for (int i = 0; i < state.rotationLeft; ++i) {
			board.update(Move::RotateLeft);
		}
		for (int i = 0; i < state.left; ++i) {
			board.update(Move::Left);
		}
		for (int i = 0; i < -1 * state.left; ++i) {
			board.update(Move::Right);
		}
		board.update(Move::DownGround);
	}

}

#endif
