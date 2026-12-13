#ifndef APP_GRAPHIC_BOARDEFFECTS_H
#define APP_GRAPHIC_BOARDEFFECTS_H

#include <glm/vec2.hpp>
#include <imgui.h>
#include <tetris/block.h>

#include <optional>
#include <random>
#include <vector>

namespace app::game {
	class Player;
}

namespace app::graphic {

	class BoardEffects {
	public:
		void reset();
		void beginDrop(const tetris::Block& block);
		void finishDrop(const tetris::Block& block);
		void clearRow(const game::Player& player, int row);
		void finishLock();
		void draw(glm::vec2 origin, glm::vec2 size, float squareSize, float deltaTime);

	private:
		// Positions are in cells relative to the bottom left, independent of UI scale.
		struct RowFlash {
			float row;
			float remaining;
		};

		struct Particle {
			glm::vec2 position;
			glm::vec2 velocity;
			ImU32 color;
			float remaining;
		};

		struct Trail {
			tetris::Block block;
			int distance;
			float remaining;
		};

		int dropStartRow_ = 0;
		int clearedRows_ = 0;
		std::optional<Trail> trail_;
		std::vector<RowFlash> flashes_;
		std::vector<Particle> particles_;
		std::minstd_rand random_;
	};

}

#endif
