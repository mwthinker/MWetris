#ifndef APP_GAME_PLAYER_H
#define APP_GAME_PLAYER_H

#include "computer.h"
#include "aimovementstyle.h"
#include "tetrisboardcontroller.h"
#include "device.h"
#include "playerboardevent.h"
#include "tetrisparameters.h"
#include "../controlprofiles.h"

#include <tetris/tetrisboard.h>

#include <mw/signal.h>

#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace app::game {

	class PlayerBoardEventInvoker {
	protected:
		friend class HumanMoveController;
		friend class AiMoveController;

		virtual ~PlayerBoardEventInvoker() = default;

		virtual void invokePlayerBoardEvent(const PlayerBoardEvent& playerBoardEvent) = 0;
	};

	class Player;
	using PlayerPtr = std::shared_ptr<Player>;

	class TetrisBoardMoveController;
	
	PlayerPtr createAiPlayer(const tetris::Ai& ai, AiMovementStyle movementStyle, int depth = 1, const PlayerData& playerData = DefaultPlayerData{}, tetris::TetrisBoard&& tetrisBoard = tetris::TetrisBoard{game::TetrisWidth, game::TetrisHeight, tetris::BlockType::L, tetris::BlockType::L});
	
	PlayerPtr createHumanPlayer(DevicePtr device, std::shared_ptr<ControlProfiles> controlProfiles, const PlayerData& playerData = DefaultPlayerData{}, tetris::TetrisBoard&& tetrisBoard = tetris::TetrisBoard{game::TetrisWidth, game::TetrisHeight, tetris::BlockType::L, tetris::BlockType::L});

	PlayerPtr createRemotePlayer(const PlayerData& playerData = DefaultPlayerData{}, tetris::TetrisBoard&& tetrisBoard = tetris::TetrisBoard{game::TetrisWidth, game::TetrisHeight, tetris::BlockType::L, tetris::BlockType::L});

	class Player : public PlayerBoardEventInvoker {
	public:
		enum class Type {
			Human,
			Ai,
			Remote
		};

		mw::PublicSignal<Player, PlayerBoardEvent> playerBoardUpdate;

		Player(
			Type type,
			std::unique_ptr<TetrisBoardMoveController> moveController,
			tetris::TetrisBoard&& tetrisBoard);

		void update(double deltaTime);

		int getRows() const;

		int getColumns() const;

		tetris::BlockType getBlockType(int x, int y) const;

		tetris::BlockType getNextBlockType() const;

		int getClearedRows() const;

		bool isGameOver() const;

		/// @brief Perform a restart.
		/// @param current
		/// @param next 
		void updateRestart(tetris::BlockType current, tetris::BlockType next);
		void resetInput();

		/// @brief Update the player data.
		/// @param playerData 
		void updatePlayerData(const PlayerData& playerData);
		void updatePlayerData(const PlayerData& playerData, const LevelUp& levelUp);

		/// @brief Update the move. Only to be called by a remote player.
		/// @param move 
		void updateMove(tetris::Move move);

		/// @brief Update the next block. Only to be called by a remote player.
		/// @param next 
		void updateNextBlock(tetris::BlockType next);

		/// @brief Add external rows.
		/// @param rows 
		void addExternalRows(const std::vector<tetris::BlockType>& rows);

		tetris::Block getBlockDown() const;

		tetris::Block getBlock() const;

		const PlayerData& getPlayerData() const;

		bool isHuman() const;

		bool isAi() const;

		bool isRemote() const;

		bool isLocal() const;

		const std::string& getName() const;
		void setName(const std::string& name);

		DevicePtr getDevice() const;
		bool setDevice(DevicePtr device);
		std::optional<ProfileId> getProfileId() const;
		bool setProfileId(const ProfileId& profileId);

		void setGravity(double gravity);

		void setClearedRows(int clearedRows);

		const std::vector<tetris::BlockType>& getBoardVector() const;

	protected:
		void handleBoardEvent(tetris::BoardEvent boardEvent, int value);
		
		void invokePlayerBoardEvent(const PlayerBoardEvent&) override;

		std::unique_ptr<TetrisBoardMoveController> moveController_;
		mw::signals::ScopedConnections connections_;
		tetris::TetrisBoard tetrisBoard_;
		mutable std::optional<tetris::Block> ghostBlock_;
		int clearedRows_ = 0;
		std::vector<tetris::BlockType> externalRows_;
		PlayerData playerData_;
		Type type_;
		std::string name_;
	};

}

#endif
