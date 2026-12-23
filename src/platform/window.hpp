#pragma once

#include "core/constants.hpp"
#include "platform/input.hpp"

#include <memory>
#include <string>

namespace dg4 {

struct WindowConfig {
	std::string title = "Digging Game 4";
	int width = constants::kDefaultScreenWidth;
	int height = constants::kDefaultScreenHeight;
	bool resizable = true;
	bool vsync = false;
	int gl_major = 4;
	int gl_minor = 3;
};

// Cross-platform zero-dependency native OpenGL window (Win32/WGL on Windows, X11/GLX on Linux).
class PlatformWindow {
public:
	PlatformWindow();
	~PlatformWindow();

	PlatformWindow(const PlatformWindow&) = delete;
	PlatformWindow& operator=(const PlatformWindow&) = delete;

	bool Create(const WindowConfig& config, std::string* out_error = nullptr);
	void Destroy();

	void PollEvents();
	void SwapBuffers();

	bool IsOpen() const;
	bool ShouldClose() const;
	void RequestClose();

	int Width() const;
	int Height() const;
	bool ConsumeResized();

	const InputState& Input() const;
	void SetTitle(const std::string& title);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace dg4
