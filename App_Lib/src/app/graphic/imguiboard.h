#ifndef APP_GRAPHIC_IMGUIBOARD_H
#define APP_GRAPHIC_IMGUIBOARD_H

#include "boardeffects.h"
#include "game/classicscorecomparison.h"
#include "game/player.h"

#include <glm/glm.hpp>
#include <sdl/color.h>
#include <tetris/tetrisboard.h>

#include "textureview.h"

#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace app::game {
	struct GamePause;
}

namespace app::graphic {

	enum class ScoreGapDisplay {
		Points,
		Tetrises
	};

	class ImGuiBoard {
	public:
		using SidebarRenderer = std::function<void(const game::PlayerPtr&, float)>;

		explicit ImGuiBoard(game::PlayerPtr player, int playerNumber, SidebarRenderer sidebarRenderer = {});

		void draw(float width, float height, double deltaTime, const game::GamePause& pause,
			const std::optional<game::ClassicScoreComparison>& comparison, ScoreGapDisplay scoreGapDisplay);

		const game::Player& getPlayer() const;

		ImGuiBoard(const ImGuiBoard& imGuiBoard);
		ImGuiBoard& operator=(const ImGuiBoard& imGuiBoard);

	private:
		void handlePlayerBoardEvent(const game::PlayerBoardEvent& playerBoardEvent);

		void handleGameBoardEvent(tetris::BoardEvent gameEvent, int nbr);

		void drawBoard(double deltaTime);
		void drawBorder(float width, float height, sdl::Color color);

		void drawBlock(const tetris::Block& block, glm::vec2 pos = {}, bool center = false, sdl::Color color = sdl::color::White);
		void drawBoardSquares(double deltaTime);
		void drawGrid(int columns, int rows);
		void drawPreviewBlock(tetris::BlockType type, float width);
		void drawStatusOverlay(std::string_view text, sdl::Color textColor) const;
		void drawPauseOverlay(const game::GamePause& pause) const;

		app::TextureView getSprite(tetris::BlockType blockType) const;

		float squareSize_ = 0.f;
		float borderSize_ = 2.f;
		SidebarRenderer sidebarRenderer_;
		int playerNumber_ = 0;

		game::PlayerPtr player_;

		struct Row {
			float y;
			float time;
		};
		
		std::vector<Row> rows_;
		BoardEffects effects_;
		float height_ = 0.f;
		glm::vec2 boardCenter_{};
		glm::vec2 boardSize_{};
		app::TextureView spriteI_, spriteJ_, spriteL_, spriteO_, spriteS_, spriteT_, spriteZ_;
		mw::signals::ScopedConnections connections_;
	};

}

#endif
