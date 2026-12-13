#include "imguiboard.h"
#include "configuration.h"

#include "game/player.h"
#include "game/tetrisgameevent.h"
#include "ui/theme.h"
#include "util/auxiliary.h"

#include <tetris/tetrisboard.h>

#include <variant>
#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace app::graphic {

	namespace {

		void addImageQuad(const app::TextureView& texture,
			const glm::vec2& pos, const glm::vec2& size, sdl::Color color = sdl::color::White) {

			ImVec2 a = pos;
			ImVec2 b = pos + glm::vec2{size.x, 0.f};
			ImVec2 c = pos + glm::vec2{size.x, size.y};
			ImVec2 d = pos + glm::vec2{0.f, size.y};

			ImVec2 uv_c{texture.pos.x + texture.size.x, texture.pos.y + texture.size.y};
			ImVec2 uv_d{texture.pos.x, texture.pos.y + texture.size.y};
			ImVec2 uv_a{texture.pos.x, texture.pos.y};
			ImVec2 uv_b{texture.pos.x + texture.size.x, texture.pos.y};

			ImGui::GetWindowDrawList()->PrimQuadUV(a, b, c, d, uv_a, uv_b, uv_c, uv_d, color.toImU32());
		}

		glm::vec2 calculateCenterOfMass(const tetris::Block& block) {
			glm::vec2 pos{};
			for (const auto& sq : block) {
				pos += glm::vec2{sq.column, sq.row};
			}
			return 1.f / block.getSize() * pos;
		}

		constexpr float middleDistance = 5.f;
		constexpr float rightDistance = 5.f;

		constexpr float NormalizedPreviewSize = 5.f;
		constexpr float SidebarGap = 4.f;
		constexpr float SidebarPadding = 10.f;
		constexpr float SidebarRounding = 6.f;
		constexpr float PreviewRounding = 4.f;
		constexpr float ValueIndent = 10.f;
		constexpr float SidebarSectionSpacing = 8.f;
		constexpr float PlayerCardPadding = 10.f;
		constexpr float PlayerCardRounding = 8.f;
		constexpr float StatusOverlayMinFontSize = 36.f;
		constexpr float StatusOverlayMaxFontSize = 64.f;

		const char* gamePosition(int position) {
			switch (position) {
				case 1:
					return "1ST PLACE!";
				case 2:
					return "2ND PLACE!";
				case 3:
					return "3RD PLACE!";
				case 4:
					return "4TH PLACE!";
				default:
					return "GAME OVER!";
			}
		}

		void drawScoreComparison(const game::ClassicScoreComparison& comparison, ScoreGapDisplay display) {
			const double displayedValue = display == ScoreGapDisplay::Points
				? static_cast<double>(comparison.pointDifference)
				: comparison.tetrisDifference;

			if (displayedValue > 0.0) {
				ImGui::PushStyleColor(ImGuiCol_Text, ui::theme::SuccessText.toImU32());
			} else if (displayedValue < 0.0) {
				ImGui::PushStyleColor(ImGuiCol_Text, ui::theme::DangerText.toImU32());
			}

			if (display == ScoreGapDisplay::Points) {
				ImGui::Text("%+d", comparison.pointDifference);
			} else {
				ImGui::Text("%+.2f TETRIS", comparison.tetrisDifference);
			}

			if (displayedValue != 0.0) {
				ImGui::PopStyleColor();
			}
		}

	}

	ImGuiBoard::ImGuiBoard(game::PlayerPtr player, int playerNumber, SidebarRenderer sidebarRenderer)
		: sidebarRenderer_{std::move(sidebarRenderer)}
		, playerNumber_{playerNumber}
		, player_{player} {

		spriteZ_ = Configuration::getInstance().getSprite(tetris::BlockType::Z);
		spriteS_ = Configuration::getInstance().getSprite(tetris::BlockType::S);
		spriteJ_ = Configuration::getInstance().getSprite(tetris::BlockType::J);
		spriteI_ = Configuration::getInstance().getSprite(tetris::BlockType::I);
		spriteL_ = Configuration::getInstance().getSprite(tetris::BlockType::L);
		spriteT_ = Configuration::getInstance().getSprite(tetris::BlockType::T);
		spriteO_ = Configuration::getInstance().getSprite(tetris::BlockType::O);

		squareSize_ = Configuration::getInstance().getTetrisSquareSize();
		borderSize_ = Configuration::getInstance().getTetrisBorderSize();

		connections_ += player_->playerBoardUpdate.connect(this, &ImGuiBoard::handlePlayerBoardEvent);
	}

	ImGuiBoard::ImGuiBoard(const ImGuiBoard& imGuiBoard)
		: squareSize_{imGuiBoard.squareSize_}
		, borderSize_{imGuiBoard.borderSize_}
		, sidebarRenderer_{imGuiBoard.sidebarRenderer_}
		, playerNumber_{imGuiBoard.playerNumber_}
		, player_{imGuiBoard.player_}
		, rows_{imGuiBoard.rows_}
		, effects_{imGuiBoard.effects_}
		, height_{imGuiBoard.height_}
		, boardCenter_{imGuiBoard.boardCenter_}
		, boardSize_{imGuiBoard.boardSize_}
		, spriteI_{imGuiBoard.spriteI_}
		, spriteJ_{imGuiBoard.spriteJ_}
		, spriteL_{imGuiBoard.spriteL_}
		, spriteO_{imGuiBoard.spriteO_}
		, spriteS_{imGuiBoard.spriteS_}
		, spriteT_{imGuiBoard.spriteT_}
		, spriteZ_{imGuiBoard.spriteZ_} {

		connections_.clear();
		connections_ += player_->playerBoardUpdate.connect(this, &ImGuiBoard::handlePlayerBoardEvent);
	}

	ImGuiBoard& ImGuiBoard::operator=(const ImGuiBoard& imGuiBoard) {
		squareSize_ = imGuiBoard.squareSize_;
		borderSize_ = imGuiBoard.borderSize_;
		sidebarRenderer_ = imGuiBoard.sidebarRenderer_;
		playerNumber_ = imGuiBoard.playerNumber_;
		player_ = imGuiBoard.player_;
		rows_ = imGuiBoard.rows_;
		effects_ = imGuiBoard.effects_;
		height_ = imGuiBoard.height_;
		boardCenter_ = imGuiBoard.boardCenter_;
		boardSize_ = imGuiBoard.boardSize_;
		spriteI_ = imGuiBoard.spriteI_;
		spriteJ_ = imGuiBoard.spriteJ_;
		spriteL_ = imGuiBoard.spriteL_;
		spriteO_ = imGuiBoard.spriteO_;
		spriteS_ = imGuiBoard.spriteS_;
		spriteT_ = imGuiBoard.spriteT_;
		spriteZ_ = imGuiBoard.spriteZ_;

		connections_.clear();
		connections_ += player_->playerBoardUpdate.connect(this, &ImGuiBoard::handlePlayerBoardEvent);
		return *this;
	}

	void ImGuiBoard::handlePlayerBoardEvent(const game::PlayerBoardEvent& playerBoardEvent) {
		if (auto tetrisBoardEvent = std::get_if<game::TetrisBoardEvent>(&playerBoardEvent)) {
			handleGameBoardEvent(tetrisBoardEvent->event, tetrisBoardEvent->value);
		} else if (const auto* move = std::get_if<game::UpdateMove>(&playerBoardEvent)) {
			if (move->move == tetris::Move::DownGround) {
				effects_.beginDrop(player_->getBlock());
			}
		} else if (std::holds_alternative<game::UpdateRestart>(playerBoardEvent)) {
			effects_.reset();
			rows_.clear();
		}
	}

	void ImGuiBoard::handleGameBoardEvent(tetris::BoardEvent boardEvent, int nbr) {
		switch (boardEvent) {
			case tetris::BoardEvent::PlayerHardDroppedBlock:
				effects_.finishDrop(player_->getBlock());
				break;
			case tetris::BoardEvent::BlockLocked:
				effects_.finishLock();
				break;
			case tetris::BoardEvent::RowToBeRemoved:
				effects_.clearRow(*player_, nbr);
				for (int y = nbr; y < rows_.size(); ++y) {
					rows_[y].y += 1;
				}
				break;
		}
	}

	void ImGuiBoard::drawBlock(const tetris::Block& block, glm::vec2 pos, bool center, sdl::Color color) {
		glm::vec2 delta{};
		if (center) {
			delta = (glm::vec2{1.f, 3.f} - calculateCenterOfMass(block)) * squareSize_;
			delta.y = NormalizedPreviewSize * squareSize_ - delta.y;
		} else {
			delta = glm::vec2{0.f, (player_->getRows() - 2) * squareSize_};
		}
		
		auto drawList = ImGui::GetWindowDrawList();

		auto texture = getSprite(block.getBlockType());
		drawList->PushTexture(Configuration::getInstance().getTextureAtlasBinding());
		int unusedQuads = block.getSize();
		drawList->PrimReserve(6 * unusedQuads, 4 * unusedQuads);
		for (const auto& sq : block) {
			auto x = pos.x + sq.column * squareSize_ + delta.x;
			auto y = pos.y - (sq.row + 1) * squareSize_ + delta.y;
			
			if (sq.row < player_->getRows() - 2) {
				addImageQuad(texture, {x, y}, glm::vec2{squareSize_, squareSize_}, color);
				--unusedQuads;
			}
		}
		drawList->PrimUnreserve(6 * unusedQuads, 4 * unusedQuads);
		drawList->PopTexture();
	}

	void ImGuiBoard::drawGrid(int columns, int rows) {
		auto drawList = ImGui::GetWindowDrawList();
		glm::vec2 cursorPos = ImGui::GetCursorScreenPos();
		glm::vec2 sqSize{squareSize_ , squareSize_};

		auto startAreaColor = Configuration::getInstance().getStartAreaColor().toImU32();
		drawList->AddRectFilled(cursorPos, cursorPos + sqSize * glm::vec2{columns, 2}, startAreaColor);

		auto outerColor = Configuration::getInstance().getOuterSquareColor().toImU32();
		drawList->AddRectFilled(cursorPos, cursorPos + sqSize * glm::vec2{columns, rows}, outerColor);
		
		auto innerColor = Configuration::getInstance().getInnerSquareColor().toImU32();
		for (int i = 0; i < rows; ++i) {
			for (int j = 0; j < columns; ++j) {
				glm::vec2 pos = cursorPos + glm::vec2{j + 0.1f, i + 0.1f} * sqSize;
				drawList->AddRectFilled(pos, pos + sqSize * 0.8f, innerColor);
			}
		}
	}

	void ImGuiBoard::drawPreviewBlock(tetris::BlockType type, float width) {
		auto drawList = ImGui::GetWindowDrawList();
		glm::vec2 pos = ImGui::GetCursorScreenPos();

		glm::vec2 previewSize{width, width};
		drawList->AddRectFilled(pos, pos + previewSize,
			Configuration::getInstance().getPreviewBackgroundColor().toImU32(), PreviewRounding);
		drawList->AddRect(pos, pos + previewSize,
			Configuration::getInstance().getPreviewBorderColor().toImU32(), PreviewRounding);

		const glm::vec2 blockOffset = previewSize * 0.5f - glm::vec2{1.5f * squareSize_};
		drawBlock(tetris::Block{type, 0, 0}, pos + blockOffset, true);

		ImGui::Dummy(previewSize);
	}

	void ImGuiBoard::drawBoard(double deltaTime) {
		const int columns = player_->getColumns();
		const int rows = player_->getRows();
		
		drawGrid(columns, rows - 2);
		drawBoardSquares(deltaTime);
		
		glm::vec2 cursorPos = ImGui::GetCursorScreenPos();
		if (Configuration::getInstance().isShowDownBlock()) {
			drawBlock(player_->getBlockDown(), cursorPos, false, Configuration::getInstance().getDownBlockColor());
		}
		drawBlock(player_->getBlock(), cursorPos);
		effects_.draw(cursorPos, boardSize_, squareSize_, static_cast<float>(deltaTime));
		
		ImGui::Dummy({squareSize_ * columns, squareSize_ * (rows - 2)});
	}

	void ImGuiBoard::drawBorder(float width, float height, sdl::Color color) {
		borderSize_ = Configuration::getInstance().getTetrisBorderSize();
		auto drawList = ImGui::GetWindowDrawList();
		glm::vec2 pos = ImGui::GetCursorScreenPos();
		
		// Left side.
		drawList->AddRectFilled(pos, pos + glm::vec2{borderSize_, height}, color.toImU32());

		// Right side.
		drawList->AddRectFilled(pos + glm::vec2{width - borderSize_, 0.f}, pos + glm::vec2{width, height}, color.toImU32());

		// Up side.
		drawList->AddRectFilled(pos, pos + glm::vec2{width, borderSize_}, color.toImU32());

		// Down side.
		drawList->AddRectFilled(pos + glm::vec2{0.f, height - borderSize_}, pos + glm::vec2{width, height}, color.toImU32());
	}

	void ImGuiBoard::drawBoardSquares(double deltaTime) {
		glm::vec2 cursorPos = ImGui::GetCursorScreenPos();

		auto drawList = ImGui::GetWindowDrawList();

		const int visibleRows = player_->getRows() - 2;
		const int columns = player_->getColumns();
		rows_.resize(visibleRows);

		drawList->PushTexture(Configuration::getInstance().getTextureAtlasBinding());
		int unusedQuads = visibleRows * columns;
		drawList->PrimReserve(6 * unusedQuads, 4 * unusedQuads);
		for (int i = 0; i < visibleRows; ++i) {
			rows_[i].time += deltaTime;
			float time = 2.f + rows_[i].time;
			rows_[i].y -= deltaTime * (time * time + time + 2.f);
			if (rows_[i].y < 0) {
				rows_[i].y = 0.f;
				rows_[i].time = 0.f;
			}
			for (int j = 0; j < columns; ++j) {
				float x = squareSize_ * j + cursorPos.x;
				float y = height_ - squareSize_ * (i + 1) + cursorPos.y - rows_[i].y * squareSize_;

				auto blockType = player_->getBlockType(j, i);
				if (blockType != tetris::BlockType::Empty
					&& blockType != tetris::BlockType::Wall) {

					auto texture = getSprite(blockType);
					addImageQuad(texture, {x, y}, glm::vec2{squareSize_, squareSize_});
					--unusedQuads;
				}
			}
		}
		drawList->PrimUnreserve(6 * unusedQuads, 4 * unusedQuads);
		drawList->PopTexture();
	}

	void ImGuiBoard::draw(float width, float height, double deltaTime, const game::GamePause& pause,
		const std::optional<game::ClassicScoreComparison>& comparison, ScoreGapDisplay scoreGapDisplay) {
		ImGui::PushID(this);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, PlayerCardRounding);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 2.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, glm::vec2{PlayerCardPadding, PlayerCardPadding});
		ImGui::PushStyleColor(ImGuiCol_ChildBg,
			Configuration::getInstance().getPlayerCardBackgroundColor().toImU32());
		ImGui::PushStyleColor(ImGuiCol_Border,
			Configuration::getInstance().getPlayerCardBorderColor().toImU32());
		ImGui::PushStyleColor(ImGuiCol_Text,
			Configuration::getInstance().getPlayerCardTextColor().toImU32());
		if (ImGui::BeginChild("PlayerCard", {width, height}, true,
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
			width = ImGui::GetContentRegionAvail().x;
			height = ImGui::GetContentRegionAvail().y;
			const int columns = player_->getColumns();
			const int rows = player_->getRows() - 2;

			float normalizedWidth = columns + NormalizedPreviewSize;
			float normalizedHeight = rows;

			bool blankSideUpAndDown = (width / normalizedWidth) < (height / normalizedHeight);

			if (blankSideUpAndDown) {
				squareSize_ = width / normalizedWidth;
				height_ = rows * squareSize_;

				ImGui::Dummy({width, (height - height_) * 0.5f});
			} else {
				height_ = height;
				squareSize_ = height_ / normalizedHeight;

				ImGui::Dummy({(width - normalizedWidth * squareSize_) * 0.5f, height});
				ImGui::SameLine();
			}

			boardSize_ = glm::vec2{columns * squareSize_, normalizedHeight * squareSize_};
			boardCenter_ = glm::vec2{ImGui::GetCursorScreenPos()} + boardSize_ * 0.5f;
			drawBorder(boardSize_.x, boardSize_.y, Configuration::getInstance().getBorderColor());
			drawBoard(pause.pause ? 0.0 : deltaTime);

			const float sidebarWidth = NormalizedPreviewSize * squareSize_ - SidebarGap;
			ImGui::SameLine(0.f, SidebarGap);
			ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, SidebarRounding);
			ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, glm::vec2{SidebarPadding, SidebarPadding});
			ImGui::PushStyleColor(ImGuiCol_ChildBg, Configuration::getInstance().getSidebarBackgroundColor().toImU32());
			ImGui::PushStyleColor(ImGuiCol_Border, Configuration::getInstance().getSidebarBorderColor().toImU32());
			if (ImGui::BeginChild("Sidebar", {sidebarWidth, height_}, true,
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
				ImGui::PushFont(Configuration::getInstance().getImGuiSemiBoldFont(), 0.f);
				if (player_->getName().empty()) {
					ImGui::Text("Player %d", playerNumber_);
				} else {
					ImGui::TextUnformatted(player_->getName().c_str());
				}
				ImGui::PopFont();
				ImGui::Dummy({0.f, SidebarSectionSpacing});
				ImGui::PushFont(Configuration::getInstance().getImGuiBoardRegularFont(), 0.f);
				ImGui::TextUnformatted("Next");
				ImGui::PopFont();
				drawPreviewBlock(player_->getNextBlockType(), ImGui::GetContentRegionAvail().x);
				ImGui::Dummy({0.f, SidebarSectionSpacing});

				std::visit([&](auto&& playerData) mutable {
					using T = std::decay_t<decltype(playerData)>;
					if constexpr (std::is_same_v<T, game::DefaultPlayerData>) {
						ImGui::PushFont(Configuration::getInstance().getImGuiBoardRegularFont(), 0.f);
						ImGui::TextUnformatted("Score");
						ImGui::PopFont();
						ImGui::Indent(ValueIndent);
						ImGui::PushFont(Configuration::getInstance().getImGuiScoreFont(), 0.f);
						ImGui::Text("%d", playerData.points);
						ImGui::PopFont();
						ImGui::Unindent(ValueIndent);
						ImGui::PushFont(Configuration::getInstance().getImGuiBoardRegularFont(), 0.f);
						ImGui::TextUnformatted("Level");
						ImGui::PopFont();
						ImGui::Indent(ValueIndent);
						ImGui::PushFont(Configuration::getInstance().getImGuiMediumValueFont(), 0.f);
						ImGui::Text("%d", playerData.level);
						ImGui::PopFont();
						ImGui::Unindent(ValueIndent);
					} else if constexpr (std::is_same_v<T, game::SurvivalPlayerData>) {
						ImGui::PushFont(Configuration::getInstance().getImGuiBoardRegularFont(), 0.f);
						ImGui::TextUnformatted("Opponent rows");
						ImGui::PopFont();
						ImGui::Indent(ValueIndent);
						ImGui::PushFont(Configuration::getInstance().getImGuiMediumValueFont(), 0.f);
						ImGui::Text("%d", playerData.opponentRows);
						ImGui::PopFont();
						ImGui::Unindent(ValueIndent);
					} else {
						static_assert(util::always_false_v<T>, "non-exhaustive visitor!");
					}
				}, player_->getPlayerData());
				ImGui::PushFont(Configuration::getInstance().getImGuiBoardRegularFont(), 0.f);
				ImGui::TextUnformatted("Lines");
				ImGui::PopFont();
				ImGui::Indent(ValueIndent);
				ImGui::PushFont(Configuration::getInstance().getImGuiMediumValueFont(), 0.f);
				ImGui::Text("%d", player_->getClearedRows());
				ImGui::PopFont();
				ImGui::Unindent(ValueIndent);
				if (player_->isHuman() && sidebarRenderer_) {
					ImGui::Dummy({0.f, SidebarSectionSpacing});
					sidebarRenderer_(player_, ImGui::GetContentRegionAvail().x);
				}
				if (comparison) {
					ImGui::Dummy({0.f, SidebarSectionSpacing});
					ImGui::PushFont(Configuration::getInstance().getImGuiScoreFont(), 20.f);
					drawScoreComparison(*comparison, scoreGapDisplay);
					ImGui::PopFont();
				}
			}
			ImGui::EndChild();
			ImGui::PopStyleColor(2);
			ImGui::PopStyleVar(3);


			if (blankSideUpAndDown) {
				ImGui::Dummy({width, (height - height_) * 0.5f});
			} else {
				ImGui::SameLine();
				ImGui::Dummy({(width - normalizedWidth * squareSize_) * 0.5f, height});
			}

			if (player_->isGameOver()) {
				int gameOverPosition = 0;
				if (auto playerData = std::get_if<game::DefaultPlayerData>(&player_->getPlayerData())) {
					gameOverPosition = playerData->position;
				} else if (auto playerData = std::get_if<game::SurvivalPlayerData>(&player_->getPlayerData())) {
					gameOverPosition = playerData->position;
				}
				drawStatusOverlay(gamePosition(gameOverPosition),
					Configuration::getInstance().getPlayerCardTextColor());
			} else if (pause.pause) {
				drawPauseOverlay(pause);
			}
		}
		ImGui::EndChild();
		ImGui::PopStyleColor(3);
		ImGui::PopStyleVar(3);
		ImGui::PopID();
	}

	const game::Player& ImGuiBoard::getPlayer() const {
		return *player_;
	}


	void ImGuiBoard::drawPauseOverlay(const game::GamePause& pause) const {
		const auto text = pause.countDown > 0 ? std::to_string(pause.countDown) : std::string{"PAUSED"};
		auto& configuration = Configuration::getInstance();
		drawStatusOverlay(text, pause.countDown > 0
			? configuration.getPlayerCardBorderColor()
			: configuration.getPlayerCardTextColor());
	}

	void ImGuiBoard::drawStatusOverlay(std::string_view text, sdl::Color textColor) const {
		float fontSize = std::clamp(boardSize_.x * 0.16f, StatusOverlayMinFontSize, StatusOverlayMaxFontSize);
		auto font = Configuration::getInstance().getImGuiScoreFont();
		glm::vec2 textSize = font->CalcTextSizeA(fontSize, std::numeric_limits<float>::max(), 0.f,
			text.data(), text.data() + text.size());
		const float initialPanelWidth = textSize.x + fontSize * 0.9f;
		if (initialPanelWidth > boardSize_.x * 0.9f) {
			fontSize *= boardSize_.x * 0.9f / initialPanelWidth;
			textSize = font->CalcTextSizeA(fontSize, std::numeric_limits<float>::max(), 0.f,
				text.data(), text.data() + text.size());
		}
		const glm::vec2 padding{fontSize * 0.45f, fontSize * 0.3f};
		const glm::vec2 panelMin = boardCenter_ - textSize * 0.5f - padding;
		const glm::vec2 panelMax = boardCenter_ + textSize * 0.5f + padding;
		const glm::vec2 shadowOffset{4.f, 4.f};
		auto drawList = ImGui::GetWindowDrawList();
		auto& configuration = Configuration::getInstance();

		drawList->AddRectFilled(panelMin + shadowOffset, panelMax + shadowOffset,
			sdl::Color{0.f, 0.f, 0.f, 0.4f}.toImU32(), 10.f);
		drawList->AddRectFilled(panelMin, panelMax,
			configuration.getPreviewBackgroundColor().toImU32(), 10.f);
		drawList->AddRect(panelMin, panelMax,
			configuration.getPlayerCardBorderColor().toImU32(), 10.f, 1.5f, ImDrawFlags_None);
		drawList->AddText(font, fontSize, boardCenter_ - textSize * 0.5f,
			textColor.toImU32(), text.data(), text.data() + text.size());
	}

	app::TextureView ImGuiBoard::getSprite(tetris::BlockType blockType) const {
		switch (blockType) {
		case tetris::BlockType::I:
			return spriteI_;
		case tetris::BlockType::J:
			return spriteJ_;
		case tetris::BlockType::L:
			return spriteL_;
		case tetris::BlockType::O:
			return spriteO_;
		case tetris::BlockType::S:
			return spriteS_;
		case tetris::BlockType::T:
			return spriteT_;
		case tetris::BlockType::Z:
			return spriteZ_;
		case tetris::BlockType::Empty:
			[[fallthrough]];
		case tetris::BlockType::Wall:
			break;
		}
		return spriteI_;
	}

}
