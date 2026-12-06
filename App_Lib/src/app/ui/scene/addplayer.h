#ifndef APP_UI_SCENE_ADDPLAYER_H
#define APP_UI_SCENE_ADDPLAYER_H

#include "scene.h"

#include "../../configuration.h"

#include "../imguiextra.h"

#include "../../game/serialize.h"
#include "../../game/device.h"
#include "../../game/playerslot.h"

#include <tetris/ai.h>

#include <variant>
#include <functional>

namespace app::game {

	class TetrisGame;
	class DeviceManager;

}

namespace app::ui::scene {

	struct AddPlayerData : public scene::SceneData {
		int index;
		std::vector<game::DevicePtr> usedDevices;
		bool addAi = false;
	};

	class AddPlayer : public Scene {
	public:
		AddPlayer(std::function<void(AddPlayer&)> addCallback, std::shared_ptr<game::DeviceManager> deviceManager);

		void imGuiUpdate(const DeltaTime& deltaTime) override;

		const game::PlayerSlot& getPlayer() const {
			return player_;
		}

		int getSlotIndex() const {
			return data_.index;
		}

		void switchedTo(const SceneData& sceneData) override;

		ImVec2 getSize() const override {
			return {520.f, 280.f};
		}
	
	private:
		struct GameMode {
			std::string name;
		};

		static const std::vector<GameMode>& getGameModes();

		void deviceConnected(game::DevicePtr device);

		void switchedFrom() override;

		std::function<void(AddPlayer&)> addCallback_;
		std::shared_ptr<game::DeviceManager> deviceManager_;

		std::vector<game::DevicePtr> allDevices_;
		std::vector<game::Ai> allAis_;

		std::string playerName_;
		tetris::Ai ais_;
		game::PlayerSlot player_;
		AddPlayerData data_{};
		ImGui::ComboVector<GameMode> gameModesCombo_;
		game::DevicePtr selectedDevice_;
		game::AiMovementStyle aiMovementStyle_ = game::AiMovementStyle::Human;
		ImGui::ComboVector<game::Ai> aisCombo_;

		mw::signals::ScopedConnections connections_;
	};

}

#endif
