#include "tetriscontroller.h"
#include "game/serialize.h"
#include "game/tetrisgame.h"
#include "game/device.h"
#include "game/gamerules.h"
#include "graphic/gamecomponent.h"
#include "cnetwork/network.h"

#include <tetris/helper.h>

#include <spdlog/spdlog.h>

namespace app {

	namespace {

		std::unique_ptr<game::GameRules> createGameRulesInstance(const game::DefaultGameRules::Config& config) {
			return std::make_unique<game::DefaultGameRules>(config);
		}

		std::unique_ptr<game::GameRules> createGameRulesInstance(const game::SurvivalGameRules::Config& config) {
			return std::make_unique<game::SurvivalGameRules>(config);
		}

		std::unique_ptr<game::GameRules> createGameRules(const game::GameRulesConfig& gameRulesConfig) {
			std::unique_ptr<game::GameRules> rules;
			
			std::visit([&](auto&& config) {
				rules = createGameRulesInstance(config);
			}, gameRulesConfig);

			return rules;
		}

	}

	TetrisController::TetrisController(std::shared_ptr<game::DeviceManager> deviceManager, std::shared_ptr<ControlProfiles> controlProfiles, std::shared_ptr<cnetwork::Network> network, std::shared_ptr<graphic::GameComponent> gameComponent)
		: deviceManager_{deviceManager}
		, controlProfiles_{std::move(controlProfiles)}
		, network_{network}
		, gameComponent_{gameComponent} {

		connections_ += network_->networkEvent.connect([this](const cnetwork::NetworkEvent& networkEvent) {
			std::visit([&](auto&& event) {
				onNetworkEvent(event);
			}, networkEvent);
		});
		connections_ += tetrisGame_.gamePauseEvent.connect([this](const game::GamePause& gamePause) {
			tetrisEvent(gamePause);
			gameComponent_->gamePause(gamePause);
		});
		connections_ += tetrisGame_.gameOverEvent.connect([this](const game::GameOver& gameOver) {
			tetrisEvent(gameOver);
		});
	}

	TetrisController::~TetrisController() {
		playerConnections_.clear();
		connections_.clear();
		network_->stop();
	}

	void TetrisController::onNetworkEvent(const cnetwork::PlayerSlotEvent& playerSlotEvent) {
		tetrisEvent(PlayerSlotEvent{
			.playerSlot = playerSlotEvent.playerSlot,
			.slot = playerSlotEvent.index,
			.clientId = playerSlotEvent.clientId
		});
	}

	void TetrisController::onNetworkEvent(const cnetwork::GameRoomEvent& gameRoomEvent) {
		if (!gameRoomEvent.gameRoomClients.empty()) {
			gameRoomClients_ = gameRoomEvent.gameRoomClients;
		}
	}

	void TetrisController::onNetworkEvent(const cnetwork::RestartEvent& restartEvent) {
		rules_->restart();
		tetrisGame_.restart();
	}

	void TetrisController::onNetworkEvent(const cnetwork::JoinGameRoomEvent& joinGameRoomEvent) {
		gameRoomClientId_ = joinGameRoomEvent.clientId;
		setGameRoomType(GameRoomType::NetworkGameRoomLooby);
	}

	void TetrisController::onNetworkEvent(const cnetwork::PauseEvent& pauseEvent) {
		tetrisGame_.setPause(pauseEvent.pause);
	}

	void TetrisController::onNetworkEvent(const cnetwork::CreateGameEvent& createGameEvent) {
		gameRoomType_ = GameRoomType::GameSession;
		createGame(createGameEvent.players, createGameEvent.gameRulesConfig);
	}

	void TetrisController::onNetworkEvent(const cnetwork::LeaveGameRoomEvent& leaveGameRoomEvent) {
		gameRoomClientId_ = {};
		gameRoomClients_.clear();
		setGameRoomType(GameRoomType::OutsideGameRoom);
	}

	void TetrisController::onNetworkEvent(const cnetwork::ClientDisconnectedEvent& clientDisconnectedEvent) {
		// TODO! Handle client disconnect from server.
	}

	void TetrisController::onNetworkEvent(const cnetwork::GameRoomListEvent& gameRoomListEvent) {
		tetrisEvent(gameRoomListEvent);
	}

	void TetrisController::onNetworkEvent(const game::GameRoomConfigEvent& gameRoomConfigEvent) {
		gameRulesConfig_ = gameRoomConfigEvent.gameRulesConfig;
		tetrisEvent(gameRoomConfigEvent);
	}

	void TetrisController::onNetworkEvent(const cnetwork::NetworkErrorEvent& networkErrorEvent) {
		if (networkErrorEvent.insideGameRoom) {
			// Only for network games.
			gameRoomClientId_ = {};
			gameRoomClients_.clear();
			setGameRoomType(GameRoomType::OutsideGameRoom);
		}
		tetrisEvent(networkErrorEvent);
	}

	// Updates everything. Should be called each frame.
	void TetrisController::update(double deltaTime) {
		tetrisGame_.update(deltaTime);
	}

	void TetrisController::draw(int width, int height, double deltaTime) {
		gameComponent_->draw(width, height, deltaTime);
	}

	void TetrisController::createDefaultGame(game::DevicePtr device, const ProfileId& profileId, int startLevel) {
		if (network_->isInsideGameRoom()) {
			network_->leaveGameRoom();
		}
		const bool resumeSavedGame = game::hasSavedGame();
		game::PlayerPtr player = resumeSavedGame ? loadGame(device, controlProfiles_) : nullptr;
		if (!player) {
			game::DefaultPlayerData playerData{
				.level = 0,
				.points = 0
			};
			tetris::TetrisBoard tetrisBoard{game::TetrisWidth, game::TetrisHeight, tetris::randomBlockType(), tetris::randomBlockType()};
			player = createHumanPlayer(device, controlProfiles_, playerData, std::move(tetrisBoard));
		}
		player->setProfileId(profileId);
		gameRoomType_ = GameRoomType::GameSession;
		int configuredStartLevel{game::clampStartLevel(startLevel)};
		if (resumeSavedGame) {
			if (const auto* data = std::get_if<game::DefaultPlayerData>(&player->getPlayerData())) {
				configuredStartLevel = data->startLevel;
			}
		}
		createGame({player}, game::DefaultGameRules::Config{
			.startLevel = configuredStartLevel,
			.resume = resumeSavedGame
		});
		playerConnections_ += player->playerBoardUpdate.connect([](const game::PlayerBoardEvent&) {
			game::clearSavedGame();
		});
		if (resumeSavedGame) {
			tetrisGame_.setPause(true);
		}
		saveDefaultGame();
	}

	void TetrisController::setDefaultStartLevel(int startLevel) {
		if (gameRoomType_ != GameRoomType::GameSession || !isDefaultGame()) {
			return;
		}
		auto config = game::DefaultGameRules::Config{.startLevel = game::clampStartLevel(startLevel)};
		gameRulesConfig_ = config;
		if (auto* rules = dynamic_cast<game::DefaultGameRules*>(rules_.get())) {
			rules->setConfig(config);
		}
	}

	int TetrisController::getDefaultStartLevel() const {
		if (const auto* config = std::get_if<game::DefaultGameRules::Config>(&gameRulesConfig_)) {
			return config->startLevel;
		}
		return 0;
	}

	void TetrisController::startNetworkGame() {
		network_->startGame();
	}

	void TetrisController::startLocalGame(const game::GameRulesConfig& gameRulesConfig, const std::vector<game::PlayerPtr>& players) {
		if (std::holds_alternative<game::SurvivalGameRules::Config>(gameRulesConfig) && players.size() < 2) {
			spdlog::warn("[TetrisController] Survival requires at least two players.");
			return;
		}
		if (network_->isInsideGameRoom()) {
			spdlog::debug("[TetrisController] Leaving game room before starting local game.");
			network_->leaveGameRoom();
		}
		gameRoomType_ = GameRoomType::GameSession;
		createGame(players, gameRulesConfig);
		saveDefaultGame();
	}

	bool TetrisController::isPaused() const {
		return tetrisGame_.isPaused();
	}

	void TetrisController::pause() {
		const bool pause = tetrisGame_.isCountingDown() || !tetrisGame_.isPaused();
		if (network_->isInsideGameRoom()) {
			network_->sendPause(pause); // TODO! May need to handle delays, to avoid multiple pause events.
		} else {
			tetrisGame_.setPause(pause);
		}
	}

	void TetrisController::pauseOnFocusLost() {
		if (!network_->isInsideGameRoom()) {
			tetrisGame_.setPause(true);
		}
	}

	void TetrisController::restartGame() {
		if (network_->isInsideGameRoom()) {
			network_->sendRestart();
		} else {
			auto current = tetris::randomBlockType();
			auto next = tetris::randomBlockType();

			for (auto& player : tetrisGame_.getPlayers()) {
				player->updateRestart(current, next);
			}
			tetrisGame_.restart();
			rules_->restart();
		}
	}

	void TetrisController::updateGameRulesConfig(const game::GameRulesConfig& gameRulesConfig) {
		if (network_->isInsideGameRoom()) {
			network_->setGameSettings(gameRulesConfig);
		} else {
			gameRulesConfig_ = gameRulesConfig;
		}
	}

	const char* TetrisController::getGameRoomId() const {
		return network_->getGameRoomId().c_str();
	}

	bool TetrisController::isGameRoomSession() const {
		return network_->isInsideGameRoom() || gameRoomType_ == GameRoomType::LocalGameRoomLooby || gameRoomType_ == GameRoomType::GameSession;
	}

	bool TetrisController::isNetworkGame() const {
		return network_->isInsideGameRoom();
	}

	bool TetrisController::isGameOver() const {
		return tetrisGame_.isGameOver();
	}

	void TetrisController::createLocalGameRoom() {
		setGameRoomType(GameRoomType::LocalGameRoomLooby);
	}

	void TetrisController::createNetworkGameRoom(const std::string& name, bool isPublic) {
		setGameRoomType(GameRoomType::NetworkWaitingCreateGameRoom);
		network_->createGameRoom(name, isPublic);
	}

	void TetrisController::joinGameRoom(const std::string& gameRoomId) {
		network_->joinGameRoom(network::GameRoomId{gameRoomId});
	}

	void TetrisController::leaveGameRoom() {
		if (network_->isInsideGameRoom()) {
			network_->leaveGameRoom();
		} else {
			if (isDefaultGame()) {
				saveDefaultGame();
			}
			setGameRoomType(GameRoomType::OutsideGameRoom);
		}
	}

	void TetrisController::setPlayerSlot(const game::PlayerSlot& playerSlot, int slot) {
		if (network_->isInsideGameRoom()) {
			network_->setPlayerSlot(playerSlot, slot);
		} else {
			tetrisEvent(PlayerSlotEvent{playerSlot, slot, {}});
		}
	}

	void TetrisController::setReady(bool ready) {
		network_->setReady(ready);
	}

	bool TetrisController::isNetworkHost() const {
		return network_->isHost();
	}

	bool TetrisController::isNetworkReady() const {
		return network_->isReady();
	}

	bool TetrisController::areNetworkGuestsReady() const {
		return network_->allGuestsReady();
	}

	const std::map<network::ClientId, bool>& TetrisController::getNetworkClientReady() const {
		return network_->getClientReady();
	}

	const game::GameRulesConfig& TetrisController::getGameRulesConfig() const {
		return gameRulesConfig_;
	}

	int TetrisController::getNbrOfPlayers() const {
		return tetrisGame_.getNbrOfPlayers();
	}

	void TetrisController::saveDefaultGame() {
		if (network_->isInsideGameRoom()) {
			spdlog::debug("[TetrisController] Can't save default game when inside a room.");
			return;
		}

		if (!isDefaultGame()) {
			return;
		}

		const auto& player = *(tetrisGame_.getPlayers().front());
		if (!player.isGameOver()) {
			saveGame(player);
		}
	}

	void TetrisController::setFixTimestep(double delta) {
		tetrisGame_.setFixTimestep(delta);
	}

	void TetrisController::refreshGameRoomList() {
		network_->requestGameRoomList();
	}

	void TetrisController::endGameSession() {
		playerConnections_.clear();
		rules_.reset();
		tetrisGame_.stop();
		gameComponent_->initGame({});
	}

	void TetrisController::setGameRoomType(GameRoomType gameRoomType) {
		if (gameRoomType == GameRoomType::OutsideGameRoom) {
			endGameSession();
		}

		if (gameRoomType != GameRoomType::NetworkGameRoomLooby) {
			gameRoomClients_.clear();
		}

		gameRoomType_ = gameRoomType;
		tetrisEvent(GameRoomEvent{
			.type = gameRoomType_
		});
	}

	void TetrisController::createGame(const std::vector<game::PlayerPtr>& players, const game::GameRulesConfig& gameRulesConfig) {
		tetrisEvent(CreateGameEvent{});
		playerConnections_.clear();
		for (const auto& player : players) {
			playerConnections_ += player->playerBoardUpdate.connect([this, player](const game::PlayerBoardEvent& event) {
				playerBoardEvent(player, event);
			});
		}
		gameRulesConfig_ = gameRulesConfig;
		rules_ = createGameRules(gameRulesConfig);
		tetrisGame_.createGame(players);
		gameComponent_->initGame(players);
		rules_->createGame(players);
		setGameRoomType(gameRoomType_);
	}

	bool TetrisController::isDefaultGame() const {
		if (network_->isInsideGameRoom()) {
			return false;
		}

		const auto& players = tetrisGame_.getPlayers();

		if (players.size() != 1) {
			return false;
		}

		const auto& player = *players.front();

		if (!player.isHuman()) {
			return false;
		}

		if (player.getRows() != game::TetrisHeight) {
			return false;
		}

		if (player.getColumns() != game::TetrisWidth) {
			return false;
		}

		if (!dynamic_cast<game::DefaultGameRules*>(rules_.get())) {
			return false;
		}

		return true;
	}

	game::PlayerPtr TetrisController::getDefaultPlayer() const {
		if (!isDefaultGame()) {
			return nullptr;
		}
		return tetrisGame_.getPlayers().front();
	}

	const std::vector<network::GameRoomClient>& TetrisController::getGameRoomClients() const {
		return gameRoomClients_;
	}

	const network::ClientId& TetrisController::getGameRoomClientId() const {
		return gameRoomClientId_;
	}

	bool TetrisController::isConnectedToServer() const {
		return network_->isConnected();
	}

}
