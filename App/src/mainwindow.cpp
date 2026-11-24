#include "mainwindow.h"

#include <app/configuration.h>
#include <app/audio/audioengine.h>
#include <app/ui/imguiextra.h>

#include <app/ui/networkdebugwindow.h>
#include <app/ui/tetriswindow.h>
#include <app/ui/windowevent.h>
#include <app/cnetwork/network.h>

#include <network/tcpclient.h>
#include <network/tcpserver.h>

#include <sdl/sdlexception.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

using namespace std::chrono_literals;

MainWindow::MainWindow(const Config& config) 
	: config_{config} {

	auto& configuration = app::Configuration::getInstance();
	const auto settings = configuration.getEditableSettings();
	restoredWindowWidth_ = settings.window.width;
	restoredWindowHeight_ = settings.window.height;
	restoredWindowX_ = settings.window.positionX;
	restoredWindowY_ = settings.window.positionY;
	windowMaximized_ = settings.window.maximized;
	setPosition(restoredWindowX_, restoredWindowY_);
	setSize(restoredWindowWidth_, restoredWindowHeight_);
	setTitle("MWetris");
	setIcon(configuration.getWindowIcon());
	setShowDemoWindow(config.showDemoWindow);
}

MainWindow::~MainWindow() {
	if (server_) {
		server_->stop();
	}
	connections_.clear();
	subWindows_.clear();
	persistWindowState();
	audioEngine_.reset();
	server_.reset();
	deviceManager_.reset();
	controlProfiles_.reset();

	ioContext_.restart();
	ioContext_.poll();

	app::Configuration::getInstance().resetRuntimeResources();
}

void MainWindow::persistWindowState() {
	if (!window_) {
		return;
	}

	const auto windowFlags = SDL_GetWindowFlags(window_);
	const bool fullscreen = isFullscreen();
	if (!fullscreen) {
		windowMaximized_ = (windowFlags & SDL_WINDOW_MAXIMIZED) != 0;
	}
	if (!fullscreen && !windowMaximized_) {
		SDL_GetWindowPosition(window_, &restoredWindowX_, &restoredWindowY_);
		SDL_GetWindowSize(window_, &restoredWindowWidth_, &restoredWindowHeight_);
	}

	auto& configuration = app::Configuration::getInstance();
	auto settings = configuration.getEditableSettings();
	if (settings.window.width == restoredWindowWidth_
		&& settings.window.height == restoredWindowHeight_
		&& settings.window.positionX == restoredWindowX_
		&& settings.window.positionY == restoredWindowY_
		&& settings.window.maximized == windowMaximized_) {
		return;
	}
	settings.window.width = restoredWindowWidth_;
	settings.window.height = restoredWindowHeight_;
	settings.window.positionX = restoredWindowX_;
	settings.window.positionY = restoredWindowY_;
	settings.window.maximized = windowMaximized_;
	if (auto result = configuration.persistEditableSettings(settings); !result) {
		spdlog::warn("Could not remember window state: {}", result.error());
	}
}

MainWindow::ExitAction MainWindow::getExitAction() const {
	return exitAction_;
}

void MainWindow::requestRestart() {
	exitAction_ = ExitAction::Restart;
	quit();
}

void MainWindow::preLoop() {
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
		throw sdl::SdlException{"Could not initialize SDL gamepad subsystem"};
	}

	auto& configuration = app::Configuration::getInstance();
	baseImGuiStyle_ = ImGui::GetStyle();
	const auto settings = configuration.getEditableSettings();
	setPosition(settings.window.positionX, settings.window.positionY);
	audioEngine_ = std::make_shared<app::audio::AudioEngine>(settings);
	applyCommittedSettings(settings);
	audioEngine_->playMusic();
	configuration.initImGuiFonts();

	configuration.init(gpuDevice_);
	connections_ += configuration.settingsChanged.connect([this](const auto& previous, const auto& current) {
		applyCommittedSettings(current, &previous);
	});

	controlProfiles_ = std::make_shared<app::ControlProfiles>(
		configuration.loadControlProfiles()
			.or_else([](const std::string& error) -> app::ControlProfilesLoadResult {
				spdlog::error("Could not load control profiles: {}", error);
				return app::ControlProfiles::createDefaultState();
			})
			.value(),
		[](const app::ControlProfilesState& state) {
			return app::Configuration::getInstance().persistControlProfiles(state);
		});
	auto deviceBindings = configuration.loadDeviceBindings()
		.or_else([](const std::string& error) -> app::DeviceBindingsLoadResult {
			spdlog::error("Could not load device bindings: {}", error);
			return std::vector<app::game::DeviceBinding>{};
		})
		.value();
	deviceManager_ = std::make_shared<app::game::DeviceManager>(
		std::move(deviceBindings),
		[](const std::vector<app::game::DeviceBinding>& state) {
			return app::Configuration::getInstance().persistDeviceBindings(state);
		});

	switch (config_.network) {
		case Network::SingleTcpClient:
			spdlog::info("SingleTcpClient");
			initSingleTcpClient();
			break;
		case Network::TcpServer:
			spdlog::info("TcpServer");
			initTcpServer();
			break;
		case Network::DebugServer:
			spdlog::info("DebugServer");
			initDebugServer();
			break;
	}

	if (config_.showDebugWindow && server_) {
		subWindows_.push_back(std::make_unique<app::ui::NetworkDebugWindow>(server_));
	}
}

void MainWindow::applyCommittedSettings(const app::Configuration::EditableSettings& settings, const app::Configuration::EditableSettings* previous) {
	if (audioEngine_ && previous) {
		audioEngine_->applySettings(*previous, settings);
	}
	if (!window_) {
		return;
	}
	if (previous) {
		requestWindowSettingsApply(settings.window, previous->window);
	} else {
		SDL_SetWindowResizable(window_, settings.window.resizable);
		SDL_SetWindowBordered(window_, settings.window.bordered);
		SDL_SetWindowMinimumSize(window_, settings.window.minWidth, settings.window.minHeight);
		SDL_SetWindowSize(window_, settings.window.width, settings.window.height);
		if (settings.window.maximized) {
			SDL_MaximizeWindow(window_);
		}
	}
	if (!previous || previous->window.limitFps != settings.window.limitFps) {
		setLoopSleepingTime(settings.window.limitFps ? 16ms : 0ms);
	}
	if (!previous || previous->window.uiScale != settings.window.uiScale) {
		userUiScale_ = settings.window.uiScale;
		uiScaleDirty_ = true;
	}
	if (!previous && gpuDevice_) {
		auto presentMode = SDL_GPU_PRESENTMODE_VSYNC;
		if (!settings.window.vsync) {
			if (SDL_WindowSupportsGPUPresentMode(gpuDevice_, window_, SDL_GPU_PRESENTMODE_IMMEDIATE)) {
				presentMode = SDL_GPU_PRESENTMODE_IMMEDIATE;
			} else if (SDL_WindowSupportsGPUPresentMode(gpuDevice_, window_, SDL_GPU_PRESENTMODE_MAILBOX)) {
				presentMode = SDL_GPU_PRESENTMODE_MAILBOX;
			} else {
				spdlog::warn("VSync cannot be disabled on this GPU/window.");
			}
		}
		if (!SDL_SetGPUSwapchainParameters(gpuDevice_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, presentMode)) {
			spdlog::warn("Could not configure swapchain presentation: {}", SDL_GetError());
		}
	}
}

void MainWindow::applyUiScale() {
	auto monitorScale = SDL_GetWindowDisplayScale(window_);
	if (monitorScale <= 0.f) {
		spdlog::warn("Could not determine monitor DPI scale: {}", SDL_GetError());
		monitorScale = 1.f;
	}
	const auto effectiveScale = monitorScale * userUiScale_;

	auto& style = ImGui::GetStyle();
	std::array<ImVec4, ImGuiCol_COUNT> colors;
	std::copy_n(style.Colors, ImGuiCol_COUNT, colors.begin());
	style = baseImGuiStyle_;
	std::copy_n(colors.begin(), ImGuiCol_COUNT, style.Colors);
	style.ScaleAllSizes(effectiveScale);
	style.FontScaleMain = effectiveScale;
	uiScaleDirty_ = false;
}

void MainWindow::initSingleTcpClient() {
	auto [ip, port] = app::Configuration::getInstance().getNetwork().server;
	for (int i = 0; i < config_.windows; ++i) {
		auto tcpClient = network::TcpClient::connectToServer(ioContext_, ip, port);
		auto type = (i == 0) ? app::ui::TetrisWindow::Type::MainWindow : app::ui::TetrisWindow::Type::SecondaryWindow;
		std::string name = (i == 0) ? "MainWindow" : fmt::format("SecondaryWindow{}", i);
		subWindows_.push_back(std::make_unique<app::ui::TetrisWindow>(name, type, *this,
			deviceManager_,
			controlProfiles_,
			audioEngine_,
			std::make_shared<app::cnetwork::Network>(tcpClient, controlProfiles_),
			[this]() { requestRestart(); }
		));
	}
}

void MainWindow::initTcpServer() {
	auto [ip, port] = app::Configuration::getInstance().getNetwork().server;
	auto settings = network::TcpServer::Settings{
		.port = port
	};
	auto server = std::make_shared<network::TcpServer>(ioContext_, settings);
	for (int i = 0; i < config_.windows; ++i) {
		auto tcpClient = network::TcpClient::connectToServer(ioContext_, ip, port);
		auto type = (i == 0) ? app::ui::TetrisWindow::Type::MainWindow : app::ui::TetrisWindow::Type::SecondaryWindow;
		std::string name = (i == 0) ? "MainWindow" : fmt::format("SecondaryWindow{}", i);
		subWindows_.push_back(std::make_unique<app::ui::TetrisWindow>(name, type, *this,
			deviceManager_,
			controlProfiles_,
			audioEngine_,
			std::make_shared<app::cnetwork::Network>(tcpClient, controlProfiles_),
			[this]() { requestRestart(); }
		));
	}
	server_ = server;
	server_->start();
}

void MainWindow::initDebugServer() {
	auto server = std::make_shared<network::DebugServer>(ioContext_);
	for (int i = 0; i < config_.windows; ++i) {
		auto debugClient = server->addClient();
		auto type = (i == 0) ? app::ui::TetrisWindow::Type::MainWindow : app::ui::TetrisWindow::Type::SecondaryWindow;
		std::string name = (i == 0) ? "MainWindow" : fmt::format("SecondaryWindow{}", i);
		subWindows_.push_back(std::make_unique<app::ui::TetrisWindow>(name, type, *this,
			deviceManager_,
			controlProfiles_,
			audioEngine_,
			std::make_shared<app::cnetwork::Network>(debugClient, controlProfiles_),
			[this]() { requestRestart(); }
		));
	}
	server_ = server;
	server_->start();
}

void MainWindow::renderImGui(const sdl::DeltaTime& deltaTime) {
	ImGui::BeginAudioFrame();
	ImGui::EnsurePlatformWindowsVisible();
	recordFrameTiming(deltaTime);
	if (uiScaleDirty_) {
		applyUiScale();
	}
	for (auto& subWindow : subWindows_) {
		subWindow->imGuiUpdate(deltaTime);
	}
	app::audio::SoundEffect semanticSound{};
	if (audioEngine_ && ImGui::ConsumeAudioSound(semanticSound)) {
		audioEngine_->play(semanticSound);
	} else if (const auto drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
		audioEngine_
		&& ImGui::IsMouseReleased(ImGuiMouseButton_Left)
		&& drag.x * drag.x + drag.y * drag.y < ImGui::GetIO().MouseDragThreshold * ImGui::GetIO().MouseDragThreshold
		&& ImGui::IsAnyItemHovered()
		&& !ImGui::GetIO().WantTextInput) {
		audioEngine_->play(app::audio::SoundEffect::UiClick);
	}
	// ImGui-captured mouse events do not reach processEvent(), so handle window mouse actions here.
	processWindowMouseActions();
	ioContext_.poll();
	deviceManager_->tick();
}

void MainWindow::recordFrameTiming(const sdl::DeltaTime& deltaTime) {
	constexpr std::uint64_t ReportInterval = 5'000'000'000;
	constexpr double NanosecondsPerMillisecond = 1'000'000.0;
	constexpr double NanosecondsPerSecond = 1'000'000'000.0;

	const auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(deltaTime).count();
	if (duration <= 0) {
		return;
	}
	const auto frameDuration = static_cast<std::uint64_t>(duration);
	frameDurationTotal_ += frameDuration;
	frameDurationMaximum_ = std::max(frameDurationMaximum_, frameDuration);
	++frameSamples_;
	if (frameDurationTotal_ < ReportInterval) {
		return;
	}

	spdlog::info(
		"[FrameTiming] samples={}, average={:.3f}ms, maximum={:.3f}ms, fps={:.1f}",
		frameSamples_,
		static_cast<double>(frameDurationTotal_) / static_cast<double>(frameSamples_) / NanosecondsPerMillisecond,
		static_cast<double>(frameDurationMaximum_) / NanosecondsPerMillisecond,
		static_cast<double>(frameSamples_) * NanosecondsPerSecond / static_cast<double>(frameDurationTotal_));
	frameDurationTotal_ = 0;
	frameDurationMaximum_ = 0;
	frameSamples_ = 0;
}

void MainWindow::processWindowMouseActions() {
	auto& configuration = app::Configuration::getInstance();
	if (configuration.isFullscreenOnDoubleClick() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
		requestFullscreenToggle();
		return;
	}

	if (configuration.isMoveWindowByHoldingDownMouse()
		&& ImGui::IsMouseClicked(ImGuiMouseButton_Left)
		&& !ImGui::IsAnyItemActive()) {
		draggingWindow_ = true;
		SDL_GetGlobalMouseState(&dragMouseX_, &dragMouseY_);
		SDL_GetWindowPosition(window_, &dragWindowX_, &dragWindowY_);
	}

	if (draggingWindow_ && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		float mouseX = 0.f;
		float mouseY = 0.f;
		SDL_GetGlobalMouseState(&mouseX, &mouseY);
		SDL_SetWindowPosition(window_, dragWindowX_ + static_cast<int>(mouseX - dragMouseX_), dragWindowY_ + static_cast<int>(mouseY - dragMouseY_));
	} else if (draggingWindow_) {
		draggingWindow_ = false;
	}
}

bool MainWindow::isFullscreen() const {
	return (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
}

void MainWindow::requestFullscreenToggle() {
	const auto eventType = app::ui::getToggleFullscreenEventType();
	if (eventType == 0) {
		spdlog::warn("Could not register fullscreen toggle event: {}", SDL_GetError());
		return;
	}
	SDL_Event event{};
	event.type = eventType;
	event.user.windowID = SDL_GetWindowID(window_);
	if (!SDL_PushEvent(&event)) {
		spdlog::warn("Could not request fullscreen toggle: {}", SDL_GetError());
	}
}

void MainWindow::requestWindowSettingsApply(
	const app::Configuration::WindowSettings& settings,
	const app::Configuration::WindowSettings& previous) {
	if (previous.resizable != settings.resizable) {
		pendingWindowChanges_.resizableChanged = true;
		pendingWindowChanges_.resizable = settings.resizable;
	}
	if (previous.bordered != settings.bordered) {
		pendingWindowChanges_.borderedChanged = true;
		pendingWindowChanges_.bordered = settings.bordered;
	}
	if (previous.minWidth != settings.minWidth || previous.minHeight != settings.minHeight) {
		pendingWindowChanges_.minimumSizeChanged = true;
		pendingWindowChanges_.minimumWidth = settings.minWidth;
		pendingWindowChanges_.minimumHeight = settings.minHeight;
	}
	if (previous.width != settings.width || previous.height != settings.height) {
		pendingWindowChanges_.sizeChanged = true;
		pendingWindowChanges_.width = settings.width;
		pendingWindowChanges_.height = settings.height;
	}
	if (previous.maximized != settings.maximized) {
		pendingWindowChanges_.maximizedChanged = true;
		pendingWindowChanges_.maximized = settings.maximized;
	}
	if (pendingWindowChanges_.eventQueued) {
		return;
	}
	if (!pendingWindowChanges_.resizableChanged
		&& !pendingWindowChanges_.borderedChanged
		&& !pendingWindowChanges_.minimumSizeChanged
		&& !pendingWindowChanges_.sizeChanged
		&& !pendingWindowChanges_.maximizedChanged) {
		return;
	}

	const auto eventType = app::ui::getApplyWindowSettingsEventType();
	if (eventType == 0) {
		spdlog::warn("Could not register window settings event: {}", SDL_GetError());
		return;
	}
	SDL_Event event{};
	event.type = eventType;
	event.user.windowID = SDL_GetWindowID(window_);
	if (!SDL_PushEvent(&event)) {
		spdlog::warn("Could not request window settings update: {}", SDL_GetError());
		return;
	}
	pendingWindowChanges_.eventQueued = true;
}

void MainWindow::toggleFullscreen() {
	draggingWindow_ = false;
	if (!SDL_SetWindowFullscreen(window_, !isFullscreen())) {
		spdlog::warn("Could not toggle fullscreen: {}", SDL_GetError());
	}
}

void MainWindow::recordInputDelay(const SDL_Event& windowEvent) {
	constexpr std::uint64_t ReportInterval = 5'000'000'000;
	constexpr double NanosecondsPerMillisecond = 1'000'000.0;

	const bool keyboardPress = windowEvent.type == SDL_EVENT_KEY_DOWN && windowEvent.key.repeat == 0;
	const bool gamepadPress = windowEvent.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
	if ((!keyboardPress && !gamepadPress) || windowEvent.common.timestamp == 0) {
		return;
	}

	const auto now = SDL_GetTicksNS();
	if (now < windowEvent.common.timestamp) {
		return;
	}

	const auto delay = now - windowEvent.common.timestamp;
	inputDelayTotal_ += delay;
	inputDelayMaximum_ = std::max(inputDelayMaximum_, delay);
	++inputDelaySamples_;

	if (inputDelayReportStart_ == 0) {
		inputDelayReportStart_ = now;
		return;
	}
	if (now - inputDelayReportStart_ < ReportInterval) {
		return;
	}

	spdlog::info(
		"[InputDelay] event-to-handler samples={}, average={:.3f}ms, maximum={:.3f}ms",
		inputDelaySamples_,
		static_cast<double>(inputDelayTotal_) / static_cast<double>(inputDelaySamples_) / NanosecondsPerMillisecond,
		static_cast<double>(inputDelayMaximum_) / NanosecondsPerMillisecond);
	inputDelayReportStart_ = now;
	inputDelayTotal_ = 0;
	inputDelayMaximum_ = 0;
	inputDelaySamples_ = 0;
}

void MainWindow::processEvent(const SDL_Event& windowEvent) {
	recordInputDelay(windowEvent);
	if (windowEvent.type == SDL_EVENT_KEY_DOWN
		&& windowEvent.key.key == SDLK_F11
		&& windowEvent.key.repeat == 0) {
		toggleFullscreen();
		return;
	}
	const auto toggleFullscreenEventType = app::ui::getToggleFullscreenEventType();
	if (toggleFullscreenEventType != 0
		&& windowEvent.type == toggleFullscreenEventType
		&& windowEvent.user.windowID == SDL_GetWindowID(window_)) {
		toggleFullscreen();
		return;
	}
	const auto applyWindowSettingsEventType = app::ui::getApplyWindowSettingsEventType();
	if (applyWindowSettingsEventType != 0
		&& windowEvent.type == applyWindowSettingsEventType
		&& windowEvent.user.windowID == SDL_GetWindowID(window_)) {
		const auto changes = pendingWindowChanges_;
		pendingWindowChanges_ = {};
		if (changes.resizableChanged) {
			SDL_SetWindowResizable(window_, changes.resizable);
		}
		if (changes.borderedChanged) {
			SDL_SetWindowBordered(window_, changes.bordered);
		}
		if (changes.minimumSizeChanged) {
			SDL_SetWindowMinimumSize(window_, changes.minimumWidth, changes.minimumHeight);
		}
		if (changes.sizeChanged) {
			SDL_SetWindowSize(window_, changes.width, changes.height);
		}
		if (changes.maximizedChanged) {
			if (changes.maximized) {
				SDL_MaximizeWindow(window_);
			} else if ((SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0) {
				SDL_RestoreWindow(window_);
			}
		}
		return;
	}
	if (deviceManager_->eventUpdate(windowEvent)) {
		return;
	}

	switch (windowEvent.type) {
		case SDL_EVENT_WINDOW_MOVED:
			if (windowEvent.window.windowID == SDL_GetWindowID(window_)) {
				const auto windowFlags = SDL_GetWindowFlags(window_);
				if ((windowFlags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) == 0) {
					restoredWindowX_ = windowEvent.window.data1;
					restoredWindowY_ = windowEvent.window.data2;
				}
			}
			break;
		case SDL_EVENT_WINDOW_RESIZED:
			if (windowEvent.window.windowID == SDL_GetWindowID(window_)) {
				const auto windowFlags = SDL_GetWindowFlags(window_);
				if ((windowFlags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) == 0) {
					restoredWindowWidth_ = windowEvent.window.data1;
					restoredWindowHeight_ = windowEvent.window.data2;
				}
			}
			break;
		case SDL_EVENT_WINDOW_MAXIMIZED:
			if (windowEvent.window.windowID == SDL_GetWindowID(window_)) {
				windowMaximized_ = true;
			}
			break;
		case SDL_EVENT_WINDOW_RESTORED:
			if (windowEvent.window.windowID == SDL_GetWindowID(window_)) {
				windowMaximized_ = false;
			}
			break;
		case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
			if (windowEvent.window.windowID == SDL_GetWindowID(window_)) {
				uiScaleDirty_ = true;
			}
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			deviceManager_->clearInput();
			if (app::Configuration::getInstance().isWindowPauseOnLostFocus()) {
				for (auto& subWindow : subWindows_) {
					if (auto* tetrisWindow = dynamic_cast<app::ui::TetrisWindow*>(subWindow.get())) {
						tetrisWindow->pauseOnFocusLost();
					}
				}
			}
			break;
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			quit();
			break;
		case SDL_EVENT_KEY_DOWN:
			switch (windowEvent.key.key) {
				case SDLK_ESCAPE:
					if (!ImGui::GetIO().WantCaptureKeyboard) {
						quit();
					}
					break;
			}
			break;
		case SDL_EVENT_QUIT:
			quit();
			break;
	}

	for (auto& subWindow : subWindows_) {
		subWindow->imGuiEventUpdate(windowEvent);
	}
}
