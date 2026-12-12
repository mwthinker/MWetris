#ifndef APP_GAME_TETRISCONTROLLER_H
#define APP_GAME_TETRISCONTROLLER_H

#include "game/device.h"
#include "game/gamerules.h"
#include "game/player.h"
#include "game/playerslot.h"
#include "cnetwork/networkevent.h"
#include "game/tetrisgameevent.h"
#include "game/tetrisgame.h"
#include "game/tetrisgameevent.h"
#include "game/devicemanager.h"

#include <spdlog/spdlog.h>

#include <mw/signal.h>

#include <variant>

namespace app {

	namespace cnetwork {

		class Network;

	}

	namespace game {

		class TetrisGame;

	}

	namespace graphic {

		class GameComponent;

	}

	struct PlayerSlotEvent {
		game::PlayerSlot playerSlot;
		int slot;
		network::ClientId clientId;
	};

	enum class GameRoomType {
		OutsideGameRoom,
		GameSession,
		LocalGameRoomLooby,
		NetworkWaitingCreateGameRoom,
		NetworkGameRoomLooby
	};
	
	struct GameRoomEvent {
		GameRoomType type;
	};

	struct CreateGameEvent {
	};

	using TetrisEvent = std::variant<game::GamePause, game::GameOver, game::GameRoomConfigEvent, PlayerSlotEvent, GameRoomEvent, CreateGameEvent, cnetwork::GameRoomListEvent, cnetwork::NetworkErrorEvent>;

	class TetrisController {
	public:
		mw::PublicSignal<TetrisController, const TetrisEvent&> tetrisEvent;
		mw::PublicSignal<TetrisController, const game::PlayerPtr&, const game::PlayerBoardEvent&> playerBoardEvent;

		TetrisController(std::shared_ptr<game::DeviceManager> deviceManager, std::shared_ptr<ControlProfiles> controlProfiles, std::shared_ptr<cnetwork::Network> network, std::shared_ptr<graphic::GameComponent> gameComponent);
		~TetrisController();

		// Updates everything. Should be called each frame.
		void update(double deltaTime);

		void draw(int width, int height, double deltaTime);

		void startNetworkGame();

		void startLocalGame(const game::GameRulesConfig& gameRulesConfig, const std::vector<game::PlayerPtr>& players);
		bool isPaused() const;

		// Pause/Unpause the game depending on the current state of the game.
		void pause();

		// Pause a local game without toggling; online games are unaffected.
		void pauseOnFocusLost();

		// Restart the active game.
		void restartGame();

		void updateGameRulesConfig(const game::GameRulesConfig& gameRulesConfig);

		const char* getGameRoomId() const;

		bool isGameRoomSession() const;

		bool isNetworkGame() const;
		bool isGameOver() const;

		void createDefaultGame(game::DevicePtr device, const ProfileId& profileId, int startLevel);
		void setDefaultStartLevel(int startLevel);
		int getDefaultStartLevel() const;
		void createLocalGameRoom();
		void createNetworkGameRoom(const std::string& name, bool isPublic);

		void joinGameRoom(const std::string& gameRoomId);

		void leaveGameRoom();

		void setPlayerSlot(const game::PlayerSlot& playerSlot, int slot);

		void setReady(bool ready);

		bool isNetworkHost() const;

		bool isNetworkReady() const;

		bool areNetworkGuestsReady() const;

		const std::map<network::ClientId, bool>& getNetworkClientReady() const;

		const game::GameRulesConfig& getGameRulesConfig() const;

		int getNbrOfPlayers() const;

		void saveDefaultGame();

		void setFixTimestep(double delta);

		void refreshGameRoomList();

		bool isDefaultGame() const;
		game::PlayerPtr getDefaultPlayer() const;

		const std::vector<network::GameRoomClient>& getGameRoomClients() const;
		const network::ClientId& getGameRoomClientId() const;

		bool isConnectedToServer() const;

	private:
		void createGame(const std::vector<game::PlayerPtr>& players, const game::GameRulesConfig& gameRulesConfig);
		void endGameSession();

		void onNetworkEvent(const cnetwork::PlayerSlotEvent& playerSlotEvent);
		void onNetworkEvent(const cnetwork::RestartEvent& restartEvent);
		void onNetworkEvent(const cnetwork::JoinGameRoomEvent& joinGameRoomEvent);
		void onNetworkEvent(const cnetwork::GameRoomEvent& gameRoomEvent);
		void onNetworkEvent(const cnetwork::PauseEvent& pauseEvent);
		void onNetworkEvent(const cnetwork::CreateGameEvent& createGameEvent);
		void onNetworkEvent(const cnetwork::LeaveGameRoomEvent& leaveGameRoomEvent);
		void onNetworkEvent(const cnetwork::ClientDisconnectedEvent& clientDisconnectedEvent);
		void onNetworkEvent(const cnetwork::GameRoomListEvent& gameRoomListEvent);
		void onNetworkEvent(const game::GameRoomConfigEvent& gameRoomConfigEvent);
		void onNetworkEvent(const cnetwork::NetworkErrorEvent& networkErrorEvent);

		void setGameRoomType(GameRoomType gameRoomType);

		mw::signals::ScopedConnections connections_;
		mw::signals::ScopedConnections playerConnections_;
		std::shared_ptr<game::DeviceManager> deviceManager_;
		std::shared_ptr<ControlProfiles> controlProfiles_;
		std::unique_ptr<game::GameRules> rules_;
		std::shared_ptr<cnetwork::Network> network_;
		game::TetrisGame tetrisGame_;
		std::shared_ptr<graphic::GameComponent> gameComponent_;
		GameRoomType gameRoomType_ = GameRoomType::OutsideGameRoom;
		game::GameRulesConfig gameRulesConfig_;
		std::vector<network::GameRoomClient> gameRoomClients_;
		network::ClientId gameRoomClientId_;
	};

}

#endif
