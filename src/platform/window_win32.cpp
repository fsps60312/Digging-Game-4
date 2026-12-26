#if defined(_WIN32)

#include "platform/window.hpp"
#include "core/log.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <GL/gl.h>

namespace dg4 {

namespace {

// Minimal WGL extension constants/types (avoids wglext.h external dependency)
constexpr int WGL_DRAW_TO_WINDOW_ARB = 0x2001;
constexpr int WGL_SUPPORT_OPENGL_ARB = 0x2010;
constexpr int WGL_DOUBLE_BUFFER_ARB = 0x2011;
constexpr int WGL_PIXEL_TYPE_ARB = 0x2013;
constexpr int WGL_TYPE_RGBA_ARB = 0x202B;
constexpr int WGL_COLOR_BITS_ARB = 0x2014;
constexpr int WGL_DEPTH_BITS_ARB = 0x2022;
constexpr int WGL_STENCIL_BITS_ARB = 0x2023;
constexpr int WGL_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
constexpr int WGL_CONTEXT_MINOR_VERSION_ARB = 0x2092;
constexpr int WGL_CONTEXT_PROFILE_MASK_ARB = 0x9126;
constexpr int WGL_CONTEXT_CORE_PROFILE_BIT_ARB = 0x00000001;
constexpr int WGL_CONTEXT_FLAGS_ARB = 0x2094;
constexpr int WGL_CONTEXT_DEBUG_BIT_ARB = 0x0001;

using PFNWGLCHOOSEPIXELFORMATARBPROC = BOOL(WINAPI*)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);
using PFNWGLCREATECONTEXTATTRIBSARBPROC = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
using PFNWGLSWAPINTERVALEXTPROC = BOOL(WINAPI*)(int);

Key TranslateWin32Key(WPARAM vk) {
	switch (vk) {
	case 'W': return Key::W;
	case 'A': return Key::A;
	case 'S': return Key::S;
	case 'D': return Key::D;
	case 'T': return Key::T;
	case 'G': return Key::G;
	case 'F': return Key::F;
	case 'H': return Key::H;
	case 'R': return Key::R;
	case 'Y': return Key::Y;
	case 'Z': return Key::Z;
	case 'X': return Key::X;
	case 'Q': return Key::Q;
	case 'E': return Key::E;
	case 'N': return Key::N;
	case 'P': return Key::P;
	case 'L': return Key::L;
	case 'C': return Key::C;
	case 'M': return Key::M;
	case '0': return Key::Digit0;
	case '1': return Key::Digit1;
	case '2': return Key::Digit2;
	case '3': return Key::Digit3;
	case '4': return Key::Digit4;
	case '5': return Key::Digit5;
	case '6': return Key::Digit6;
	case '7': return Key::Digit7;
	case '8': return Key::Digit8;
	case '9': return Key::Digit9;
	case VK_F1: return Key::F1;
	case VK_F2: return Key::F2;
	case VK_F3: return Key::F3;
	case VK_F4: return Key::F4;
	case VK_F5: return Key::F5;
	case VK_F6: return Key::F6;
	case VK_F7: return Key::F7;
	case VK_F8: return Key::F8;
	case VK_F9: return Key::F9;
	case VK_F10: return Key::F10;
	case VK_F11: return Key::F11;
	case VK_F12: return Key::F12;
	case VK_ESCAPE: return Key::Escape;
	case VK_SPACE: return Key::Space;
	case VK_RETURN: return Key::Enter;
	case VK_TAB: return Key::Tab;
	case VK_SHIFT:
	case VK_LSHIFT: return Key::LeftShift;
	case VK_CONTROL:
	case VK_LCONTROL: return Key::LeftCtrl;
	case VK_OEM_4: return Key::LeftBracket;
	case VK_OEM_6: return Key::RightBracket;
	case VK_OEM_5: return Key::Backslash;
	case VK_OEM_2: return Key::Slash;
	case VK_PRIOR: return Key::PageUp;
	case VK_NEXT: return Key::PageDown;
	case VK_LEFT: return Key::Left;
	case VK_RIGHT: return Key::Right;
	case VK_UP: return Key::Up;
	case VK_DOWN: return Key::Down;
	default: return Key::Unknown;
	}
}

} // namespace

struct PlatformWindow::Impl {
	HINSTANCE hinstance = nullptr;
	HWND hwnd = nullptr;
	HDC hdc = nullptr;
	HGLRC hglrc = nullptr;
	int width = 0;
	int height = 0;
	bool should_close = false;
	bool resized = false;
	InputState input;

	static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
		Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
		if (msg == WM_NCCREATE) {
			auto* cs = reinterpret_cast<CREATESTRUCTA*>(lparam);
			self = reinterpret_cast<Impl*>(cs->lpCreateParams);
			SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
		}
		if (!self) return DefWindowProcA(hwnd, msg, wparam, lparam);

		switch (msg) {
		case WM_CLOSE:
			self->should_close = true;
			return 0;
		case WM_SIZE: {
			const int w = LOWORD(lparam);
			const int h = HIWORD(lparam);
			if (w > 0 && h > 0 && (w != self->width || h != self->height)) {
				self->width = w;
				self->height = h;
				self->resized = true;
			}
			return 0;
		}
		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
			self->input.SetKey(TranslateWin32Key(wparam), true);
			return 0;
		case WM_KEYUP:
		case WM_SYSKEYUP:
			self->input.SetKey(TranslateWin32Key(wparam), false);
			return 0;
		case WM_KILLFOCUS:
			self->input.ClearKeys();
			return 0;
		case WM_ENTERSIZEMOVE:
			DG4_LOG_DEBUG("WIN32", "Entered modal move/resize loop (WM_ENTERSIZEMOVE)");
			return DefWindowProcA(hwnd, msg, wparam, lparam);
		case WM_EXITSIZEMOVE:
			DG4_LOG_DEBUG("WIN32", "Exited modal move/resize loop (WM_EXITSIZEMOVE)");
			return DefWindowProcA(hwnd, msg, wparam, lparam);
		case WM_MOUSEMOVE:
			self->input.SetCursorPos(Vec2d(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)));
			return 0;
		default:
			return DefWindowProcA(hwnd, msg, wparam, lparam);
		}
	}
};

PlatformWindow::PlatformWindow() : impl_(std::make_unique<Impl>()) {}
PlatformWindow::~PlatformWindow() { Destroy(); }

bool PlatformWindow::Create(const WindowConfig& config, std::string* out_error) {
	Destroy();
	impl_->hinstance = GetModuleHandleA(nullptr);
	impl_->width = config.width;
	impl_->height = config.height;
	impl_->should_close = false;
	impl_->resized = false;

	DG4_LOG_INFO("WIN32", "Creating Win32/WGL window ", config.width, "x", config.height,
		" (GL ", config.gl_major, ".", config.gl_minor, " Core, resizable=", config.resizable,
		", vsync=", config.vsync, ")");

	// Step 1: Register window class
	static const char* kClassName = "DG4Win32WindowClass";
	WNDCLASSEXA wc{};
	wc.cbSize = sizeof(wc);
	wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = Impl::WndProc;
	wc.hInstance = impl_->hinstance;
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc.lpszClassName = kClassName;
	RegisterClassExA(&wc);

	// Step 2: Bootstrap dummy WGL context to load WGL_ARB_* extensions
	PFNWGLCHOOSEPIXELFORMATARBPROC wglChoosePixelFormatARB = nullptr;
	PFNWGLCREATECONTEXTATTRIBSARBPROC wglCreateContextAttribsARB = nullptr;
	PFNWGLSWAPINTERVALEXTPROC wglSwapIntervalEXT = nullptr;
	{
		HWND dummy_hwnd = CreateWindowExA(0, kClassName, "dg4_dummy", WS_OVERLAPPEDWINDOW,
			0, 0, 1, 1, nullptr, nullptr, impl_->hinstance, nullptr);
		if (!dummy_hwnd) {
			const DWORD err = GetLastError();
			if (out_error) *out_error = "Win32: failed to create dummy window (GetLastError=" + std::to_string(err) + ")";
			DG4_LOG_ERROR("WIN32", "Dummy window creation failed, GetLastError=", err);
			return false;
		}
		HDC dummy_dc = GetDC(dummy_hwnd);
		PIXELFORMATDESCRIPTOR pfd{};
		pfd.nSize = sizeof(pfd);
		pfd.nVersion = 1;
		pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
		pfd.iPixelType = PFD_TYPE_RGBA;
		pfd.cColorBits = 32;
		pfd.cDepthBits = 24;
		pfd.cStencilBits = 8;
		const int pf = ChoosePixelFormat(dummy_dc, &pfd);
		SetPixelFormat(dummy_dc, pf, &pfd);
		HGLRC dummy_rc = wglCreateContext(dummy_dc);
		wglMakeCurrent(dummy_dc, dummy_rc);

		wglChoosePixelFormatARB = reinterpret_cast<PFNWGLCHOOSEPIXELFORMATARBPROC>(
			wglGetProcAddress("wglChoosePixelFormatARB"));
		wglCreateContextAttribsARB = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
			wglGetProcAddress("wglCreateContextAttribsARB"));
		wglSwapIntervalEXT = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(
			wglGetProcAddress("wglSwapIntervalEXT"));

		DG4_LOG_INFO("WGL", "Extensions: ChoosePixelFormatARB=", (wglChoosePixelFormatARB != nullptr),
			", CreateContextAttribsARB=", (wglCreateContextAttribsARB != nullptr),
			", SwapIntervalEXT=", (wglSwapIntervalEXT != nullptr));

		wglMakeCurrent(nullptr, nullptr);
		wglDeleteContext(dummy_rc);
		ReleaseDC(dummy_hwnd, dummy_dc);
		DestroyWindow(dummy_hwnd);
	}

	// Step 3: Create real window sized to exact client dimensions
	DWORD style = WS_OVERLAPPEDWINDOW;
	if (!config.resizable) {
		style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
	}
	RECT rect{ 0, 0, config.width, config.height };
	AdjustWindowRect(&rect, style, FALSE);

	impl_->hwnd = CreateWindowExA(
		0, kClassName, config.title.c_str(), style,
		CW_USEDEFAULT, CW_USEDEFAULT,
		rect.right - rect.left, rect.bottom - rect.top,
		nullptr, nullptr, impl_->hinstance, impl_.get());
	if (!impl_->hwnd) {
		const DWORD err = GetLastError();
		if (out_error) *out_error = "Win32: failed to create main window (GetLastError=" + std::to_string(err) + ")";
		DG4_LOG_ERROR("WIN32", "Main window creation failed, GetLastError=", err);
		return false;
	}
	impl_->hdc = GetDC(impl_->hwnd);

	int pixel_format = 0;
	UINT num_formats = 0;
	if (wglChoosePixelFormatARB) {
		const int attribs[] = {
			WGL_DRAW_TO_WINDOW_ARB, GL_TRUE,
			WGL_SUPPORT_OPENGL_ARB, GL_TRUE,
			WGL_DOUBLE_BUFFER_ARB, GL_TRUE,
			WGL_PIXEL_TYPE_ARB, WGL_TYPE_RGBA_ARB,
			WGL_COLOR_BITS_ARB, 32,
			WGL_DEPTH_BITS_ARB, 24,
			WGL_STENCIL_BITS_ARB, 8,
			0
		};
		wglChoosePixelFormatARB(impl_->hdc, attribs, nullptr, 1, &pixel_format, &num_formats);
	}
	PIXELFORMATDESCRIPTOR pfd{};
	pfd.nSize = sizeof(pfd);
	if (pixel_format == 0) {
		pfd.nVersion = 1;
		pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
		pfd.iPixelType = PFD_TYPE_RGBA;
		pfd.cColorBits = 32;
		pfd.cDepthBits = 24;
		pixel_format = ChoosePixelFormat(impl_->hdc, &pfd);
	} else {
		DescribePixelFormat(impl_->hdc, pixel_format, sizeof(pfd), &pfd);
	}
	if (!SetPixelFormat(impl_->hdc, pixel_format, &pfd)) {
		const DWORD err = GetLastError();
		if (out_error) *out_error = "Win32: SetPixelFormat failed (GetLastError=" + std::to_string(err) + ")";
		DG4_LOG_ERROR("WGL", "SetPixelFormat(", pixel_format, ") failed, GetLastError=", err);
		Destroy();
		return false;
	}
	DG4_LOG_INFO("WGL", "Selected pixel format #", pixel_format, " (color=", static_cast<int>(pfd.cColorBits),
		" depth=", static_cast<int>(pfd.cDepthBits), ")");

	if (wglCreateContextAttribsARB) {
		int flags = 0;
#if !defined(NDEBUG)
		flags |= WGL_CONTEXT_DEBUG_BIT_ARB;
#endif
		const int ctx_attribs[] = {
			WGL_CONTEXT_MAJOR_VERSION_ARB, config.gl_major,
			WGL_CONTEXT_MINOR_VERSION_ARB, config.gl_minor,
			WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
			WGL_CONTEXT_FLAGS_ARB, flags,
			0
		};
		impl_->hglrc = wglCreateContextAttribsARB(impl_->hdc, nullptr, ctx_attribs);
		if (!impl_->hglrc) {
			DG4_LOG_WARN("WGL", "wglCreateContextAttribsARB(", config.gl_major, ".", config.gl_minor,
				") failed (GetLastError=", GetLastError(), "), falling back to legacy wglCreateContext");
		}
	}
	if (!impl_->hglrc) {
		impl_->hglrc = wglCreateContext(impl_->hdc);
	}
	if (!impl_->hglrc || !wglMakeCurrent(impl_->hdc, impl_->hglrc)) {
		const DWORD err = GetLastError();
		if (out_error) *out_error = "Win32: failed to create/activate OpenGL context (GetLastError=" + std::to_string(err) + ")";
		DG4_LOG_ERROR("WGL", "Context creation or wglMakeCurrent failed, GetLastError=", err);
		Destroy();
		return false;
	}
	if (wglSwapIntervalEXT) {
		wglSwapIntervalEXT(config.vsync ? 1 : 0);
	}

	ShowWindow(impl_->hwnd, SW_SHOW);
	UpdateWindow(impl_->hwnd);
	DG4_LOG_INFO("WIN32", "Window & OpenGL context ready");
	return true;
}

void PlatformWindow::Destroy() {
	if (!impl_) return;
	if (impl_->hglrc) {
		wglMakeCurrent(nullptr, nullptr);
		wglDeleteContext(impl_->hglrc);
		impl_->hglrc = nullptr;
	}
	if (impl_->hdc && impl_->hwnd) {
		ReleaseDC(impl_->hwnd, impl_->hdc);
		impl_->hdc = nullptr;
	}
	if (impl_->hwnd) {
		DestroyWindow(impl_->hwnd);
		impl_->hwnd = nullptr;
	}
}

void PlatformWindow::PollEvents() {
	impl_->input.BeginFrame();
	MSG msg{};
	while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
		if (msg.message == WM_QUIT) {
			impl_->should_close = true;
		} else {
			TranslateMessage(&msg);
			DispatchMessageA(&msg);
		}
	}
}

void PlatformWindow::SwapBuffers() {
	if (impl_->hdc) ::SwapBuffers(impl_->hdc);
}

bool PlatformWindow::IsOpen() const { return impl_->hwnd != nullptr; }
bool PlatformWindow::ShouldClose() const { return impl_->should_close; }
void PlatformWindow::RequestClose() { impl_->should_close = true; }
int PlatformWindow::Width() const { return impl_->width; }
int PlatformWindow::Height() const { return impl_->height; }
bool PlatformWindow::ConsumeResized() {
	const bool r = impl_->resized;
	impl_->resized = false;
	return r;
}
const InputState& PlatformWindow::Input() const { return impl_->input; }
void PlatformWindow::SetTitle(const std::string& title) {
	if (impl_->hwnd) SetWindowTextA(impl_->hwnd, title.c_str());
}

} // namespace dg4

#endif // _WIN32
