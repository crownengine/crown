/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"

#if CROWN_PLATFORM_LINUX
#include "core/command_line.h"
#include "core/containers/array.inl"
#include "core/debug/callstack.h"
#include "core/guid.h"
#include "core/memory/globals.h"
#include "core/memory/memory.inl"
#include "core/option.inl"
#include "core/os.h"
#include "core/process.h"
#include "core/profiler.h"
#include "core/strings/string.inl"
#include "core/thread/scoped_mutex.inl"
#include "core/thread/spsc_queue.inl"
#include "core/thread/task_manager.h"
#include "core/thread/thread.h"
#include "core/unit_tests.h"
#include "device/device.h"
#include "device/device_event_queue.inl"
#include "device/display.h"
#include "device/splash.h"
#include "device/window.h"
#include "resource/data_compiler.h"
#include <fcntl.h>  // O_RDONLY, ...
#include <stdlib.h>
#include <string.h> // memset
#include <unistd.h> // close
#include <X11/cursorfont.h>
#include <X11/extensions/Xrandr.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <sys/mman.h> // mmap
#include <linux/input-event-codes.h>
#define STB_SPRINTF_IMPLEMENTATION
#define STB_SPRINTF_NOUNALIGNED
#include <stb_sprintf.h>
#include <signal.h>
#include <errno.h>
#include <stdio.h>

#ifndef KEY_BREAK
#define KEY_BREAK 0x19b
#endif

struct wl_display;
struct wl_proxy;
struct wl_interface;
struct wl_shm;
struct wl_buffer;
struct wl_cursor_theme;
struct wl_cursor;
struct wl_cursor_image;

#define WAYLAND_IMPORT()                                                                                                                                   \
	DL_IMPORT_FUNC(wl_display_connect,          struct wl_display *, (const char *));                                                                      \
	DL_IMPORT_FUNC(wl_display_disconnect,       void,                (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_display_dispatch,         int,                 (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_display_roundtrip,        int,                 (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_proxy_add_listener,       int,                 (struct wl_proxy *, void (**)(void), void *));                                        \
	DL_IMPORT_FUNC(wl_proxy_destroy,            void,                (struct wl_proxy *));                                                                 \
	DL_IMPORT_FUNC(wl_proxy_get_version,        uint32_t,            (struct wl_proxy *));                                                                 \
	DL_IMPORT_FUNC(wl_proxy_marshal_flags,      struct wl_proxy *,   (struct wl_proxy *, uint32_t, const struct wl_interface *, uint32_t, uint32_t, ...)); \
	DL_IMPORT_FUNC(wl_display_dispatch_pending, int,                 (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_display_get_fd,           int,                 (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_display_read_events,      int,                 (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_display_prepare_read,     int,                 (struct wl_display *));                                                               \
	DL_IMPORT_FUNC(wl_display_flush,            int,                 (struct wl_display *));

#define DL_IMPORT_FUNC(func_name, return_type, params) \
	typedef return_type (*PROTO_ ## func_name)params;  \
	extern PROTO_ ## func_name crown_ ## func_name

extern "C"
{
WAYLAND_IMPORT();
}

#undef DL_IMPORT_FUNC

#define wl_display_connect (*crown_wl_display_connect)
#define wl_display_disconnect (*crown_wl_display_disconnect)
#define wl_display_dispatch (*crown_wl_display_dispatch)
#define wl_display_roundtrip (*crown_wl_display_roundtrip)
#define wl_proxy_add_listener (*crown_wl_proxy_add_listener)
#define wl_proxy_destroy (*crown_wl_proxy_destroy)
#define wl_proxy_get_version (*crown_wl_proxy_get_version)
#define wl_proxy_marshal_flags (*crown_wl_proxy_marshal_flags)
#define wl_display_dispatch_pending (*crown_wl_display_dispatch_pending)
#define wl_display_get_fd (*crown_wl_display_get_fd)
#define wl_display_read_events (*crown_wl_display_read_events)
#define wl_display_prepare_read (*crown_wl_display_prepare_read)
#define wl_display_flush (*crown_wl_display_flush)

#include "wayland/wayland-client-protocol.h"
#if CROWN_COMPILER_GCC || CROWN_COMPILER_CLANG
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#endif
#include "wayland/wayland-client-protocol.c"
#include "wayland/xdg-shell-client-protocol.h"
#include "wayland/xdg-shell-client-protocol.c"
#include "wayland/relative-pointer-unstable-v1-client-protocol.h"
#include "wayland/relative-pointer-unstable-v1-client-protocol.c"
#include "wayland/pointer-constraints-unstable-v1-client-protocol.h"
#include "wayland/pointer-constraints-unstable-v1-client-protocol.c"
#if CROWN_COMPILER_GCC || CROWN_COMPILER_CLANG
#pragma GCC diagnostic pop
#endif

#include <libdecor-0/libdecor.h>

namespace crown
{
struct wl_cursor_image
{
	uint32_t width;
	uint32_t height;
	uint32_t hotspot_x;
	uint32_t hotspot_y;
	uint32_t delay;
};

struct wl_cursor
{
	unsigned int image_count;
	struct wl_cursor_image **images;
	const char *name;
};

static KeyboardButton::Enum evdev_translate_key(uint32_t key)
{
	switch (key) {
	case KEY_BACKSPACE:  return KeyboardButton::BACKSPACE;
	case KEY_TAB:        return KeyboardButton::TAB;
	case KEY_SPACE:      return KeyboardButton::SPACE;
	case KEY_ESC:        return KeyboardButton::ESCAPE;
	case KEY_ENTER:      return KeyboardButton::ENTER;
	case KEY_F1:         return KeyboardButton::F1;
	case KEY_F2:         return KeyboardButton::F2;
	case KEY_F3:         return KeyboardButton::F3;
	case KEY_F4:         return KeyboardButton::F4;
	case KEY_F5:         return KeyboardButton::F5;
	case KEY_F6:         return KeyboardButton::F6;
	case KEY_F7:         return KeyboardButton::F7;
	case KEY_F8:         return KeyboardButton::F8;
	case KEY_F9:         return KeyboardButton::F9;
	case KEY_F10:        return KeyboardButton::F10;
	case KEY_F11:        return KeyboardButton::F11;
	case KEY_F12:        return KeyboardButton::F12;
	case KEY_HOME:       return KeyboardButton::HOME;
	case KEY_LEFT:       return KeyboardButton::LEFT;
	case KEY_UP:         return KeyboardButton::UP;
	case KEY_RIGHT:      return KeyboardButton::RIGHT;
	case KEY_DOWN:       return KeyboardButton::DOWN;
	case KEY_PAGEUP:     return KeyboardButton::PAGE_UP;
	case KEY_PAGEDOWN:   return KeyboardButton::PAGE_DOWN;
	case KEY_INSERT:     return KeyboardButton::INS;
	case KEY_DELETE:     return KeyboardButton::DEL;
	case KEY_END:        return KeyboardButton::END;
	case KEY_SYSRQ:      return KeyboardButton::PRINT_SCREEN;
	case KEY_SCROLLLOCK: return KeyboardButton::SCROLL_LOCK;
	case KEY_PAUSE:      return KeyboardButton::BREAK;
	case KEY_BREAK:      return KeyboardButton::BREAK;
	case KEY_LEFTSHIFT:  return KeyboardButton::SHIFT_LEFT;
	case KEY_RIGHTSHIFT: return KeyboardButton::SHIFT_RIGHT;
	case KEY_LEFTCTRL:   return KeyboardButton::CTRL_LEFT;
	case KEY_RIGHTCTRL:  return KeyboardButton::CTRL_RIGHT;
	case KEY_CAPSLOCK:   return KeyboardButton::CAPS_LOCK;
	case KEY_LEFTALT:    return KeyboardButton::ALT_LEFT;
	case KEY_RIGHTALT:   return KeyboardButton::ALT_RIGHT;
	case KEY_LEFTMETA:   return KeyboardButton::SUPER_LEFT;
	case KEY_RIGHTMETA:  return KeyboardButton::SUPER_RIGHT;
	case KEY_NUMLOCK:    return KeyboardButton::NUM_LOCK;
	case KEY_KPENTER:    return KeyboardButton::NUMPAD_ENTER;
	case KEY_KPDOT:      return KeyboardButton::NUMPAD_DELETE;
	case KEY_KPASTERISK: return KeyboardButton::NUMPAD_MULTIPLY;
	case KEY_KPPLUS:     return KeyboardButton::NUMPAD_ADD;
	case KEY_KPMINUS:    return KeyboardButton::NUMPAD_SUBTRACT;
	case KEY_KPSLASH:    return KeyboardButton::NUMPAD_DIVIDE;
	case KEY_KP0:        return KeyboardButton::NUMPAD_0;
	case KEY_KP1:        return KeyboardButton::NUMPAD_1;
	case KEY_KP2:        return KeyboardButton::NUMPAD_2;
	case KEY_KP3:        return KeyboardButton::NUMPAD_3;
	case KEY_KP4:        return KeyboardButton::NUMPAD_4;
	case KEY_KP5:        return KeyboardButton::NUMPAD_5;
	case KEY_KP6:        return KeyboardButton::NUMPAD_6;
	case KEY_KP7:        return KeyboardButton::NUMPAD_7;
	case KEY_KP8:        return KeyboardButton::NUMPAD_8;
	case KEY_KP9:        return KeyboardButton::NUMPAD_9;
	case KEY_0:          return KeyboardButton::NUMBER_0;
	case KEY_1:          return KeyboardButton::NUMBER_1;
	case KEY_2:          return KeyboardButton::NUMBER_2;
	case KEY_3:          return KeyboardButton::NUMBER_3;
	case KEY_4:          return KeyboardButton::NUMBER_4;
	case KEY_5:          return KeyboardButton::NUMBER_5;
	case KEY_6:          return KeyboardButton::NUMBER_6;
	case KEY_7:          return KeyboardButton::NUMBER_7;
	case KEY_8:          return KeyboardButton::NUMBER_8;
	case KEY_9:          return KeyboardButton::NUMBER_9;
	case KEY_A:          return KeyboardButton::A;
	case KEY_B:          return KeyboardButton::B;
	case KEY_C:          return KeyboardButton::C;
	case KEY_D:          return KeyboardButton::D;
	case KEY_E:          return KeyboardButton::E;
	case KEY_F:          return KeyboardButton::F;
	case KEY_G:          return KeyboardButton::G;
	case KEY_H:          return KeyboardButton::H;
	case KEY_I:          return KeyboardButton::I;
	case KEY_J:          return KeyboardButton::J;
	case KEY_K:          return KeyboardButton::K;
	case KEY_L:          return KeyboardButton::L;
	case KEY_M:          return KeyboardButton::M;
	case KEY_N:          return KeyboardButton::N;
	case KEY_O:          return KeyboardButton::O;
	case KEY_P:          return KeyboardButton::P;
	case KEY_Q:          return KeyboardButton::Q;
	case KEY_R:          return KeyboardButton::R;
	case KEY_S:          return KeyboardButton::S;
	case KEY_T:          return KeyboardButton::T;
	case KEY_U:          return KeyboardButton::U;
	case KEY_V:          return KeyboardButton::V;
	case KEY_W:          return KeyboardButton::W;
	case KEY_X:          return KeyboardButton::X;
	case KEY_Y:          return KeyboardButton::Y;
	case KEY_Z:          return KeyboardButton::Z;
	case KEY_GRAVE:      return KeyboardButton::BACKTICK;
	case KEY_MINUS:      return KeyboardButton::MINUS;
	case KEY_EQUAL:      return KeyboardButton::EQUAL;
	case KEY_LEFTBRACE:  return KeyboardButton::OPEN_BRACKET;
	case KEY_RIGHTBRACE: return KeyboardButton::CLOSE_BRACKET;
	case KEY_BACKSLASH:  return KeyboardButton::BACKSLASH;
	case KEY_SEMICOLON:  return KeyboardButton::SEMICOLON;
	case KEY_APOSTROPHE: return KeyboardButton::QUOTE;
	case KEY_COMMA:      return KeyboardButton::COMMA;
	case KEY_DOT:        return KeyboardButton::PERIOD;
	case KEY_SLASH:      return KeyboardButton::SLASH;
	default:             return KeyboardButton::COUNT;
	}
}

#define JS_EVENT_BUTTON 0x01 /* button pressed/released */
#define JS_EVENT_AXIS   0x02 /* joystick moved */
#define JS_EVENT_INIT   0x80 /* initial state of device */

static u8 s_button[] =
{
	JoypadButton::A,
	JoypadButton::B,
	JoypadButton::X,
	JoypadButton::Y,
	JoypadButton::SHOULDER_LEFT,
	JoypadButton::SHOULDER_RIGHT,
	JoypadButton::BACK,
	JoypadButton::START,
	JoypadButton::GUIDE,
	JoypadButton::THUMB_LEFT,
	JoypadButton::THUMB_RIGHT,
	JoypadButton::UP,
	JoypadButton::DOWN,
	JoypadButton::LEFT,
	JoypadButton::RIGHT
};

static const unsigned int s_cursor_shape[MouseCursor::COUNT] =
{
	XC_top_left_arrow,
	XC_hand2,
	XC_xterm,
	XC_top_left_corner,
	XC_top_right_corner,
	XC_bottom_left_corner,
	XC_bottom_right_corner,
	XC_sb_h_double_arrow,
	XC_sb_v_double_arrow,
	XC_watch
};

struct JoypadEvent
{
	u32 time;  /* event timestamp in milliseconds */
	s16 value; /* value */
	u8 type;   /* event type */
	u8 number; /* axis/button number */
};

struct Joypad
{
	struct AxisData
	{
		s16 left[3];
		s16 right[3];
	};

	DeviceEventQueue *_queue;
	int _fd[CROWN_MAX_JOYPADS];
	AxisData _axis[CROWN_MAX_JOYPADS];

	explicit Joypad(DeviceEventQueue &queue)
		: _queue(&queue)
	{
		memset(&_fd, 0, sizeof(_fd));
		memset(&_axis, 0, sizeof(_axis));
	}

	void open()
	{
		char jspath[] = "/dev/input/jsX";
		char *num = strchr(jspath, 'X');

		for (u32 ii = 0; ii < CROWN_MAX_JOYPADS; ++ii) {
			*num = '0' + ii;
			_fd[ii] = ::open(jspath, O_RDONLY);
			_queue->push_status_event(InputDeviceType::JOYPAD, ii, _fd[ii] >= 0);
		}
	}

	void close()
	{
		for (u32 ii = 0; ii < CROWN_MAX_JOYPADS; ++ii) {
			if (_fd[ii] != -1) {
				::close(_fd[ii]);
				_fd[ii] = -1;
				_queue->push_status_event(InputDeviceType::JOYPAD, ii, false);
			}
		}
	}

	void process_events(u32 joypad_id, const JoypadEvent *events, u32 num_events)
	{
		for (u32 ii = 0; ii < num_events; ++ii) {
			const JoypadEvent ev = events[ii];

			// Skip JS_EVENT_INIT events as they seem to be
			// unreliable and we really do not care about them
			// anyway.
			if ((ev.type & JS_EVENT_INIT) != 0)
				continue;

			switch (ev.type & ~JS_EVENT_INIT) {
			case JS_EVENT_AXIS: {
				// Indices into axis.left/right respectively.
				const u8 axis_idx[] = { 0, 1, 2, 0, 1, 2 };
				const u8 axis_map[] =
				{
					JoypadAxis::LEFT,
					JoypadAxis::LEFT,
					JoypadAxis::TRIGGER_LEFT,
					JoypadAxis::RIGHT,
					JoypadAxis::RIGHT,
					JoypadAxis::TRIGGER_RIGHT
				};

				if (ev.number < countof(axis_map)) {
					// Remap triggers to [0, INT16_MAX].
					s16 value = ev.value;
					if (ev.number == 2 || ev.number == 5)
						value = (ev.value + INT16_MAX) >> 1;

					s16 *values = ev.number > 2 ? _axis[joypad_id].right : _axis[joypad_id].left;
					values[axis_idx[ev.number]] = value;

					if (ev.number == 2 || ev.number == 5) {
						_queue->push_axis_event(InputDeviceType::JOYPAD
							, joypad_id
							, axis_map[ev.number]
							, 0
							, 0
							, values[2]
							);
					} else {
						_queue->push_axis_event(InputDeviceType::JOYPAD
							, joypad_id
							, axis_map[ev.number]
							, values[0]
							, -values[1]
							, 0
							);
					}
				} else if (ev.number == 6) { // DPAD X axis.
					_queue->push_button_event(InputDeviceType::JOYPAD
						, joypad_id
						, JoypadButton::LEFT
						, ev.value < 0
						);
					_queue->push_button_event(InputDeviceType::JOYPAD
						, joypad_id
						, JoypadButton::RIGHT
						, ev.value > 0
						);
				} else if (ev.number == 7) { // DPAD Y axis.
					_queue->push_button_event(InputDeviceType::JOYPAD
						, joypad_id
						, JoypadButton::UP
						, ev.value < 0
						);
					_queue->push_button_event(InputDeviceType::JOYPAD
						, joypad_id
						, JoypadButton::DOWN
						, ev.value > 0
						);
				}
				break;
			}

			case JS_EVENT_BUTTON:
				if (ev.number < countof(s_button)) {
					_queue->push_button_event(InputDeviceType::JOYPAD
						, joypad_id
						, s_button[ev.number]
						, ev.value == 1
						);
				}
				break;

			default:
				break;
			}
		}
	}

	int set_fds(fd_set *fdset, int max_fd)
	{
		for (int i = 0; i < CROWN_MAX_JOYPADS; ++i) {
			if (_fd[i] != -1) {
				FD_SET(_fd[i], fdset);
				max_fd = max(max_fd, _fd[i]);
			}
		}

		return max_fd;
	}

	void update(fd_set *fdset)
	{
		for (u8 ii = 0; ii < CROWN_MAX_JOYPADS; ++ii) {
			if (_fd[ii] == -1 || !FD_ISSET(_fd[ii], fdset))
				continue;

			// Read all events.
			JoypadEvent events[64];
			ssize_t num_bytes = read(_fd[ii], &events, sizeof(events));

			if (num_bytes > 0) {
				process_events(ii, events, num_bytes/ssize_t(sizeof(events[0])));
			} else {
				::close(_fd[ii]);
				_fd[ii] = -1;
				_queue->push_status_event(InputDeviceType::JOYPAD, ii, false);
			}
		}
	}
};

static std::atomic<bool> s_exit;
static int exit_pipe[2];
static bool push_event(const OsEvent &ev);

#define X11_IMPORT()                                                                                                                                                                                          \
	DL_IMPORT_FUNC(XCloseDisplay,              int,         (::Display *));                                                                                                                                   \
	DL_IMPORT_FUNC(XCloseIM,                   Status,      (XIM));                                                                                                                                           \
	DL_IMPORT_FUNC(XCreateBitmapFromData,      Pixmap,      (::Display *, Drawable, _Xconst char *, unsigned int, unsigned int));                                                                             \
	DL_IMPORT_FUNC(XCreateFontCursor,          Cursor,      (::Display *, unsigned int));                                                                                                                     \
	DL_IMPORT_FUNC(XCreateIC,                  XIC,         (XIM, ...));                                                                                                                                      \
	DL_IMPORT_FUNC(XCreatePixmapCursor,        Cursor,      (::Display *, Pixmap, Pixmap, XColor *, XColor *, unsigned int, unsigned int));                                                                   \
	DL_IMPORT_FUNC(XCreateWindow,              ::Window,    (::Display *, ::Window, int, int, unsigned int, unsigned int, unsigned int, int, unsigned int, Visual *, unsigned long, XSetWindowAttributes *)); \
	DL_IMPORT_FUNC(XDefineCursor,              int,         (::Display *, ::Window, Cursor));                                                                                                                 \
	DL_IMPORT_FUNC(XDestroyIC,                 void,        (XIC));                                                                                                                                           \
	DL_IMPORT_FUNC(XDestroyWindow,             int,         (::Display *, ::Window));                                                                                                                         \
	DL_IMPORT_FUNC(XEventsQueued,              int,         (::Display *, int));                                                                                                                              \
	DL_IMPORT_FUNC(XFetchName,                 int,         (::Display *, ::Window, char **));                                                                                                                \
	DL_IMPORT_FUNC(XFlush,                     int,         (::Display *));                                                                                                                                   \
	DL_IMPORT_FUNC(XFree,                      int,         (void *));                                                                                                                                        \
	DL_IMPORT_FUNC(XFreeCursor,                int,         (::Display *, Cursor));                                                                                                                           \
	DL_IMPORT_FUNC(XFreePixmap,                int,         (::Display *, Pixmap));                                                                                                                           \
	DL_IMPORT_FUNC(XGetWindowAttributes,       Status,      (::Display *, ::Window, XWindowAttributes *));                                                                                                    \
	DL_IMPORT_FUNC(XGetWindowProperty,         int,         (::Display *, ::Window, Atom, long, long, Bool, Atom, Atom *, int *, unsigned long *, unsigned long *, unsigned char **));                        \
	DL_IMPORT_FUNC(XGrabPointer,               int,         (::Display *, ::Window, Bool, unsigned int, int, int, ::Window, Cursor, Time));                                                                   \
	DL_IMPORT_FUNC(XIconifyWindow,             Status,      (::Display *, ::Window, int));                                                                                                                    \
	DL_IMPORT_FUNC(XInitThreads,               Status,      (void));                                                                                                                                          \
	DL_IMPORT_FUNC(XInternAtom,                Atom,        (::Display *, _Xconst char *, Bool));                                                                                                             \
	DL_IMPORT_FUNC(XMapRaised,                 int,         (::Display *, ::Window));                                                                                                                         \
	DL_IMPORT_FUNC(XMoveWindow,                int,         (::Display *, ::Window, int, int));                                                                                                               \
	DL_IMPORT_FUNC(XNextEvent,                 int,         (::Display *, XEvent *));                                                                                                                         \
	DL_IMPORT_FUNC(XOpenDisplay,               ::Display *, (_Xconst char *));                                                                                                                                \
	DL_IMPORT_FUNC(XOpenIM,                    XIM,         (::Display *, struct _XrmHashBucketRec *, char *, char *));                                                                                       \
	DL_IMPORT_FUNC(XQueryExtension,            Bool,        (::Display *, char *, int *, int *, int *));                                                                                                      \
	DL_IMPORT_FUNC(XQueryTree,                 Status,      (::Display *, ::Window, ::Window *, ::Window *, ::Window **, unsigned int *));                                                                    \
	DL_IMPORT_FUNC(XRefreshKeyboardMapping,    int,         (XMappingEvent *));                                                                                                                               \
	DL_IMPORT_FUNC(XResizeWindow,              int,         (::Display *, ::Window, unsigned int, unsigned int));                                                                                             \
	DL_IMPORT_FUNC(XSelectInput,               int,         (::Display *, ::Window, long));                                                                                                                   \
	DL_IMPORT_FUNC(XSendEvent,                 Status,      (::Display *, ::Window, Bool, long, XEvent *));                                                                                                   \
	DL_IMPORT_FUNC(XSetWMProtocols,            Status,      (::Display *, ::Window, Atom *, int));                                                                                                            \
	DL_IMPORT_FUNC(XStoreName,                 int,         (::Display *, ::Window, _Xconst char *));                                                                                                         \
	DL_IMPORT_FUNC(XUngrabPointer,             int,         (::Display *, Time));                                                                                                                             \
	DL_IMPORT_FUNC(XUnmapWindow,               int,         (::Display *, ::Window));                                                                                                                         \
	DL_IMPORT_FUNC(XWarpPointer,               int,         (::Display *, ::Window, ::Window, int, int, unsigned int, unsigned int, int, int));                                                               \
	DL_IMPORT_FUNC(XClearArea,                 int,         (::Display *, ::Window, int, int, unsigned int, unsigned int, Bool));                                                                             \
	DL_IMPORT_FUNC(XCreateGC,                  GC,          (::Display *, Drawable, unsigned long, XGCValues *));                                                                                             \
	DL_IMPORT_FUNC(XInitImage,                 Status,      (XImage *));                                                                                                                                      \
	DL_IMPORT_FUNC(XCreatePixmap,              Pixmap,      (::Display *, Drawable, unsigned int, unsigned int, unsigned int));                                                                               \
	DL_IMPORT_FUNC(XFillRectangle,             int,         (::Display *, Drawable, GC, int, int, unsigned int, unsigned int));                                                                               \
	DL_IMPORT_FUNC(XFreeGC,                    int,         (::Display *, GC));                                                                                                                               \
	DL_IMPORT_FUNC(XPutImage,                  int,         (::Display *, Drawable, GC, XImage *, int, int, int, int, unsigned int, unsigned int));                                                           \
	DL_IMPORT_FUNC(XSetWindowBackgroundPixmap, int,         (::Display *, ::Window, Pixmap));                                                                                                                 \
	DL_IMPORT_FUNC(XkbSetDetectableAutoRepeat, Bool,        (::Display *, Bool, Bool *));                                                                                                                     \
	DL_IMPORT_FUNC(Xutf8LookupString,          int,         (XIC, XKeyPressedEvent *, char *, int, KeySym *, Status *))

#define DL_IMPORT_FUNC(func_name, return_type, params) \
	typedef return_type (*PROTO_ ## func_name)params;  \
	static PROTO_ ## func_name func_name

X11_IMPORT();

#undef DL_IMPORT_FUNC

#define XRR_IMPORT()                                                                                                 \
	DL_IMPORT_FUNC(XRRConfigCurrentConfiguration, SizeID,                   (XRRScreenConfiguration *, Rotation *)); \
	DL_IMPORT_FUNC(XRRConfigSizes,                XRRScreenSize *,          (XRRScreenConfiguration *, int *));      \
	DL_IMPORT_FUNC(XRRFreeScreenConfigInfo,       void,                     (XRRScreenConfiguration *));             \
	DL_IMPORT_FUNC(XRRGetScreenInfo,              XRRScreenConfiguration *, (::Display *, ::Window));                \
	DL_IMPORT_FUNC(XRRSetScreenConfig,            Status,                   (::Display *, XRRScreenConfiguration *, Drawable, int, Rotation, Time))

#define DL_IMPORT_FUNC(func_name, return_type, params) \
	typedef return_type (*PROTO_ ## func_name)params;  \
	static PROTO_ ## func_name func_name

XRR_IMPORT();

#undef DL_IMPORT_FUNC

#define XKBCOMMON_IMPORT()                                                                                                                                                                                  \
	DL_IMPORT_FUNC(xkb_context_new,            struct xkb_context *, (enum xkb_context_flags));                                                                                                             \
	DL_IMPORT_FUNC(xkb_context_unref,          void,                 (struct xkb_context *));                                                                                                               \
	DL_IMPORT_FUNC(xkb_keymap_new_from_string, struct xkb_keymap *,  (struct xkb_context *, const char *, enum xkb_keymap_format, enum xkb_keymap_compile_flags));                                          \
	DL_IMPORT_FUNC(xkb_keymap_unref,           void,                 (struct xkb_keymap *));                                                                                                                \
	DL_IMPORT_FUNC(xkb_state_key_get_one_sym,  xkb_keysym_t,         (struct xkb_state *, xkb_keycode_t));                                                                                                  \
	DL_IMPORT_FUNC(xkb_state_key_get_utf8,     int,                  (struct xkb_state *, xkb_keycode_t, char *, size_t));                                                                                  \
	DL_IMPORT_FUNC(xkb_state_update_mask,      enum xkb_state_component, (struct xkb_state *, xkb_mod_mask_t, xkb_mod_mask_t, xkb_mod_mask_t, xkb_layout_index_t, xkb_layout_index_t, xkb_layout_index_t)); \
	DL_IMPORT_FUNC(xkb_state_new,              struct xkb_state *,   (struct xkb_keymap *));                                                                                                                \
	DL_IMPORT_FUNC(xkb_state_unref,            void,                 (struct xkb_state *));                                                                                                                 \

#define DL_IMPORT_FUNC(func_name, return_type, params) \
	typedef return_type (*PROTO_ ## func_name)params;  \
	static PROTO_ ## func_name func_name

XKBCOMMON_IMPORT();
#undef DL_IMPORT_FUNC

#define WAYLAND_CURSOR_IMPORT()                                                                                    \
	DL_IMPORT_FUNC(wl_cursor_theme_load,      struct wl_cursor_theme *, (const char *, int, struct wl_shm *));     \
	DL_IMPORT_FUNC(wl_cursor_theme_destroy,   void,                     (struct wl_cursor_theme *));               \
	DL_IMPORT_FUNC(wl_cursor_theme_get_cursor, struct wl_cursor *,      (struct wl_cursor_theme *, const char *)); \
	DL_IMPORT_FUNC(wl_cursor_image_get_buffer, struct wl_buffer *,      (struct wl_cursor_image *))

#define DECOR_IMPORT()                                                                                                                         \
	DL_IMPORT_FUNC(libdecor_unref,                          void,             (libdecor *));                                                   \
	DL_IMPORT_FUNC(libdecor_new,                            libdecor *,       (wl_display *, libdecor_interface *));                           \
	DL_IMPORT_FUNC(libdecor_get_fd,                         int,              (libdecor *));                                                   \
	DL_IMPORT_FUNC(libdecor_dispatch,                       int,              (libdecor *, int));                                              \
	DL_IMPORT_FUNC(libdecor_decorate,                       libdecor_frame *, (libdecor *, wl_surface *, libdecor_frame_interface *, void *)); \
	DL_IMPORT_FUNC(libdecor_frame_is_floating,              bool,             (libdecor_frame *));                                             \
	DL_IMPORT_FUNC(libdecor_frame_close,                    void,             (libdecor_frame *));                                             \
	DL_IMPORT_FUNC(libdecor_frame_map,                      void,             (libdecor_frame *));                                             \
	DL_IMPORT_FUNC(libdecor_frame_set_app_id,               void,             (libdecor_frame *, const char *));                               \
	DL_IMPORT_FUNC(libdecor_frame_set_title,                void,             (libdecor_frame *, const char *));                               \
	DL_IMPORT_FUNC(libdecor_frame_set_fullscreen,           void,             (libdecor_frame *, wl_output *));                                \
	DL_IMPORT_FUNC(libdecor_frame_unset_fullscreen,         void,             (libdecor_frame *));                                             \
	DL_IMPORT_FUNC(libdecor_frame_get_xdg_surface,          xdg_surface *,    (libdecor_frame *));                                             \
	DL_IMPORT_FUNC(libdecor_frame_get_xdg_toplevel,         xdg_toplevel *,   (libdecor_frame *));                                             \
	DL_IMPORT_FUNC(libdecor_state_new,                      libdecor_state *, (int, int ));                                                    \
	DL_IMPORT_FUNC(libdecor_state_free,                     void,             (libdecor_state *));                                             \
	DL_IMPORT_FUNC(libdecor_configuration_get_content_size, bool,             (libdecor_configuration *, libdecor_frame *, int *, int *));     \
	DL_IMPORT_FUNC(libdecor_configuration_get_window_state, bool,             (libdecor_configuration *, libdecor_window_state *));            \
	DL_IMPORT_FUNC(libdecor_frame_commit,                   void,             (libdecor_frame *, libdecor_state *, libdecor_configuration *));

#define DL_IMPORT_FUNC(func_name, return_type, params) \
	typedef return_type (*PROTO_ ## func_name)params;  \
	static PROTO_ ## func_name func_name

WAYLAND_CURSOR_IMPORT();
DECOR_IMPORT();
#undef DL_IMPORT_FUNC

static void registry_handle_global(void *data, wl_registry *registry, uint name, const char *iface, uint ver);
static void registry_handle_global_remove(void *user_data, struct wl_registry *registry, uint32_t name);

static const wl_registry_listener _wl_registry_listener =
{
	registry_handle_global,
	registry_handle_global_remove
};

static void surface_handle_enter(void *user_data, struct wl_surface *surface, struct wl_output *output);
static void surface_handle_leave(void *user_data, struct wl_surface *surface, struct wl_output *output);

static const struct wl_surface_listener surface_listener =
{
	surface_handle_enter,
	surface_handle_leave,
	NULL,
	NULL
};

static void xdg_toplevel_handle_configure(void *user_data, struct xdg_toplevel *toplevel, int32_t width, int32_t height, wl_array *states);
static void xdg_toplevel_handle_close(void *user_data, struct xdg_toplevel *toplevel);

static const struct xdg_toplevel_listener toplevel_listener =
{
	xdg_toplevel_handle_configure,
	xdg_toplevel_handle_close,
	NULL,
	NULL
};

static void xdg_surface_handle_configure(void *user_data, struct xdg_surface *surface, uint32_t serial);

static const xdg_surface_listener xdg_surface_listener =
{
	xdg_surface_handle_configure,
};

struct System
{
	/// Returns the connection file descriptor or < 0 on error.
	virtual int init() = 0;

	///
	virtual void shutdown() = 0;

	/// Call when events are pending on the connection.
	virtual void handle_events(fd_set *fdset) = 0;

	///
	virtual int set_fds(fd_set *fdset, int max_fd) = 0;
};

struct SplashWayland
{
	Mutex mutex;
	wl_display *display;
	wl_shm *shm;
	wl_surface *parent;
	wl_surface *surface;
	wl_subsurface *subsurface;
	u32 width;
	u32 height;
	f32 progress;

	SplashWayland()
		: display(NULL)
		, shm(NULL)
		, parent(NULL)
		, surface(NULL)
		, subsurface(NULL)
		, width(0)
		, height(0)
		, progress(0.0f)
	{
	}

	void open(wl_display *d, wl_compositor *compositor, wl_subcompositor *subcompositor, wl_shm *s, wl_surface *p)
	{
		ScopedMutex sm(mutex);

		if (s == NULL || subcompositor == NULL)
			return;

		display = d;
		shm = s;
		parent = p;
		surface = wl_compositor_create_surface(compositor);
		subsurface = wl_subcompositor_get_subsurface(subcompositor, surface, parent);
		wl_subsurface_set_desync(subsurface);

		wl_region *input = wl_compositor_create_region(compositor);

		wl_surface_set_input_region(surface, input);
		wl_region_destroy(input);
	}

	void update_progress(f32 value)
	{
		ScopedMutex sm(mutex);

		progress = value;
		redraw();
	}

	void resize(u32 w, u32 h)
	{
		ScopedMutex sm(mutex);

		if (width == w && height == h)
			return;

		width = w;
		height = h;
		redraw();
	}

	static void buffer_release(void *user_data, wl_buffer *buffer)
	{
		CE_UNUSED(user_data);

		wl_buffer_destroy(buffer);
	}

	void redraw()
	{
		const size_t image_size = size_t(width)*height*4;
		const size_t size = image_size + 4;

		if (surface == NULL || width == 0 || height == 0 || size > INT32_MAX)
			return;

		const int fd = memfd_create("crown-splash", MFD_CLOEXEC);

		if (fd < 0)
			return;

		if (ftruncate(fd, size) != 0) {
			::close(fd);
			return;
		}

		void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

		if (data == MAP_FAILED) {
			::close(fd);
			return;
		}

		wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);

		::close(fd);
		splash::draw((u32 *)data, width, height, progress);

		static const wl_buffer_listener listener = { buffer_release };
		wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width*4, WL_SHM_FORMAT_XRGB8888);

		wl_buffer_add_listener(buffer, &listener, NULL);
		wl_surface_attach(surface, buffer, 0, 0);
		wl_surface_damage(surface, 0, 0, width, height);
		wl_surface_commit(surface);

		if (parent != NULL) {
			// Map the parent before bgfx has supplied its first window buffer.
			wl_buffer *background = wl_shm_pool_create_buffer(pool, image_size, 1, 1, 4, WL_SHM_FORMAT_XRGB8888);

			wl_buffer_add_listener(background, &listener, NULL);
			wl_surface_attach(parent, background, 0, 0);
			wl_surface_damage(parent, 0, 0, 1, 1);
			wl_surface_commit(parent);
			parent = NULL;
		}

		wl_shm_pool_destroy(pool);
		munmap(data, size);
		wl_display_flush(display);
	}

	void close()
	{
		ScopedMutex sm(mutex);

		if (subsurface != NULL)
			wl_subsurface_destroy(subsurface);
		if (surface != NULL)
			wl_surface_destroy(surface);

		subsurface = NULL;
		surface = NULL;

		if (display != NULL)
			wl_display_flush(display);
	}
};

struct SystemWayland : public System
{
	void *wl_lib;
	void *wl_cursor_lib;
	wl_display *display;
	wl_registry *registry;
	wl_compositor *compositor;
	wl_subcompositor *subcompositor;
	wl_shm *shm;
	SplashWayland splash;
	wl_seat *seat;
	xdg_wm_base *wm_base;
	wl_keyboard *keyboard;
	wl_pointer *pointer;
	zwp_relative_pointer_manager_v1 *relative_pointer_manager;
	zwp_relative_pointer_v1 *relative_pointer;
	zwp_pointer_constraints_v1 *pointer_constraints;
	zwp_locked_pointer_v1 *locked_pointer;
	wl_surface *content_surface;
	wl_surface *cursor_surface;
	wl_cursor_theme *cursor_theme;
	uint32_t pointer_enter_serial;
	bool pointer_inside_window;
	bool pointer_inside_content;
	bool cursor_visible;
	Mutex cursor_mutex;
	std::atomic_bool fullscreen;
	std::atomic_bool focused;
	MouseCursor::Enum cursor;
	CursorMode::Enum cursor_mode;
	DeviceEventQueue *queue;
	int display_fd;
	char window_title[512];

	struct
	{
		void *lib;
		struct xkb_context *context;
		struct xkb_keymap *keymap;
		struct xkb_state *state;
	} xkb;

	struct
	{
		void *lib;
		struct libdecor *context;
		struct libdecor_interface *iface;
		int fd;
	} decor;

	explicit SystemWayland(DeviceEventQueue &event_queue)
		: wl_lib(NULL)
		, wl_cursor_lib(NULL)
		, display(NULL)
		, registry(NULL)
		, compositor(NULL)
		, subcompositor(NULL)
		, shm(NULL)
		, seat(NULL)
		, wm_base(NULL)
		, keyboard(NULL)
		, pointer(NULL)
		, relative_pointer_manager(NULL)
		, relative_pointer(NULL)
		, pointer_constraints(NULL)
		, locked_pointer(NULL)
		, content_surface(NULL)
		, cursor_surface(NULL)
		, cursor_theme(NULL)
		, pointer_enter_serial(0)
		, pointer_inside_window(false)
		, pointer_inside_content(false)
		, cursor_visible(true)
		, fullscreen(false)
		, focused(false)
		, cursor(MouseCursor::ARROW)
		, cursor_mode(CursorMode::NORMAL)
		, queue(&event_queue)
		, display_fd(-1)
	{
		memset(&xkb, 0, sizeof(xkb));
		memset(window_title, 0, sizeof(window_title));
		memset(&decor, 0, sizeof(decor));
	}

	virtual ~SystemWayland()
	{
	}

	int init() override
	{
		wl_lib = os::library_open("libwayland-client.so");
#define DL_IMPORT_FUNC(func_name, return_type, params)                                    \
	::crown_ ## func_name = (PROTO_ ## func_name)os::library_symbol(wl_lib, # func_name); \
	CE_ENSURE(func_name != NULL);
		WAYLAND_IMPORT();
#undef DL_IMPORT_FUNC
		for (u32 i = 0; i < countof(xdg_shell_types); ++i) {
			if (xdg_shell_types[i] == (void *)1)
				xdg_shell_types[i] = &wl_surface_interface;
			if (xdg_shell_types[i] == (void *)2)
				xdg_shell_types[i] = &wl_seat_interface;
			if (xdg_shell_types[i] == (void *)3)
				xdg_shell_types[i] = &wl_output_interface;
		}

		display = wl_display_connect(NULL);
		if (display == NULL) {
			os::library_close(wl_lib);
			wl_lib = NULL;
			return -1;
		}
		display_fd = wl_display_get_fd(display);

		xkb.lib = os::library_open("libxkbcommon.so");
#define DL_IMPORT_FUNC(func_name, return_type, params)                         \
	func_name = (PROTO_ ## func_name)os::library_symbol(xkb.lib, # func_name); \
	CE_ENSURE(func_name != NULL);
		XKBCOMMON_IMPORT();
#undef DL_IMPORT_FUNC

		decor.lib = os::library_open("libdecor-0.so.0");
#define DL_IMPORT_FUNC(func_name, return_type, params)                           \
	func_name = (PROTO_ ## func_name)os::library_symbol(decor.lib, # func_name); \
	CE_ENSURE(func_name != NULL);
		DECOR_IMPORT();
#undef DL_IMPORT_FUNC

		xkb.context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		CE_ASSERT(xkb.context != NULL, "xkb_context_new: error");

		wl_cursor_lib = os::library_open("libwayland-cursor.so.0");
		if (!wl_cursor_lib)
			wl_cursor_lib = os::library_open("libwayland-cursor.so");

		if (wl_cursor_lib) {
#define DL_IMPORT_FUNC(func_name, return_type, params)                               \
	func_name = (PROTO_ ## func_name)os::library_symbol(wl_cursor_lib, # func_name); \
	CE_ENSURE(func_name != NULL);
			WAYLAND_CURSOR_IMPORT();
#undef DL_IMPORT_FUNC
		}

		registry = wl_display_get_registry(display);
		wl_registry_add_listener(registry, &_wl_registry_listener, this);

		decor.context = libdecor_new(display, decor.iface);
		CE_ASSERT(decor.context != NULL, "libdecor_new: error");
		decor.fd = libdecor_get_fd(decor.context);

		wl_display_roundtrip(display);
		CE_ENSURE(display != NULL);
		CE_ENSURE(compositor != NULL);
		CE_ENSURE(seat != NULL);
		CE_ENSURE(wm_base != NULL);

		return 0;
	}

	void shutdown()
	{
		splash.close();
		if (decor.lib != NULL) {
			if (decor.context != NULL) {
				libdecor_unref(decor.context);
				decor.context = NULL;
			}
			decor.fd = -1;
			os::library_close(decor.lib);
			decor.lib = NULL;
		}

		if (relative_pointer) {
			zwp_relative_pointer_v1_destroy(relative_pointer);
			relative_pointer = NULL;
		}
		if (locked_pointer) {
			zwp_locked_pointer_v1_destroy(locked_pointer);
			locked_pointer = NULL;
		}
		if (relative_pointer_manager)
			zwp_relative_pointer_manager_v1_destroy(relative_pointer_manager);
		if (pointer_constraints)
			zwp_pointer_constraints_v1_destroy(pointer_constraints);
		if (pointer)
			wl_pointer_destroy(pointer);
		if (keyboard)
			wl_keyboard_destroy(keyboard);
		if (seat)
			wl_seat_destroy(seat);
		if (wm_base)
			xdg_wm_base_destroy(wm_base);
		if (cursor_surface)
			wl_surface_destroy(cursor_surface);
		if (cursor_theme)
			wl_cursor_theme_destroy(cursor_theme);
		if (compositor)
			wl_compositor_destroy(compositor);
		if (subcompositor)
			wl_subcompositor_destroy(subcompositor);
		if (shm)
			wl_shm_destroy(shm);
		if (registry)
			wl_registry_destroy(registry);
		if (display)
			wl_display_disconnect(display);

		if (xkb.state)
			xkb_state_unref(xkb.state);
		if (xkb.context)
			xkb_context_unref(xkb.context);
		os::library_close(xkb.lib);
		if (wl_cursor_lib)
			os::library_close(wl_cursor_lib);
		os::library_close(wl_lib);
	}

	void handle_events(fd_set *fdset) override
	{
		if (FD_ISSET(display_fd, fdset)) {
			if (wl_display_prepare_read(display) < 0) {
				wl_display_dispatch_pending(display);
				return;
			}

			if (wl_display_read_events(display) < 0)
				return; // Connection error.

			wl_display_dispatch_pending(display);
		}

		if (decor.context != NULL && decor.fd >= 0 && FD_ISSET(decor.fd, fdset))
			libdecor_dispatch(decor.context, 0);
	}

	int set_fds(fd_set *fdset, int max_fd)
	{
		FD_SET(display_fd, fdset);
		max_fd = max(display_fd, max_fd);

		if (decor.context != NULL && decor.fd >= 0) {
			FD_SET(decor.fd, fdset);
			max_fd = max(decor.fd, max_fd);
		}

		return max_fd;
	}
};

static SystemWayland *_wl;

static const char *wayland_cursor_name(MouseCursor::Enum cursor)
{
	switch (cursor) {
	case MouseCursor::ARROW:               return "left_ptr";
	case MouseCursor::HAND:                return "pointer";
	case MouseCursor::TEXT_INPUT:          return "text";
	case MouseCursor::CORNER_TOP_LEFT:     return "nw-resize";
	case MouseCursor::CORNER_TOP_RIGHT:    return "ne-resize";
	case MouseCursor::CORNER_BOTTOM_LEFT:  return "sw-resize";
	case MouseCursor::CORNER_BOTTOM_RIGHT: return "se-resize";
	case MouseCursor::SIZE_HORIZONTAL:     return "ew-resize";
	case MouseCursor::SIZE_VERTICAL:       return "ns-resize";
	case MouseCursor::WAIT:                return "wait";
	default:                               return "left_ptr";
	}
}

static void wayland_apply_cursor(SystemWayland *wl)
{
	// Let libdecor control cursor shape while hovering decoration/frame surfaces.
	if (!wl->pointer || wl->pointer_enter_serial == 0 || !wl->pointer_inside_content)
		return;

	if (!wl->cursor_visible || wl->cursor_mode == CursorMode::DISABLED) {
		wl_pointer_set_cursor(wl->pointer, wl->pointer_enter_serial, NULL, 0, 0);
		return;
	}

	ScopedMutex sm(wl->cursor_mutex);
	if (wl->cursor_theme == NULL && wl->wl_cursor_lib != NULL && wl->shm != NULL) {
		wl->cursor_theme = wl_cursor_theme_load(NULL, 24, wl->shm);
		wl->cursor_surface = wl_compositor_create_surface(wl->compositor);
	}
	if (wl->cursor_theme == NULL || wl->cursor_surface == NULL)
		return;

	const char *name = wayland_cursor_name(wl->cursor);
	wl_cursor *cursor = wl_cursor_theme_get_cursor(wl->cursor_theme, name);
	if (cursor == NULL || cursor->image_count == 0 || cursor->images[0] == NULL)
		return;

	wl_cursor_image *image = cursor->images[0];
	wl_buffer *buffer = wl_cursor_image_get_buffer(image);
	if (buffer == NULL)
		return;

	wl_pointer_set_cursor(wl->pointer
		, wl->pointer_enter_serial
		, wl->cursor_surface
		, (int32_t)image->hotspot_x
		, (int32_t)image->hotspot_y
		);
	wl_surface_attach(wl->cursor_surface, buffer, 0, 0);
	wl_surface_damage(wl->cursor_surface
		, 0
		, 0
		, (int32_t)image->width
		, (int32_t)image->height
		);
	wl_surface_commit(wl->cursor_surface);
}

static void keyboard_handle_keymap(void *user_data
	, wl_keyboard *keyboard
	, uint32_t format
	, int fd
	, uint32_t size
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	CE_UNUSED(keyboard);

	if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
		close(fd);
		return;
	}

	if (wl->xkb.state) {
		xkb_state_unref(wl->xkb.state);
		wl->xkb.state = NULL;
	}

	char *str = (char *)mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
	if (str == MAP_FAILED) {
		close(fd);
		return;
	}

	wl->xkb.keymap = xkb_keymap_new_from_string(wl->xkb.context
		, str
		, XKB_KEYMAP_FORMAT_TEXT_V1
		, XKB_KEYMAP_COMPILE_NO_FLAGS
		);
	CE_ENSURE(wl->xkb.keymap != NULL);
	munmap(str, size);
	close(fd);

	wl->xkb.state = xkb_state_new(wl->xkb.keymap);
	if (!wl->xkb.state) {
		CE_FATAL("xkb_state_new: error");
		xkb_keymap_unref(wl->xkb.keymap);
		return;
	}

	xkb_keymap_unref(wl->xkb.keymap);
	wl->xkb.keymap = NULL;
}

static void keyboard_handle_enter(void *user_data
	, struct wl_keyboard *keyboard
	, uint32_t serial
	, struct wl_surface *surface
	, struct wl_array *keys
	)
{
	CE_UNUSED_5(user_data, keyboard, serial, surface, keys);
}

static void keyboard_handle_leave(void *user_data
	, struct wl_keyboard *keyboard
	, uint32_t serial
	, struct wl_surface *surface
	)
{
	CE_UNUSED_4(user_data, keyboard, serial, surface);
}

static void keyboard_handle_key(void *user_data
	, wl_keyboard *keyboard
	, uint32_t serial
	, uint32_t time
	, uint32_t key
	, uint32_t state
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	DeviceEventQueue &queue = *wl->queue;
	CE_UNUSED_3(keyboard, serial, time);

	const KeyboardButton::Enum kb = evdev_translate_key(key);
	if (kb != KeyboardButton::COUNT) {
		queue.push_button_event(InputDeviceType::KEYBOARD
			, 0
			, kb
			, state == WL_KEYBOARD_KEY_STATE_PRESSED
			);
	}

	if (state == WL_KEYBOARD_KEY_STATE_PRESSED && wl->xkb.state != NULL) {
		u8 utf8[4] = { 0 };
		const xkb_keycode_t keycode = key + 8;
		const int len = xkb_state_key_get_utf8(wl->xkb.state
			, keycode
			, (char *)utf8
			, sizeof(utf8)
			);
		if (len > 0 && len <= (int)sizeof(utf8))
			queue.push_text_event((u8)len, utf8);
	}
}

static void keyboard_handle_modifiers(void *user_data
	, struct wl_keyboard *keyboard
	, uint32_t serial
	, uint32_t mods_depressed
	, uint32_t mods_latched
	, uint32_t mods_locked
	, uint32_t group
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	CE_UNUSED_2(keyboard, serial);

	if (wl->xkb.state) {
		xkb_state_update_mask(wl->xkb.state
			, mods_depressed
			, mods_latched
			, mods_locked
			, 0
			, 0
			, group
			);
	}
}

static const struct wl_keyboard_listener keyboard_listener =
{
	keyboard_handle_keymap,
	keyboard_handle_enter,
	keyboard_handle_leave,
	keyboard_handle_key,
	keyboard_handle_modifiers,
	NULL,
};

static void pointer_handle_enter(void *user_data
	, struct wl_pointer *pointer
	, uint32_t serial
	, struct wl_surface *surface
	, wl_fixed_t surface_x
	, wl_fixed_t surface_y
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	const s32 mx = wl_fixed_to_int(surface_x);
	const s32 my = wl_fixed_to_int(surface_y);

	CE_UNUSED(pointer);
	wl->pointer_enter_serial = serial;
	wl->pointer_inside_window = true;
	wl->pointer_inside_content = (surface == wl->content_surface);
	wayland_apply_cursor(wl);

	if (!wl->pointer_inside_content)
		return;

	wl->queue->push_axis_event(InputDeviceType::MOUSE
		, 0
		, MouseAxis::CURSOR
		, (s16)mx
		, (s16)my
		, 0
		);
}

static void pointer_handle_leave(void *user_data
	, struct wl_pointer *pointer
	, uint32_t serial
	, struct wl_surface *surface
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	CE_UNUSED_3(pointer, serial, surface);
	wl->pointer_inside_window = false;
	wl->pointer_inside_content = false;
	wl->pointer_enter_serial = 0;
}

static void pointer_handle_motion(void *user_data
	, struct wl_pointer *pointer
	, uint32_t time
	, wl_fixed_t surface_x
	, wl_fixed_t surface_y
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	DeviceEventQueue &queue = *wl->queue;
	CE_UNUSED_2(pointer, time);

	if (!wl->pointer_inside_content)
		return;

	const s32 mx = wl_fixed_to_int(surface_x);
	const s32 my = wl_fixed_to_int(surface_y);

	queue.push_axis_event(InputDeviceType::MOUSE
		, 0
		, MouseAxis::CURSOR
		, (s16)mx
		, (s16)my
		, 0
		);
}

static void pointer_handle_button(void *user_data
	, struct wl_pointer *pointer
	, uint32_t serial
	, uint32_t time
	, uint32_t button
	, uint32_t state
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	DeviceEventQueue &queue = *wl->queue;
	CE_UNUSED_3(pointer, serial, time);

	if (!wl->pointer_inside_window || !wl->pointer_inside_content)
		return;

	MouseButton::Enum mb;
	switch (button) {
	case BTN_LEFT: mb = MouseButton::LEFT; break;
	case BTN_RIGHT: mb = MouseButton::RIGHT; break;
	case BTN_MIDDLE: mb = MouseButton::MIDDLE; break;
	default: mb = MouseButton::COUNT; break;
	}

	if (mb != MouseButton::COUNT) {
		queue.push_button_event(InputDeviceType::MOUSE
			, 0
			, mb
			, state == WL_POINTER_BUTTON_STATE_PRESSED
			);
	}
}

static void pointer_handle_axis(void *user_data
	, struct wl_pointer *pointer
	, uint32_t time
	, uint32_t axis
	, wl_fixed_t value
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	DeviceEventQueue &queue = *wl->queue;
	CE_UNUSED_2(pointer, time);

	if (!wl->pointer_inside_window || !wl->pointer_inside_content)
		return;

	const int direction = value < 0 ? 1 : -1;
	if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
		queue.push_axis_event(InputDeviceType::MOUSE
			, 0
			, MouseAxis::WHEEL
			, 0
			, (s16)direction
			, 0
			);
	} else if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) {
		queue.push_axis_event(InputDeviceType::MOUSE
			, 0
			, MouseAxis::WHEEL
			, (s16)direction
			, 0
			, 0
			);
	}
}

static const struct wl_pointer_listener pointer_listener =
{
	pointer_handle_enter,
	pointer_handle_leave,
	pointer_handle_motion,
	pointer_handle_button,
	pointer_handle_axis,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL
};

static void relative_pointer_handle_relative_motion(void *user_data
	, struct zwp_relative_pointer_v1 *pointer
	, uint32_t time_hi
	, uint32_t time_lo
	, wl_fixed_t dx
	, wl_fixed_t dy
	, wl_fixed_t dx_unaccel
	, wl_fixed_t dy_unaccel
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	DeviceEventQueue &queue = *wl->queue;
	CE_UNUSED_5(pointer, time_hi, time_lo, dx, dy);

	queue.push_axis_event(InputDeviceType::MOUSE
		, 0
		, MouseAxis::CURSOR_DELTA
		, wl_fixed_to_int(dx_unaccel)
		, wl_fixed_to_int(dy_unaccel)
		, 0
		);
}

static const struct zwp_relative_pointer_v1_listener relative_pointer_listener =
{
	relative_pointer_handle_relative_motion
};

static void locked_pointer_handle_locked(void *data
	, struct zwp_locked_pointer_v1 *locked_pointer
	)
{
	CE_UNUSED_2(data, locked_pointer);
}

static void locked_pointer_handle_unlocked(void *data
	, struct zwp_locked_pointer_v1 *locked_pointer
	)
{
	CE_UNUSED_2(data, locked_pointer);
}

static const struct zwp_locked_pointer_v1_listener locked_pointer_listener =
{
	locked_pointer_handle_locked,
	locked_pointer_handle_unlocked
};

static void seat_handle_capabilities(void *data, wl_seat *seat, uint32_t caps)
{
	SystemWayland *wl = (SystemWayland *)data;

	if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && wl->keyboard == NULL) {
		wl->keyboard = wl_seat_get_keyboard(seat);
		wl_keyboard_add_listener(wl->keyboard, &keyboard_listener, wl);
	} else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && wl->keyboard != NULL) {
		wl_keyboard_destroy(wl->keyboard);
		wl->keyboard = NULL;
	}

	if ((caps & WL_SEAT_CAPABILITY_POINTER) && wl->pointer == NULL) {
		wl->pointer = wl_seat_get_pointer(seat);
		wl_pointer_add_listener(wl->pointer, &pointer_listener, wl);
	} else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && wl->pointer != NULL) {
		if (wl->relative_pointer) {
			zwp_relative_pointer_v1_destroy(wl->relative_pointer);
			wl->relative_pointer = NULL;
		}
		if (wl->locked_pointer) {
			zwp_locked_pointer_v1_destroy(wl->locked_pointer);
			wl->locked_pointer = NULL;
		}
		wl_pointer_destroy(wl->pointer);
		wl->pointer = NULL;
		wl->pointer_inside_content = false;
		wl->pointer_inside_window = false;
		wl->pointer_enter_serial = 0;
	}
}

static void seat_handle_name(void *user_data
	, struct wl_seat *seat
	, const char *name
	)
{
	CE_UNUSED_3(user_data, seat, name);
}

static const wl_seat_listener seat_listener =
{
	seat_handle_capabilities,
	seat_handle_name,
};

static void wm_base_handle_ping(void *user_data, struct xdg_wm_base *wm_base, uint32_t serial)
{
	CE_UNUSED(user_data);
	xdg_wm_base_pong(wm_base, serial);
}

static const struct xdg_wm_base_listener wm_base_listener =
{
	wm_base_handle_ping
};

static void registry_handle_global(void *data, wl_registry *registry, uint name, const char *iface, uint ver)
{
	CE_UNUSED(ver);

	SystemWayland *wl = (SystemWayland *)data;

	if (strcmp(iface, wl_compositor_interface.name) == 0) {
		wl->compositor = (wl_compositor *)wl_registry_bind(registry, name, &wl_compositor_interface, 1);
	} else if (strcmp(iface, wl_subcompositor_interface.name) == 0) {
		wl->subcompositor = (wl_subcompositor *)wl_registry_bind(registry, name, &wl_subcompositor_interface, 1);
	} else if (strcmp(iface, wl_shm_interface.name) == 0) {
		wl->shm = (wl_shm *)wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(iface, wl_seat_interface.name) == 0) {
		wl->seat = (wl_seat *)wl_registry_bind(registry, name, &wl_seat_interface, 1);
		wl_seat_add_listener(wl->seat, &seat_listener, wl);
	} else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
		wl->wm_base = (xdg_wm_base *)wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(wl->wm_base, &wm_base_listener, wl);
	} else if (strcmp(iface, zwp_relative_pointer_manager_v1_interface.name) == 0) {
		wl->relative_pointer_manager = (zwp_relative_pointer_manager_v1 *)wl_registry_bind(registry, name, &zwp_relative_pointer_manager_v1_interface, 1);
	} else if (strcmp(iface, zwp_pointer_constraints_v1_interface.name) == 0) {
		wl->pointer_constraints = (zwp_pointer_constraints_v1 *)wl_registry_bind(registry, name, &zwp_pointer_constraints_v1_interface, 1);
	}
}

static void registry_handle_global_remove(void *user_data
	, struct wl_registry *registry
	, uint32_t name
	)
{
	CE_UNUSED_3(user_data, registry, name);
}

static void surface_handle_enter(void *user_data
	, struct wl_surface *surface
	, struct wl_output *output
	)
{
	CE_UNUSED_3(user_data, surface, output);
}

static void surface_handle_leave(void *user_data
	, struct wl_surface *surface
	, struct wl_output *output
	)
{
	CE_UNUSED_3(user_data, surface, output);
}

static void xdg_surface_handle_configure(void *user_data
	, struct xdg_surface *surface
	, uint32_t serial
	)
{
	CE_UNUSED(user_data);

	xdg_surface_ack_configure(surface, serial);
}

static void xdg_toplevel_handle_configure(void *user_data
	, struct xdg_toplevel *toplevel
	, int32_t width
	, int32_t height
	, wl_array *states
	)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	CE_UNUSED(toplevel);

	wl->fullscreen = false;
	wl->focused = false;
	const uint32_t *state = (const uint32_t *)states->data;
	const uint32_t num_states = states->size / sizeof(*state);
	for (uint32_t ii = 0; ii < num_states; ++ii) {
		if (state[ii] == XDG_TOPLEVEL_STATE_FULLSCREEN)
			wl->fullscreen = true;
		else if (state[ii] == XDG_TOPLEVEL_STATE_ACTIVATED)
			wl->focused = true;
	}

	if (width > 0 && height > 0) {
		wl->queue->push_resolution_event((u16)width, (u16)height);
	}
}

static void xdg_toplevel_handle_close(void *user_data, struct xdg_toplevel *toplevel)
{
	SystemWayland *wl = (SystemWayland *)user_data;
	DeviceEventQueue &queue = *wl->queue;
	CE_UNUSED(toplevel);

	queue.push_exit_event();
}

struct SplashX11
{
	::Window window;
	Pixmap pixmap;
	GC gc;
	GC black_gc;
	GC track_gc;
	XImage logo;
	XImage label;
	u32 width;
	u32 height;
	f32 progress;

	SplashX11()
		: window(None)
		, pixmap(None)
		, gc(NULL)
		, black_gc(NULL)
		, track_gc(NULL)
		, logo()
		, label()
		, width(0)
		, height(0)
		, progress(0.0f)
	{
	}

	struct Painter
	{
		SplashX11 &splash;
		::Display *display;

		void fill_rectangle(int x, int y, u32 w, u32 h, u32 color)
		{
			const GC gc = color == splash::BACKGROUND_COLOR ? splash.black_gc
				: color == splash::TRACK_COLOR ? splash.track_gc
				: splash.gc
				;

			XFillRectangle(display, splash.pixmap, gc, x, y, w, h);
		}

		void put_image(int x, int y, XImage &image)
		{
			XPutImage(display, splash.pixmap, splash.gc, &image, 0, 0, x, y, image.width, image.height);
		}
	};

	void draw(::Display *display)
	{
		Painter painter = { *this, display };

		splash::draw(painter, logo, label, width, height, progress);
		XClearArea(display, window, 0, 0, 0, 0, False);
	}

	void update_progress(::Display *display, f32 value)
	{
		const splash::Rectangle rect = splash::progress_rectangle(width, height, progress, value);

		progress = value;

		if (rect.width == 0)
			return;

		Painter painter = { *this, display };

		painter.fill_rectangle(rect.x, rect.y, rect.width, rect.height, rect.color);
		XClearArea(display, window, rect.x, rect.y, rect.width, rect.height, False);
		XFlush(display);
	}

	void resize(::Display *display, u32 w, u32 h)
	{
		if (w == 0 || h == 0 || (pixmap != None && width == w && height == h))
			return;

		width = w;
		height = h;

		const Pixmap previous = pixmap;

		pixmap = XCreatePixmap(display, window, w, h, DefaultDepth(display, DefaultScreen(display)));
		XSetWindowBackgroundPixmap(display, window, pixmap);
		XResizeWindow(display, window, w, h);
		draw(display);

		if (previous != None)
			XFreePixmap(display, previous);
	}

	static void init_image(XImage &image, const splash::Bitmap &bitmap, Visual *visual)
	{
		const bool monochrome = bitmap.bits_per_pixel == 1;

		image.width = bitmap.width;
		image.height = bitmap.height;
		image.format = monochrome ? XYBitmap : ZPixmap;
		image.data = (char *)bitmap.pixels;
		image.byte_order = LSBFirst;
		image.bitmap_unit = monochrome ? 8 : 32;
		image.bitmap_bit_order = monochrome ? MSBFirst : LSBFirst;
		image.bitmap_pad = 32;
		image.depth = monochrome ? 1 : 24;
		image.bytes_per_line = bitmap.stride();
		image.bits_per_pixel = bitmap.bits_per_pixel;
		image.red_mask = monochrome ? 0 : visual->red_mask;
		image.green_mask = monochrome ? 0 : visual->green_mask;
		image.blue_mask = monochrome ? 0 : visual->blue_mask;

		XInitImage(&image);
	}

	void open(::Display *display, ::Window parent, u32 w, u32 h)
	{
		const int screen = DefaultScreen(display);
		Visual *visual = DefaultVisual(display, screen);

		if (DefaultDepth(display, screen) != 24
			|| visual->red_mask != 0xff0000
			|| visual->green_mask != 0x00ff00
			|| visual->blue_mask != 0x0000ff)
			return;

		XSetWindowAttributes attributes = {};

		attributes.background_pixel = 0;
		window = XCreateWindow(display, parent, 0, 0, w, h, 0, CopyFromParent, InputOutput, CopyFromParent, CWBackPixel, &attributes);

		XGCValues values = {};

		values.foreground = splash::BACKGROUND_COLOR;
		black_gc = XCreateGC(display, window, GCForeground, &values);
		values.foreground = splash::TRACK_COLOR;
		track_gc = XCreateGC(display, window, GCForeground, &values);
		values.foreground = splash::FOREGROUND_COLOR;
		values.background = splash::BACKGROUND_COLOR;
		gc = XCreateGC(display, window, GCForeground | GCBackground, &values);

		init_image(logo, splash::logo, visual);
		init_image(label, splash::label, visual);

		resize(display, w, h);
		XMapRaised(display, window);
	}

	void close(::Display *display)
	{
		if (window == None)
			return;

		XDestroyWindow(display, window);
		XFreePixmap(display, pixmap);
		pixmap = None;
		XFreeGC(display, black_gc);
		XFreeGC(display, track_gc);
		XFreeGC(display, gc);
		window = None;
		XFlush(display);
	}
};

struct SystemX11 : public System
{
	void *x11_lib;
	void *xrandr_lib;
	::Display *display;
	int display_fd;
	Atom wm_delete_window;
	Atom net_active_window;
	Atom net_wm_state;
	Atom net_wm_state_maximized_horz;
	Atom net_wm_state_maximized_vert;
	Atom net_wm_state_fullscreen;
	Atom net_wm_state_above;
	Cursor hidden_cursor;
	Cursor cursors[MouseCursor::COUNT];
	bool detectable_autorepeat;
	XRRScreenConfiguration *screen_config;
	::Window window;
	::Window parent_toplevel;
	Mutex window_mutex;
	Pixmap bitmap;
	XIM im;
	XIC ic;
	Rotation rr_old_rot;
	SizeID rr_old_sizeid;
	::Window root_window;
	s16 mouse_last_x;
	s16 mouse_last_y;
	CursorMode::Enum cursor_mode;
	bool xwayland;
	bool cursor_inside_window;
	bool motion_received;
	std::atomic_bool fullscreen;
	std::atomic_bool focused;
	DeviceEventQueue &queue;
	SplashX11 splash;

	explicit SystemX11(DeviceEventQueue &event_queue)
		: x11_lib(NULL)
		, xrandr_lib(NULL)
		, display(NULL)
		, display_fd(-1)
		, wm_delete_window(None)
		, net_active_window(None)
		, net_wm_state(None)
		, net_wm_state_maximized_horz(None)
		, net_wm_state_maximized_vert(None)
		, net_wm_state_fullscreen(None)
		, net_wm_state_above(None)
		, hidden_cursor(None)
		, detectable_autorepeat(false)
		, screen_config(NULL)
		, window(None)
		, parent_toplevel(None)
		, mouse_last_x(INT16_MAX)
		, mouse_last_y(INT16_MAX)
		, cursor_mode(CursorMode::NORMAL)
		, xwayland(false)
		, cursor_inside_window(false)
		, motion_received(false)
		, fullscreen(false)
		, focused(false)
		, queue(event_queue)
	{
		memset(cursors, 0, sizeof(cursors));
	}

	virtual ~SystemX11()
	{
	}

	int init() override
	{
		x11_lib = os::library_open("libX11.so.6");
#define DL_IMPORT_FUNC(func_name, return_type, params)                         \
	func_name = (PROTO_ ## func_name)os::library_symbol(x11_lib, # func_name); \
	CE_ENSURE(func_name != NULL);

		X11_IMPORT();

#undef DL_IMPORT_FUNC

		xrandr_lib = os::library_open("libXrandr.so.2");
#define DL_IMPORT_FUNC(func_name, return_type, params)                            \
	func_name = (PROTO_ ## func_name)os::library_symbol(xrandr_lib, # func_name); \
	CE_ENSURE(func_name != NULL);

		XRR_IMPORT();

#undef DL_IMPORT_FUNC

		// http://tronche.com/gui/x/xlib/display/XInitThreads.html
		Status xs = XInitThreads();
		CE_ASSERT(xs != 0, "XInitThreads: error");
		CE_UNUSED(xs);

		display = XOpenDisplay(NULL);
		if (display == NULL) {
			os::library_close(xrandr_lib);
			xrandr_lib = NULL;
			os::library_close(x11_lib);
			x11_lib = NULL;
			return -1;
		}
		display_fd = ConnectionNumber(display);

		int dummy_ret;
		char xwayland_ext[] = "XWAYLAND";
		xwayland = XQueryExtension(display, xwayland_ext, &dummy_ret, &dummy_ret, &dummy_ret);

		root_window = RootWindow(display, DefaultScreen(display));

		// Do we have detectable autorepeat?
		Bool detectable;
		detectable_autorepeat = (bool)XkbSetDetectableAutoRepeat(display, true, &detectable);

		wm_delete_window = XInternAtom(display, "WM_DELETE_WINDOW", False);
		net_active_window = XInternAtom(display, "_NET_ACTIVE_WINDOW", False);
		net_wm_state = XInternAtom(display, "_NET_WM_STATE", False);
		net_wm_state_maximized_horz = XInternAtom(display, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
		net_wm_state_maximized_vert = XInternAtom(display, "_NET_WM_STATE_MAXIMIZED_VERT", False);
		net_wm_state_fullscreen = XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False);
		net_wm_state_above = XInternAtom(display, "_NET_WM_STATE_ABOVE", False);

		// Save screen configuration
		screen_config = XRRGetScreenInfo(display, root_window);

		rr_old_sizeid = XRRConfigCurrentConfiguration(screen_config, &rr_old_rot);

		im = XOpenIM(display, NULL, NULL, NULL);
		CE_ASSERT(im != NULL, "XOpenIM: error");

		ic = XCreateIC(im
			, XNInputStyle
			, 0
			| XIMPreeditNothing
			| XIMStatusNothing
			, XNClientWindow
			, root_window
			, NULL
			);
		CE_ASSERT(ic != NULL, "XCreateIC: error");

		// Create hidden cursor
		const char data[8] = { 0 };
		XColor dummy;
		bitmap = XCreateBitmapFromData(display, root_window, data, 8, 8);
		hidden_cursor = XCreatePixmapCursor(display, bitmap, bitmap, &dummy, &dummy, 0, 0);

		return 0;
	}

	void shutdown() override
	{
		splash.close(display);

		// Free standard cursors.
		for (u32 i = 0; i < countof(cursors); ++i) {
			if (cursors[i] != None)
				XFreeCursor(display, cursors[i]);
		}

		// Free hidden cursor.
		XFreeCursor(display, hidden_cursor);
		XFreePixmap(display, bitmap);

		XDestroyIC(ic);
		XCloseIM(im);

		// Restore previous screen configuration
		Rotation rr_rot;
		const SizeID rr_sizeid = XRRConfigCurrentConfiguration(screen_config, &rr_rot);

		if (rr_rot != rr_old_rot || rr_sizeid != rr_old_sizeid) {
			XRRSetScreenConfig(display
				, screen_config
				, root_window
				, rr_old_sizeid
				, rr_old_rot
				, CurrentTime
				);
		}
		XRRFreeScreenConfigInfo(screen_config);

		XCloseDisplay(display);

		os::library_close(xrandr_lib);
		os::library_close(x11_lib);
	}

	::Window parent_window(::Window w)
	{
		::Window root;
		::Window parent;
		::Window *children = NULL;
		unsigned int num_children;
		if (!XQueryTree(display, w, &root, &parent, &children, &num_children))
			return None;
		if (children != NULL)
			XFree(children);
		return parent == root ? None : parent;
	}

	void update_parent_focus()
	{
		Atom type;
		int format;
		unsigned long num_items;
		unsigned long bytes_after;
		unsigned char *data = NULL;
		const int result = XGetWindowProperty(display
			, root_window
			, net_active_window
			, 0
			, 1
			, False
			, XA_WINDOW
			, &type
			, &format
			, &num_items
			, &bytes_after
			, &data
			);
		XWindowAttributes attributes;
		focused = result == Success
			&& type == XA_WINDOW
			&& format == 32
			&& num_items == 1
			&& *(const ::Window *)data == parent_toplevel
			&& XGetWindowAttributes(display, window, &attributes)
			&& attributes.map_state == IsViewable
			;
		if (data != NULL)
			XFree(data);
	}

	void handle_events(fd_set *fdset) override
	{
		if (!FD_ISSET(display_fd, fdset))
			return;

		while (XEventsQueued(display, QueuedAfterFlush) > 0) {
			XEvent event;
			XNextEvent(display, &event);

			switch (event.type) {
			case FocusIn:
			case FocusOut: {
				ScopedMutex sm(window_mutex);
				if (window == None)
					break;
				// Ignore focus changes caused by grabs or pointer crossings.
				if (event.xfocus.mode == NotifyGrab
					|| event.xfocus.mode == NotifyUngrab
					|| event.xfocus.detail == NotifyPointer
					)
					break;
				if (device()->_options._parent_window == 0)
					focused = event.type == FocusIn;
				break;
			}

			case MapNotify: {
				ScopedMutex sm(window_mutex);
				if (window != None && device()->_options._parent_window != 0)
					update_parent_focus();
				break;
			}

			case UnmapNotify:
				focused = false;
				break;

			case EnterNotify:
				if (xwayland && !motion_received) {
					// XWayland sends spurious EnterNotify events when the pointer is outside the
					// window at start but was inside it in a previous run due to a XWarpPointer()
					// or similar calls. Ignore those events until a MotionNotify is received first.
					break;
				}

				mouse_last_x = (s16)event.xcrossing.x;
				mouse_last_y = (s16)event.xcrossing.y;
				queue.push_axis_event(InputDeviceType::MOUSE
					, 0
					, MouseAxis::CURSOR
					, event.xcrossing.x
					, event.xcrossing.y
					, 0
					);
				break;

			case LeaveNotify:
				cursor_inside_window = false;
				motion_received = false;
				break;

			case ClientMessage:
				if ((Atom)event.xclient.data.l[0] == wm_delete_window)
					queue.push_exit_event();
				break;

			case ConfigureNotify: {
				ScopedMutex sm(window_mutex);
				if (event.xconfigure.window == window) {
					if (splash.window != None)
						splash.resize(display, event.xconfigure.width, event.xconfigure.height);
					queue.push_resolution_event(event.xconfigure.width
						, event.xconfigure.height
						);
				}
				break;
			}

			case PropertyNotify: {
				if (event.xproperty.window == root_window && event.xproperty.atom == net_active_window) {
					ScopedMutex sm(window_mutex);
					if (window != None && device()->_options._parent_window != 0)
						update_parent_focus();
					break;
				}
				if (event.xproperty.atom != net_wm_state)
					break;

				ScopedMutex sm(window_mutex);
				if (event.xproperty.window != window)
					break;

				Atom type;
				int format;
				unsigned long num_items;
				unsigned long bytes_after;
				unsigned char *data = NULL;
				const int result = XGetWindowProperty(display
					, window
					, net_wm_state
					, 0
					, 1024
					, False
					, XA_ATOM
					, &type
					, &format
					, &num_items
					, &bytes_after
					, &data
					);
				if (result == Success) {
					fullscreen = false;
					if (type == XA_ATOM && format == 32) {
						const Atom *states = (const Atom *)data;
						for (unsigned long ii = 0; ii < num_items; ++ii) {
							if (states[ii] == net_wm_state_fullscreen) {
								fullscreen = true;
								break;
							}
						}
					}
				}

				if (data != NULL)
					XFree(data);
				break;
			}

			case ButtonPress:
			case ButtonRelease: {
				if (event.xbutton.button == Button4 || event.xbutton.button == Button5) {
					if (event.type == ButtonRelease)
						break;

					queue.push_axis_event(InputDeviceType::MOUSE
						, 0
						, MouseAxis::WHEEL
						, 0
						, event.xbutton.button == Button4 ? 1 : -1
						, 0
						);
					break;
				}

				MouseButton::Enum mb;
				switch (event.xbutton.button) {
				case Button1: mb = MouseButton::LEFT; break;
				case Button2: mb = MouseButton::MIDDLE; break;
				case Button3: mb = MouseButton::RIGHT; break;
				default: mb = MouseButton::COUNT; break;
				}

				if (mb != MouseButton::COUNT) {
					queue.push_button_event(InputDeviceType::MOUSE
						, 0
						, mb
						, event.type == ButtonPress
						);
				}
				break;
			}

			case MotionNotify: {
				motion_received = true;
				cursor_inside_window = true;

				const s32 mx = event.xmotion.x;
				const s32 my = event.xmotion.y;
				s16 deltax = mx - mouse_last_x;
				s16 deltay = my - mouse_last_y;
				if (cursor_mode == CursorMode::DISABLED) {
					XWindowAttributes window_attribs;
					XGetWindowAttributes(display, window, &window_attribs);
					unsigned width = window_attribs.width;
					unsigned height = window_attribs.height;
					if (mx != (s32)width/2 || my != (s32)height/2) {
						queue.push_axis_event(InputDeviceType::MOUSE
							, 0
							, MouseAxis::CURSOR_DELTA
							, deltax
							, deltay
							, 0
							);
						XWarpPointer(display
							, None
							, window
							, 0
							, 0
							, 0
							, 0
							, width/2
							, height/2
							);
						XFlush(display);
					}
				} else if (cursor_mode == CursorMode::NORMAL) {
					queue.push_axis_event(InputDeviceType::MOUSE
						, 0
						, MouseAxis::CURSOR_DELTA
						, deltax
						, deltay
						, 0
						);
				}
				queue.push_axis_event(InputDeviceType::MOUSE
					, 0
					, MouseAxis::CURSOR
					, (s16)mx
					, (s16)my
					, 0
					);
				mouse_last_x = (s16)mx;
				mouse_last_y = (s16)my;
				break;
			}

			case KeyPress:
			case KeyRelease: {
				KeyboardButton::Enum kb = evdev_translate_key(event.xkey.keycode - 8);
				if (kb != KeyboardButton::COUNT) {
					queue.push_button_event(InputDeviceType::KEYBOARD
						, 0
						, kb
						, event.type == KeyPress
						);
				}

				if (event.type == KeyPress) {
					Status status = 0;
					u8 utf8[4] = { 0 };
					int len = Xutf8LookupString(ic
						, &event.xkey
						, (char *)utf8
						, sizeof(utf8)
						, NULL
						, &status
						);

					if (status == XLookupChars || status == XLookupBoth) {
						if (len)
							queue.push_text_event(len, utf8);
					}
				}
				break;
			}
			case KeymapNotify:
				XRefreshKeyboardMapping(&event.xmapping);
				break;

			default:
				break;
			}
		}
	}

	int set_fds(fd_set *fdset, int max_fd) override
	{
		FD_SET(display_fd, fdset);
		return max(display_fd, max_fd);
	}
};

static SystemX11 *_x11;

void splash_progress(u32 completed, u32 total)
{
	if (_wl != NULL) {
		if (completed == total)
			_wl->splash.close();
		else
			_wl->splash.update_progress(f32(completed)/total);

		return;
	}

	if (_x11 == NULL)
		return;

	ScopedMutex sm(_x11->window_mutex);

	if (_x11->splash.window == None)
		return;

	if (completed == total) {
		_x11->splash.close(_x11->display);
	} else {
		_x11->splash.update_progress(_x11->display, f32(completed)/total);
	}
}

struct LinuxDevice
{
	Allocator *_allocator;
	DeviceOptions *_options;
	SPSCQueue<OsEvent, CROWN_MAX_OS_EVENTS> _events;
	DeviceEventQueue _queue;
	Joypad _joypad;
	System *_system;
	DisplayServer::Enum display_server;

	explicit LinuxDevice(Allocator &a)
		: _allocator(&a)
		, _options(NULL)
		, _events(a)
		, _queue(push_event)
		, _joypad(_queue)
		, _system(NULL)
		, display_server(DisplayServer::COUNT)
	{
	}

	static s32 run_runtime(void *user_data)
	{
		DeviceOptions *opts = (DeviceOptions *)user_data;
		int ec = crown::main_runtime(*opts);
		s_exit = true;
		if (!opts->_headless) {
			// Write something just to unlock the listening select().
			const ssize_t written = write(exit_pipe[1], &s_exit, sizeof(s_exit));
			CE_UNUSED(written);
		}
		return ec;
	}

	int run(DeviceOptions *opts)
	{
		_options = opts;
		if (opts->_headless) {
			Thread main_thread;
			main_thread.start(run_runtime, opts);
			main_thread.stop();
			return main_thread.exit_code();
		}

		int init_ret = -1;
		const char *display = NULL;

		if (opts->_display_server.value() == DisplayServer::WAYLAND
			&& (display = getenv("WAYLAND_DISPLAY")) != NULL
			&& strlen32(display) != 0) {
			_system = CE_NEW(*_allocator, SystemWayland)(_queue);

			if ((init_ret = _system->init()) == 0) {
				_wl = (SystemWayland *)_system;
				display_server = DisplayServer::WAYLAND;
			} else {
				CE_DELETE(*_allocator, _system);
				_system = NULL;
			}
		}

		if (init_ret != 0
			&& (display = getenv("DISPLAY")) != NULL
			&& strlen32(display) != 0) {
			_system = CE_NEW(*_allocator, SystemX11)(_queue);

			if ((init_ret = _system->init()) == 0) {
				_x11 = (SystemX11 *)_system;
				display_server = DisplayServer::X11;
			} else {
				CE_DELETE(*_allocator, _system);
				_system = NULL;
			}
		}

		if (init_ret != 0)
			return EXIT_FAILURE;

		int err = pipe(exit_pipe);
		CE_ASSERT(err != -1, "pipe: errno = %d", errno);
		CE_UNUSED(err);

		// Start main thread
		Thread main_thread;
		main_thread.start(run_runtime, opts);

		_joypad.open();

		// Input events loop.
		fd_set fdset;

		while (!s_exit) {
			FD_ZERO(&fdset);
			FD_SET(exit_pipe[0], &fdset);
			int maxfd = _system->set_fds(&fdset, exit_pipe[0]);
			maxfd = _joypad.set_fds(&fdset, maxfd);

			if (select(maxfd + 1, &fdset, NULL, NULL, NULL) <= 0)
				continue;

			if (FD_ISSET(exit_pipe[0], &fdset)) {
				break;
			} else {
				_system->handle_events(&fdset);
				_joypad.update(&fdset);
			}
		}

		_joypad.close();

		main_thread.stop();

		_system->shutdown();
		CE_DELETE(*_allocator, _system);

		::close(exit_pipe[0]);
		::close(exit_pipe[1]);
		return main_thread.exit_code();
	}
};

static LinuxDevice *s_linux_device;

struct WindowX11 : public Window
{
	WindowX11()
	{
	}

	void open(u16 x, u16 y, u16 width, u16 height, u32 parent) override
	{
		int screen = DefaultScreen(_x11->display);
		::Window root_window = RootWindow(_x11->display, screen);
		::Window parent_window = (parent == 0) ? root_window : (::Window)parent;

		// Create main window
		XSetWindowAttributes win_attribs;
		win_attribs.background_pixmap = 0;
		win_attribs.border_pixel = 0;
		win_attribs.event_mask = FocusChangeMask
			| PropertyChangeMask
			| StructureNotifyMask
			;

		if (!parent) {
			win_attribs.event_mask |= KeyPressMask
				| KeyReleaseMask
				| ButtonPressMask
				| ButtonReleaseMask
				| PointerMotionMask
				| EnterWindowMask
				| LeaveWindowMask
				;
		}

		ScopedMutex sm(_x11->window_mutex);
		_x11->window = XCreateWindow(_x11->display
			, parent_window
			, x
			, y
			, width
			, height
			, 0
			, CopyFromParent
			, InputOutput
			, CopyFromParent
			, CWBorderPixel | CWEventMask
			, &win_attribs
			);
		CE_ASSERT(_x11->window != None, "XCreateWindow: error");
		if (parent != 0) {
			const Atom wm_state = XInternAtom(_x11->display, "WM_STATE", False);
			for (::Window w = parent_window; w != None; w = _x11->parent_window(w)) {
				_x11->parent_toplevel = w;
				XSelectInput(_x11->display, w, StructureNotifyMask);

				// Stop at the client window, before the window manager's frame.
				Atom type;
				int format;
				unsigned long num_items;
				unsigned long bytes_after;
				unsigned char *data = NULL;
				const int result = XGetWindowProperty(_x11->display
					, w
					, wm_state
					, 0
					, 0
					, False
					, AnyPropertyType
					, &type
					, &format
					, &num_items
					, &bytes_after
					, &data
					);
				if (data != NULL)
					XFree(data);
				if (result == Success && type != None)
					break;
			}
			XSelectInput(_x11->display, root_window, PropertyChangeMask);
		}

		XSetWMProtocols(_x11->display, _x11->window, &_x11->wm_delete_window, 1);
		if (parent == 0 && device()->_boot_config.splash)
			_x11->splash.open(_x11->display, _x11->window, width, height);
	}

	void close() override
	{
		ScopedMutex sm(_x11->window_mutex);
		const ::Window window = _x11->window;
		_x11->splash.close(_x11->display);
		_x11->window = None;
		XDestroyWindow(_x11->display, window);
	}

	void show() override
	{
		XMapRaised(_x11->display, _x11->window);

		if (s_linux_device->_options->_keep_above) {
			XEvent xev;
			xev.xclient.type = ClientMessage;
			xev.xclient.window = _x11->window;
			xev.xclient.message_type = _x11->net_wm_state;
			xev.xclient.format = 32;
			xev.xclient.data.l[0] = 1;
			xev.xclient.data.l[1] = _x11->net_wm_state_above;
			xev.xclient.data.l[2] = 0;
			XSendEvent(_x11->display
				, DefaultRootWindow(_x11->display)
				, False
				, SubstructureNotifyMask | SubstructureRedirectMask
				, &xev
				);
		}
		XFlush(_x11->display);
	}

	void hide() override
	{
		XUnmapWindow(_x11->display, _x11->window);
	}

	void resize(u16 width, u16 height) override
	{
		XResizeWindow(_x11->display, _x11->window, width, height);
		XFlush(_x11->display);
	}

	void move(u16 x, u16 y) override
	{
		XMoveWindow(_x11->display, _x11->window, x, y);
	}

	void maximize_or_restore(bool maximize)
	{
		XEvent xev;
		xev.type = ClientMessage;
		xev.xclient.window = _x11->window;
		xev.xclient.message_type = _x11->net_wm_state;
		xev.xclient.format = 32;
		xev.xclient.data.l[0] = maximize ? 1 : 0; // 0 = remove property, 1 = set property
		xev.xclient.data.l[1] = _x11->net_wm_state_maximized_horz;
		xev.xclient.data.l[2] = _x11->net_wm_state_maximized_vert;
		XSendEvent(_x11->display
			, DefaultRootWindow(_x11->display)
			, False
			, SubstructureNotifyMask | SubstructureRedirectMask
			, &xev
			);
	}

	void minimize() override
	{
		XIconifyWindow(_x11->display, _x11->window, DefaultScreen(_x11->display));
	}

	void maximize() override
	{
		maximize_or_restore(true);
	}

	void restore() override
	{
		maximize_or_restore(false);
	}

	const char *title() override
	{
		static char buf[512];
		memset(buf, 0, sizeof(buf));
		char *name;
		XFetchName(_x11->display, _x11->window, &name);
		strncpy(buf, name, sizeof(buf) - 1);
		XFree(name);
		return buf;
	}

	void set_title(const char *title) override
	{
		XStoreName(_x11->display, _x11->window, title);
	}

	void show_cursor(bool show) override
	{
		XDefineCursor(_x11->display
			, _x11->window
			, show ? None : _x11->hidden_cursor
			);
	}

	bool is_fullscreen() override
	{
		return _x11->fullscreen;
	}

	bool has_focus() override
	{
		return _x11->focused;
	}

	void set_fullscreen(bool full) override
	{
		XEvent xev;
		xev.xclient.type = ClientMessage;
		xev.xclient.window = _x11->window;
		xev.xclient.message_type = _x11->net_wm_state;
		xev.xclient.format = 32;
		xev.xclient.data.l[0] = full ? 1 : 0;
		xev.xclient.data.l[1] = _x11->net_wm_state_fullscreen;
		XSendEvent(_x11->display, DefaultRootWindow(_x11->display), False, SubstructureNotifyMask | SubstructureRedirectMask, &xev);
		XFlush(_x11->display);
	}

	void set_cursor(MouseCursor::Enum cursor) override
	{
		if (_x11->cursors[cursor] == None)
			_x11->cursors[cursor] = XCreateFontCursor(_x11->display, s_cursor_shape[cursor]);
		XDefineCursor(_x11->display, _x11->window, _x11->cursors[cursor]);
	}

	CursorMode::Enum cursor_mode() override
	{
		return _x11->cursor_mode;
	}

	bool set_cursor_mode(CursorMode::Enum mode) override
	{
		if (mode == _x11->cursor_mode)
			return true;

		if (mode == CursorMode::DISABLED) {
			if (_x11->xwayland && !_x11->cursor_inside_window)
				return false;

			XWindowAttributes window_attribs;
			XGetWindowAttributes(_x11->display, _x11->window, &window_attribs);
			_x11->mouse_last_x = window_attribs.width/2;
			_x11->mouse_last_y = window_attribs.height/2;

			XWarpPointer(_x11->display
				, None
				, _x11->window
				, 0
				, 0
				, 0
				, 0
				, _x11->mouse_last_x
				, _x11->mouse_last_y
				);
			XGrabPointer(_x11->display
				, _x11->window
				, True
				, ButtonPressMask | ButtonReleaseMask | PointerMotionMask
				, GrabModeAsync
				, GrabModeAsync
				, _x11->window
				, _x11->hidden_cursor
				, CurrentTime
				);
			XFlush(_x11->display);
		} else if (mode == CursorMode::NORMAL) {
			XUngrabPointer(_x11->display, CurrentTime);
			XFlush(_x11->display);
		}

		_x11->cursor_mode = mode;
		return true;
	}

	void *native_handle() override
	{
		return (void *)(uintptr_t)_x11->window;
	}

	void *native_handle_type() override
	{
		return (void *)(uintptr_t)bgfx::NativeWindowHandleType::Default;
	}

	void *native_display() override
	{
		return _x11->display;
	}
};

static void handle_configure(struct libdecor_frame *frame, struct libdecor_configuration *configuration, void *user_data);
static void handle_close(struct libdecor_frame *frame, void *user_data);
static void handle_commit(struct libdecor_frame *frame, void *user_data);

static struct libdecor_frame_interface libdecor_frame_iface = {
	handle_configure,
	handle_close,
	handle_commit,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL
};

struct WindowWayland : public Window
{
	wl_surface *surface;
	libdecor_frame *frame;
	int requested_width;
	int requested_height;
	int accepted_width;
	int accepted_height;
	int floating_width;
	int floating_height;
	enum libdecor_window_state window_state;
	struct xdg_surface *xdg_surface;
	struct xdg_toplevel *xdg_toplevel;
	char floating_title[256];
	bool title_dirty;

	WindowWayland()
		: surface(NULL)
		, frame(NULL)
		, requested_width(0)
		, requested_height(0)
		, accepted_width(0)
		, accepted_height(0)
		, floating_width(0)
		, floating_height(0)
		, window_state(LIBDECOR_WINDOW_STATE_NONE)
		, xdg_surface(NULL)
		, xdg_toplevel(NULL)
		, title_dirty(false)
	{
		memset(floating_title, 0, sizeof(floating_title));
	}

	void open(u16 x, u16 y, u16 width, u16 height, u32 parent) override
	{
		CE_UNUSED_2(x, y);

		floating_width  = width;
		floating_height = height;
		requested_width  = width;
		requested_height = height;

		surface = wl_compositor_create_surface(_wl->compositor);
		CE_ENSURE(surface != NULL);
		_wl->content_surface = surface;
		if (parent == 0 && device()->_boot_config.splash)
			_wl->splash.open(_wl->display, _wl->compositor, _wl->subcompositor, _wl->shm, surface);

		wl_surface_add_listener(surface, &surface_listener, this);
	}

	void close() override
	{
		_wl->splash.close();
		destroy_toplevel_objects();
		wl_surface_destroy(surface);
		if (_wl->content_surface == surface)
			_wl->content_surface = NULL;
		surface = NULL;
	}

	void map_frame()
	{
		if (frame != NULL)
			return;

		frame = libdecor_decorate(_wl->decor.context, surface, &libdecor_frame_iface, this);
		libdecor_frame_set_app_id(frame, "org.crownengine.CrownRuntime");
		libdecor_frame_set_title(frame, floating_title[0] == '\0' ? "CrownRuntime" : floating_title);
		libdecor_frame_map(frame);
		get_toplevel_objects();
	}

	void show() override
	{
		map_frame();
		wl_display_flush(_wl->display);
	}

	void hide() override
	{
		destroy_toplevel_objects();
	}

	void commit_content_size(int width, int height, libdecor_configuration *configuration)
	{
		struct libdecor_state *state = libdecor_state_new(width, height);
		libdecor_frame_commit(frame, state, configuration);
		libdecor_state_free(state);
	}

	void resize(u16 width, u16 height) override
	{
		requested_width  = width;
		requested_height = height;

		if (frame == NULL)
			return;

		commit_content_size(width, height, NULL);

		if (libdecor_frame_is_floating(frame)) {
			floating_width  = width;
			floating_height = height;
		}

		const bool size_changed = accepted_width != width
			|| accepted_height != height
			;

		accepted_width  = width;
		accepted_height = height;
		_wl->splash.resize(width, height);

		if (size_changed)
			_wl->queue->push_resolution_event(width, height);
	}

	void move(u16 x, u16 y) override
	{
		CE_UNUSED_2(x, y);
	}

	void maximize_or_restore(bool maximize)
	{
		if (xdg_toplevel == NULL)
			return;

		if (maximize)
			xdg_toplevel_set_maximized(xdg_toplevel);
		else
			xdg_toplevel_unset_maximized(xdg_toplevel);
	}

	void minimize() override
	{
		if (xdg_toplevel == NULL)
			return;

		xdg_toplevel_set_minimized(xdg_toplevel);
	}

	void maximize() override
	{
		maximize_or_restore(true);
	}

	void restore() override
	{
		maximize_or_restore(false);
	}

	const char *title() override
	{
		return floating_title;
	}

	void set_title(const char *title) override
	{
		strncpy(floating_title, title, sizeof(floating_title) - 1);
		floating_title[sizeof(floating_title) - 1] = '\0';

		if (frame != NULL) {
			title_dirty = true;
			return;
		}

		if (xdg_toplevel != NULL)
			xdg_toplevel_set_title(xdg_toplevel, floating_title);
	}

	void show_cursor(bool show) override
	{
		_wl->cursor_visible = show;
		wayland_apply_cursor(_wl);
	}

	bool is_fullscreen() override
	{
		return _wl->fullscreen;
	}

	bool has_focus() override
	{
		return _wl->focused;
	}

	void set_fullscreen(bool full) override
	{
		if (frame != NULL) {
			if (full)
				libdecor_frame_set_fullscreen(frame, NULL);
			else
				libdecor_frame_unset_fullscreen(frame);
		} else if (xdg_toplevel != NULL) {
			if (full)
				xdg_toplevel_set_fullscreen(xdg_toplevel, NULL);
			else
				xdg_toplevel_unset_fullscreen(xdg_toplevel);
		}
	}

	void set_cursor(MouseCursor::Enum cursor) override
	{
		_wl->cursor = cursor;
		wayland_apply_cursor(_wl);
	}

	CursorMode::Enum cursor_mode() override
	{
		return _wl->cursor_mode;
	}

	bool set_cursor_mode(CursorMode::Enum mode) override
	{
		if (mode == _wl->cursor_mode)
			return true;

		if (mode == CursorMode::DISABLED) {
			if (!_wl->pointer)
				return false;

			if (!_wl->relative_pointer_manager)
				return false;

			if (!_wl->pointer_constraints)
				return false;

			if (!_wl->pointer_inside_window)
				return false;

			_wl->relative_pointer = zwp_relative_pointer_manager_v1_get_relative_pointer(_wl->relative_pointer_manager, _wl->pointer);
			zwp_relative_pointer_v1_add_listener(_wl->relative_pointer, &relative_pointer_listener, _wl);

			_wl->locked_pointer = zwp_pointer_constraints_v1_lock_pointer(_wl->pointer_constraints
				, surface
				, _wl->pointer
				, NULL
				, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT
				);
			zwp_locked_pointer_v1_add_listener(_wl->locked_pointer
				, &locked_pointer_listener
				, _wl
				);
		} else if (mode == CursorMode::NORMAL) {
			if (_wl->relative_pointer) {
				zwp_relative_pointer_v1_destroy(_wl->relative_pointer);
				_wl->relative_pointer = NULL;
			}

			if (_wl->locked_pointer) {
				zwp_locked_pointer_v1_destroy(_wl->locked_pointer);
				_wl->locked_pointer = NULL;
			}
		}

		_wl->cursor_mode = mode;
		wayland_apply_cursor(_wl);
		return true;
	}

	void *native_handle() override
	{
		map_frame();
		return (void *)(uintptr_t)surface;
	}

	void *native_handle_type() override
	{
		return (void *)(uintptr_t)bgfx::NativeWindowHandleType::Wayland;
	}

	void *native_display() override
	{
		return _wl->display;
	}

	void get_toplevel_objects()
	{
		const bool client_owned_xdg = frame == NULL;

		if (xdg_surface == NULL) {
			if (frame != NULL) {
				xdg_surface = libdecor_frame_get_xdg_surface(frame);
			} else {
				xdg_surface = xdg_wm_base_get_xdg_surface(_wl->wm_base, surface);
			}
			CE_ENSURE(xdg_surface != NULL);
			if (client_owned_xdg)
				xdg_surface_add_listener(xdg_surface, &xdg_surface_listener, _wl);
		}

		if (xdg_toplevel == NULL) {
			if (frame != NULL)
				xdg_toplevel = libdecor_frame_get_xdg_toplevel(frame);
			else
				xdg_toplevel = xdg_surface_get_toplevel(xdg_surface);
			CE_ENSURE(xdg_toplevel != NULL);
			if (client_owned_xdg)
				xdg_toplevel_add_listener(xdg_toplevel, &toplevel_listener, _wl);
		}

		if (client_owned_xdg) {
			wl_surface_commit(surface);
			wl_display_roundtrip(_wl->display);
		}
	}

	void destroy_toplevel_objects()
	{
		if (frame == NULL && xdg_toplevel) {
			xdg_toplevel_destroy(xdg_toplevel);
		}
		xdg_toplevel = NULL;

		if (frame == NULL && xdg_surface) {
			xdg_surface_destroy(xdg_surface);
		}
		xdg_surface = NULL;
		_wl->fullscreen = false;
		_wl->focused = false;
	}

	void apply_pending_state()
	{
		if (title_dirty) {
			libdecor_frame_set_title(frame, floating_title[0] == '\0' ? "CrownRuntime" : floating_title);
			title_dirty = false;
		}
	}
};

static void handle_configure(libdecor_frame *frame
	, libdecor_configuration *configuration
	, void *user_data
	)
{
	WindowWayland *window = (WindowWayland *)user_data;
	DeviceEventQueue &queue = *_wl->queue;
	int width, height;
	enum libdecor_window_state window_state;
	if (libdecor_configuration_get_window_state(configuration, &window_state)) {
		_wl->fullscreen = (window_state & LIBDECOR_WINDOW_STATE_FULLSCREEN) != 0;
		_wl->focused = (window_state & LIBDECOR_WINDOW_STATE_ACTIVE) != 0;
	}

	if (!libdecor_configuration_get_content_size(configuration, frame, &width, &height)) {
		width  = window->requested_width;
		height = window->requested_height;
	}

	const bool size_changed = window->accepted_width != width
		|| window->accepted_height != height
		;

	window->accepted_width  = width;
	window->accepted_height = height;

	window->commit_content_size(width, height, configuration);
	_wl->splash.resize(width, height);
	window->apply_pending_state();

	if (size_changed)
		queue.push_resolution_event((u16)window->accepted_width, (u16)window->accepted_height);

	if (libdecor_frame_is_floating(window->frame)) {
		window->floating_width  = width;
		window->floating_height = height;
	}
}

static void handle_close(libdecor_frame *frame, void *user_data)
{
	CE_UNUSED_2(frame, user_data);
	DeviceEventQueue &queue = *_wl->queue;

	queue.push_exit_event();
}

static void handle_commit(libdecor_frame *frame, void *user_data)
{
	CE_UNUSED_2(frame, user_data);
}

namespace window
{
	Window *create(Allocator &a)
	{
		if (s_linux_device->display_server == DisplayServer::X11)
			return CE_NEW(a, WindowX11)();
		else
			return CE_NEW(a, WindowWayland)();
	}

	void destroy(Allocator &a, Window &w)
	{
		CE_DELETE(a, &w);
	}

} // namespace window

struct DisplayXRandr : public Display
{
	void modes(Array<DisplayMode> &modes) override
	{
		int num = 0;
		XRRScreenSize *sizes = XRRConfigSizes(_x11->screen_config, &num);

		if (!sizes)
			return;

		for (int i = 0; i < num; ++i) {
			DisplayMode dm;
			dm.id     = (u32)i;
			dm.width  = sizes[i].width;
			dm.height = sizes[i].height;
			array::push_back(modes, dm);
		}
	}

	void set_mode(u32 id) override
	{
		int num = 0;
		XRRScreenSize *sizes = XRRConfigSizes(_x11->screen_config, &num);

		if (!sizes || (int)id >= num)
			return;

		XRRSetScreenConfig(_x11->display
			, _x11->screen_config
			, RootWindow(_x11->display, DefaultScreen(_x11->display))
			, (int)id
			, RR_Rotate_0
			, CurrentTime
			);
	}
};

struct DisplayWayland : public Display
{
	void modes(Array<DisplayMode> &modes) override
	{
		CE_UNUSED(modes);
	}

	void set_mode(u32 id) override
	{
		CE_UNUSED(id);
	}
};

namespace display
{
	Display *create(Allocator &a)
	{
		if (s_linux_device->display_server == DisplayServer::X11)
			return CE_NEW(a, DisplayXRandr)();
		else
			return CE_NEW(a, DisplayWayland)();
	}

	void destroy(Allocator &a, Display &d)
	{
		CE_DELETE(a, &d);
	}

} // namespace display

static bool push_event(const OsEvent &ev)
{
	return s_linux_device->_events.push(ev);
}

void open_uri(const char *uri)
{
	const char *argv[] = { "xdg-open", uri, NULL };
	Process process;
	if (process.spawn(argv) == 0)
		process.wait();
}

bool next_event(OsEvent &ev)
{
	return s_linux_device->_events.pop(ev);
}

struct InitGlobals
{
	InitGlobals()
	{
		memory_globals::init();
		task_manager_globals::init();
		profiler_globals::init();
		guid_globals::init();
	}

	~InitGlobals()
	{
		guid_globals::shutdown();
		profiler_globals::shutdown();
		task_manager_globals::shutdown();
		memory_globals::shutdown();
	}
};

void at_exit()
{
	debug::callstack_shutdown();
}

} // namespace crown

int main(int argc, char **argv)
{
	using namespace crown;

	if (debug::callstack_init() != 0)
		return EXIT_FAILURE;
	if (atexit(at_exit) != 0) {
		debug::callstack_shutdown();
		return EXIT_FAILURE;
	}

	struct sigaction act;
	// code-format off
	act.sa_handler = [](int signum) {
			switch (signum)
			{
			case SIGINT:
			case SIGTERM:
				if (device())
					device()->quit();
				break;

			case SIGABRT:
			case SIGBUS:
			case SIGFPE:
			case SIGILL:
			case SIGPIPE:
			case SIGSEGV:
			case SIGSYS:
				error::abort("Signal %d", signum);
				break;

			default:
				error::abort("Unhandled signal %d", signum);
				break;
			}
		};
	// code-format on
	sigemptyset(&act.sa_mask);
	act.sa_flags = 0;
	sigaction(SIGINT, &act, NULL);
	sigaction(SIGTERM, &act, NULL);
	sigaction(SIGABRT, &act, NULL);
	sigaction(SIGBUS, &act, NULL);
	sigaction(SIGFPE, &act, NULL);
	sigaction(SIGILL, &act, NULL);
	sigaction(SIGPIPE, &act, NULL);
	sigaction(SIGSEGV, &act, NULL);
	sigaction(SIGSYS, &act, NULL);

#if CROWN_BUILD_UNIT_TESTS
	CommandLine cl(argc, (const char **)argv);
	if (cl.has_option("run-unit-tests")) {
		return main_unit_tests();
	}
#endif

	InitGlobals m;
	CE_UNUSED(m);

	DeviceOptions opts(default_allocator(), argc, (const char **)argv);
	bool quit = false;
	int ec = opts.parse(&quit);

	if (quit)
		return ec;

#if CROWN_CAN_COMPILE
	if (ec == EXIT_SUCCESS && (opts._do_compile || opts._server)) {
		ec = main_data_compiler(opts);
		if (!opts._do_continue)
			return ec;
	}
#endif

	if (ec == EXIT_SUCCESS) {
		s_linux_device = CE_NEW(default_allocator(), LinuxDevice)(default_allocator());
		ec = s_linux_device->run(&opts);
		CE_DELETE(default_allocator(), s_linux_device);
	}

	return ec;
}

#endif // if CROWN_PLATFORM_LINUX
