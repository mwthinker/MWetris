#ifndef APP_UI_CONTROLSPRESENTER_H
#define APP_UI_CONTROLSPRESENTER_H

#include "../controlprofiles.h"
#include "../game/device.h"

#include <memory>
#include <string>

struct ImVec2;

namespace app {

	namespace game {

		class DeviceManager;
		class Player;

	}

}

namespace app::ui {

	class ControlsPresenter {
	public:
		ControlsPresenter(std::string windowName, std::shared_ptr<game::DeviceManager> deviceManager, std::shared_ptr<ControlProfiles> controlProfiles);

		void drawMenu(ImVec2 selectorPadding);
		void drawProfileDialog();
		void drawBindingDialog();
		void drawDeviceProfileSelection(const std::shared_ptr<game::Player>& player, float width);

	private:
		enum class ProfileDialogAction {
			None,
			Duplicate,
			Edit,
			Delete,
		};

		struct DialogState {
			ProfileDialogAction action = ProfileDialogAction::None;
			ProfileId profileId;
			std::string deviceGuid;
			std::string profileName;
			std::string name;
			InputTiming timing;
			std::string error;
			std::weak_ptr<game::Player> player;
			bool openRequested = false;
		};

		struct BindingDialogState {
			game::DevicePtr device;
			std::string error;
			bool openRequested = false;
		};

		static const char* dialogTitle(ProfileDialogAction action);

		void openProfileDialog(ProfileDialogAction action, const InputProfile& profile,
			std::string deviceGuid = {}, std::weak_ptr<game::Player> player = {});
		void closeProfileDialog();
		void openBindingDialog(const game::DevicePtr& device);
		void closeBindingDialog();

		std::string selectedOptionsDeviceGuid_;
		std::string optionsError_;
		DialogState dialog_;
		BindingDialogState bindingDialog_;
		std::string popupIdSuffix_;
		std::string bindingPopupIdSuffix_;
		std::shared_ptr<game::DeviceManager> deviceManager_;
		std::shared_ptr<ControlProfiles> controlProfiles_;
	};

}

#endif
