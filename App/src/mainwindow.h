#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <sdl/window.h>

#include <app/ui/subwindow.h>
#include <app/game/devicemanager.h>
#include <app/configuration.h>
#include <network/debugserver.h>

#include <network/servercore.h>
#include <mw/signal.h>

#include <cstdint>

namespace app {

	class ControlProfiles;
	namespace audio { class AudioEngine; }

}

enum class Network {
	SingleTcpClient,
	TcpServer,
	DebugServer
};

class MainWindow : public sdl::Window {
public:
	enum class ExitAction {
		Quit,
		Restart
	};

	struct Config {
		int windows = 1;
		bool showDebugWindow = false;
		bool showDemoWindow = false;
		Network network = Network::SingleTcpClient;
	};

	explicit MainWindow(const Config& config);

	~MainWindow() override;

	ExitAction getExitAction() const;
	
private:
	void requestRestart();
	void preLoop() override;

	void initSingleTcpClient();

	void initTcpServer();

	void initDebugServer();

	void processEvent(const SDL_Event& windowEvent) override;
	void recordInputDelay(const SDL_Event& windowEvent);
	void recordFrameTiming(const sdl::DeltaTime& deltaTime);
	void processWindowMouseActions();
	bool isFullscreen() const;
	void requestFullscreenToggle();
	void requestWindowSettingsApply(
		const app::Configuration::WindowSettings& settings,
		const app::Configuration::WindowSettings& previous);
	void toggleFullscreen();
	void persistWindowState();
	void applyCommittedSettings(const app::Configuration::EditableSettings& settings, const app::Configuration::EditableSettings* previous = nullptr);
	void applyUiScale();

	void renderImGui(const sdl::DeltaTime& deltaTime) override;
		
	asio::io_context ioContext_; // Must be declared first to guarantee destruction order.
	std::shared_ptr<app::ControlProfiles> controlProfiles_;
	std::shared_ptr<app::game::DeviceManager> deviceManager_;
	std::shared_ptr<app::audio::AudioEngine> audioEngine_;
	std::vector<std::unique_ptr<app::ui::SubWindow>> subWindows_;
	std::shared_ptr<network::ServerCore> server_;
	mw::signals::ScopedConnections connections_;
	Config config_;
	ExitAction exitAction_ = ExitAction::Quit;
	bool draggingWindow_ = false;
	float dragMouseX_ = 0.f;
	float dragMouseY_ = 0.f;
	int dragWindowX_ = 0;
	int dragWindowY_ = 0;
	int restoredWindowX_ = 0;
	int restoredWindowY_ = 0;
	int restoredWindowWidth_ = 0;
	int restoredWindowHeight_ = 0;
	bool windowMaximized_ = false;
	struct PendingWindowChanges {
		bool eventQueued = false;
		bool resizableChanged = false;
		bool resizable = false;
		bool borderedChanged = false;
		bool bordered = false;
		bool minimumSizeChanged = false;
		int minimumWidth = 0;
		int minimumHeight = 0;
		bool sizeChanged = false;
		int width = 0;
		int height = 0;
		bool maximizedChanged = false;
		bool maximized = false;
	} pendingWindowChanges_;
	ImGuiStyle baseImGuiStyle_{};
	float userUiScale_ = 1.f;
	bool uiScaleDirty_ = true;
	std::uint64_t inputDelayReportStart_ = 0;
	std::uint64_t inputDelayTotal_ = 0;
	std::uint64_t inputDelayMaximum_ = 0;
	std::uint64_t inputDelaySamples_ = 0;
	std::uint64_t frameDurationTotal_ = 0;
	std::uint64_t frameDurationMaximum_ = 0;
	std::uint64_t frameSamples_ = 0;
};

#endif
