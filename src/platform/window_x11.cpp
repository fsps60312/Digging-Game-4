#if defined(__linux__)

#include "platform/window.hpp"
#include "core/log.hpp"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <GL/glx.h>

#include <cstring>

namespace dg4 {

namespace {

constexpr int kGlxContextMajorVersionArb = 0x2091;
constexpr int kGlxContextMinorVersionArb = 0x2092;
constexpr int kGlxContextProfileMaskArb = 0x9126;
constexpr int kGlxContextCoreProfileBitArb = 0x00000001;

using GlxCreateContextAttribsArbFn = GLXContext(*)(Display*, GLXFBConfig, GLXContext, Bool, const int*);

Key TranslateX11KeySym(KeySym ks) {
	switch (ks) {
	case XK_w: case XK_W: return Key::W;
	case XK_a: case XK_A: return Key::A;
	case XK_s: case XK_S: return Key::S;
	case XK_d: case XK_D: return Key::D;
	case XK_t: case XK_T: return Key::T;
	case XK_g: case XK_G: return Key::G;
	case XK_f: case XK_F: return Key::F;
	case XK_h: case XK_H: return Key::H;
	case XK_r: case XK_R: return Key::R;
	case XK_y: case XK_Y: return Key::Y;
	case XK_z: case XK_Z: return Key::Z;
	case XK_x: case XK_X: return Key::X;
	case XK_q: case XK_Q: return Key::Q;
	case XK_e: case XK_E: return Key::E;
	case XK_n: case XK_N: return Key::N;
	case XK_p: case XK_P: return Key::P;
	case XK_l: case XK_L: return Key::L;
	case XK_c: case XK_C: return Key::C;
	case XK_m: case XK_M: return Key::M;
	case XK_0: return Key::Digit0;
	case XK_1: return Key::Digit1;
	case XK_2: return Key::Digit2;
	case XK_3: return Key::Digit3;
	case XK_4: return Key::Digit4;
	case XK_5: return Key::Digit5;
	case XK_6: return Key::Digit6;
	case XK_7: return Key::Digit7;
	case XK_8: return Key::Digit8;
	case XK_9: return Key::Digit9;
	case XK_F1: return Key::F1;
	case XK_F2: return Key::F2;
	case XK_F3: return Key::F3;
	case XK_F4: return Key::F4;
	case XK_F5: return Key::F5;
	case XK_F6: return Key::F6;
	case XK_F7: return Key::F7;
	case XK_F8: return Key::F8;
	case XK_F9: return Key::F9;
	case XK_F10: return Key::F10;
	case XK_F11: return Key::F11;
	case XK_F12: return Key::F12;
	case XK_Escape: return Key::Escape;
	case XK_space: return Key::Space;
	case XK_Return: return Key::Enter;
	case XK_Tab: return Key::Tab;
	case XK_Shift_L: return Key::LeftShift;
	case XK_Control_L: return Key::LeftCtrl;
	case XK_bracketleft: return Key::LeftBracket;
	case XK_bracketright: return Key::RightBracket;
	case XK_backslash: case XK_bar: return Key::Backslash;
	case XK_slash: case XK_question: return Key::Slash;
	case XK_Page_Up: return Key::PageUp;
	case XK_Page_Down: return Key::PageDown;
	case XK_Left: return Key::Left;
	case XK_Right: return Key::Right;
	case XK_Up: return Key::Up;
	case XK_Down: return Key::Down;
	default: return Key::Unknown;
	}
}

} // namespace

struct PlatformWindow::Impl {
	Display* display = nullptr;
	Window window = 0;
	Colormap colormap = 0;
	GLXContext context = nullptr;
	Atom wm_delete_window = 0;
	int width = 0;
	int height = 0;
	bool should_close = false;
	bool resized = false;
	InputState input;
};

PlatformWindow::PlatformWindow() : impl_(std::make_unique<Impl>()) {}
PlatformWindow::~PlatformWindow() { Destroy(); }

bool PlatformWindow::Create(const WindowConfig& config, std::string* out_error) {
	Destroy();
	impl_->width = config.width;
	impl_->height = config.height;
	impl_->should_close = false;
	impl_->resized = false;

	impl_->display = XOpenDisplay(nullptr);
	if (!impl_->display) {
		if (out_error) *out_error = "X11: failed to open display (DISPLAY not set?)";
		DG4_LOG_ERROR("X11", "XOpenDisplay failed (DISPLAY not set?)");
		return false;
	}
	DG4_LOG_INFO("X11", "Creating X11/GLX window ", config.width, "x", config.height,
		" (GL ", config.gl_major, ".", config.gl_minor, " Core)");

	const int screen = DefaultScreen(impl_->display);
	static constexpr int kVisualAttribs[] = {
		GLX_X_RENDERABLE, True,
		GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
		GLX_RENDER_TYPE, GLX_RGBA_BIT,
		GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
		GLX_RED_SIZE, 8,
		GLX_GREEN_SIZE, 8,
		GLX_BLUE_SIZE, 8,
		GLX_ALPHA_SIZE, 8,
		GLX_DEPTH_SIZE, 24,
		GLX_DOUBLEBUFFER, True,
		None
	};

	int fb_count = 0;
	GLXFBConfig* fbc = glXChooseFBConfig(impl_->display, screen, kVisualAttribs, &fb_count);
	if (!fbc || fb_count == 0) {
		if (out_error) *out_error = "GLX: failed to find matching FBConfig";
		Destroy();
		return false;
	}
	GLXFBConfig best_fbc = fbc[0];
	XFree(fbc);

	XVisualInfo* vi = glXGetVisualFromFBConfig(impl_->display, best_fbc);
	if (!vi) {
		if (out_error) *out_error = "GLX: glXGetVisualFromFBConfig failed";
		Destroy();
		return false;
	}

	Window root = RootWindow(impl_->display, vi->screen);
	impl_->colormap = XCreateColormap(impl_->display, root, vi->visual, AllocNone);

	XSetWindowAttributes swa{};
	swa.colormap = impl_->colormap;
	swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | PointerMotionMask |
	                 StructureNotifyMask | FocusChangeMask;

	impl_->window = XCreateWindow(
		impl_->display, root, 0, 0,
		static_cast<unsigned int>(config.width),
		static_cast<unsigned int>(config.height),
		0, vi->depth, InputOutput, vi->visual,
		CWColormap | CWEventMask, &swa);
	XFree(vi);

	if (!impl_->window) {
		if (out_error) *out_error = "X11: XCreateWindow failed";
		Destroy();
		return false;
	}

	XStoreName(impl_->display, impl_->window, config.title.c_str());
	impl_->wm_delete_window = XInternAtom(impl_->display, "WM_DELETE_WINDOW", False);
	XSetWMProtocols(impl_->display, impl_->window, &impl_->wm_delete_window, 1);

	if (!config.resizable) {
		XSizeHints hints{};
		hints.flags = PMinSize | PMaxSize;
		hints.min_width = hints.max_width = config.width;
		hints.min_height = hints.max_height = config.height;
		XSetWMNormalHints(impl_->display, impl_->window, &hints);
	}

	XMapWindow(impl_->display, impl_->window);

	auto glXCreateContextAttribsARB = reinterpret_cast<GlxCreateContextAttribsArbFn>(
		glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
	if (glXCreateContextAttribsARB) {
		const int ctx_attribs[] = {
			kGlxContextMajorVersionArb, config.gl_major,
			kGlxContextMinorVersionArb, config.gl_minor,
			kGlxContextProfileMaskArb, kGlxContextCoreProfileBitArb,
			None
		};
		impl_->context = glXCreateContextAttribsARB(impl_->display, best_fbc, nullptr, True, ctx_attribs);
	}
	if (!impl_->context) {
		impl_->context = glXCreateNewContext(impl_->display, best_fbc, GLX_RGBA_TYPE, nullptr, True);
	}
	if (!impl_->context || !glXMakeCurrent(impl_->display, impl_->window, impl_->context)) {
		if (out_error) *out_error = "GLX: failed to create/activate OpenGL 4.3 context";
		DG4_LOG_ERROR("GLX", "Failed to create or activate OpenGL context");
		Destroy();
		return false;
	}
	DG4_LOG_INFO("X11", "Window & GLX OpenGL context ready");
	return true;
}

void PlatformWindow::Destroy() {
	if (!impl_) return;
	if (impl_->display) {
		if (impl_->context) {
			glXMakeCurrent(impl_->display, None, nullptr);
			glXDestroyContext(impl_->display, impl_->context);
			impl_->context = nullptr;
		}
		if (impl_->window) {
			XDestroyWindow(impl_->display, impl_->window);
			impl_->window = 0;
		}
		if (impl_->colormap) {
			XFreeColormap(impl_->display, impl_->colormap);
			impl_->colormap = 0;
		}
		XCloseDisplay(impl_->display);
		impl_->display = nullptr;
	}
}

void PlatformWindow::PollEvents() {
	impl_->input.BeginFrame();
	if (!impl_->display) return;
	while (XPending(impl_->display) > 0) {
		XEvent ev{};
		XNextEvent(impl_->display, &ev);
		switch (ev.type) {
		case ClientMessage:
			if (static_cast<Atom>(ev.xclient.data.l[0]) == impl_->wm_delete_window) {
				impl_->should_close = true;
			}
			break;
		case ConfigureNotify:
			if (ev.xconfigure.width > 0 && ev.xconfigure.height > 0 &&
			    (ev.xconfigure.width != impl_->width || ev.xconfigure.height != impl_->height)) {
				impl_->width = ev.xconfigure.width;
				impl_->height = ev.xconfigure.height;
				impl_->resized = true;
			}
			break;
		case KeyPress: {
			const KeySym ks = XLookupKeysym(&ev.xkey, 0);
			impl_->input.SetKey(TranslateX11KeySym(ks), true);
			break;
		}
		case KeyRelease: {
			// Ignore synthetic X11 key-repeat release events immediately followed by matching press
			if (XEventsQueued(impl_->display, QueuedAfterReading) > 0) {
				XEvent next{};
				XPeekEvent(impl_->display, &next);
				if (next.type == KeyPress && next.xkey.time == ev.xkey.time &&
				    next.xkey.keycode == ev.xkey.keycode) {
					break;
				}
			}
			const KeySym ks = XLookupKeysym(&ev.xkey, 0);
			impl_->input.SetKey(TranslateX11KeySym(ks), false);
			break;
		}
		case FocusOut:
			impl_->input.ClearKeys();
			break;
		case MotionNotify:
			impl_->input.SetCursorPos(Vec2d(ev.xmotion.x, ev.xmotion.y));
			break;
		default:
			break;
		}
	}
}

void PlatformWindow::SwapBuffers() {
	if (impl_->display && impl_->window) {
		glXSwapBuffers(impl_->display, impl_->window);
	}
}

bool PlatformWindow::IsOpen() const { return impl_->window != 0; }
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
	if (impl_->display && impl_->window) {
		XStoreName(impl_->display, impl_->window, title.c_str());
	}
}

} // namespace dg4

#endif // __linux__
