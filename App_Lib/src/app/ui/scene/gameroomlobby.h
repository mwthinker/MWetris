#ifndef APP_UI_SCENE_GAMEROOMLOOBY_H
#define APP_UI_SCENE_GAMEROOMLOOBY_H

#include "scene.h"

#include "configuration.h"

#include "ui/imguiextra.h"

#include "game/serialize.h"
#include "game/playerslot.h"
#include "game/devicemanager.h"
#include "game/defaultgamerules.h"
#include "cnetwork/networkevent.h"

#include <tetris/ai.h>

#include <memory>

namespace app {

	class TetrisController;
	struct PlayerSlotEvent;

	namespace game {

		class Network;
		class DeviceManager;

	}

}

namespace app::ui::scene {

	class AddPlayer;

	struct GameRoomLoobyData : public scene::SceneData {
		enum class Type {
			Local,
			Network
		};

		Type type = Type::Local;
	};

	class GameRoomLooby : public Scene {
	public:
		GameRoomLooby(std::shared_ptr<TetrisController> tetrisController, std::shared_ptr<game::DeviceManager> deviceManager, std::shared_ptr<ControlProfiles> controlProfiles);

		void imGuiUpdate(const DeltaTime& deltaTime) override;

	private:
		struct LobbyMember {
			network::ClientId clientId;
			std::string label;
			std::string playerNames;
		};

		void onPlayerSlotEvent(const PlayerSlotEvent& playerSlotEvent);
		void updateLobbyMembers();

		void switchedTo(const SceneData& sceneData) override;
		void switchedFrom() override;

		std::shared_ptr<TetrisController> tetrisController_;
		std::shared_ptr<ControlProfiles> controlProfiles_;
		std::string serverId_ = "";
		mw::signals::ScopedConnections connections_;

		std::vector<game::PlayerSlot> playerSlots_;
		std::vector<network::ClientId> playerSlotClientIds_;
		bool openPopUp_ = false;
		std::unique_ptr<AddPlayer> addPlayer_;
		std::vector<LobbyMember> members_;
		bool membersDirty_ = true;
		GameRoomLoobyData gameRoomSceneData_;
		game::GameRulesConfig gameRulesConfig_;
	};

}

#endif
