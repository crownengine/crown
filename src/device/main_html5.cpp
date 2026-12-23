/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"

#if CROWN_PLATFORM_EMSCRIPTEN
#include "core/command_line.h"
#include "core/containers/array.inl"
#include "core/guid.h"
#include "core/memory/globals.h"
#include "core/memory/memory.inl"
#include "core/option.inl"
#include "core/profiler.h"
#include "core/thread/spsc_queue.inl"
#include "core/thread/task_manager.h"
#include "core/unit_tests.h"
#include "core/unit_tests.h"
#include "device/device.h"
#include "device/device_event_queue.inl"
#include "device/device_options.h"
#include "device/display.h"
#include "device/types.h"
#include "device/window.h"
#include <pthread.h>
#include <stdlib.h> // EXIT_SUCCESS etc.
#include <string.h> // memset, strcmp, strstr
#define STB_SPRINTF_IMPLEMENTATION
#define STB_SPRINTF_NOUNALIGNED
#include <stb_sprintf.h>
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/proxying.h>
#include <emscripten/stack.h>
#include <emscripten/threading.h>

#ifndef CROWN_HTML5_CANVAS_NAME
	#define CROWN_HTML5_CANVAS_NAME "canvas"
#endif

// See: https://emscripten.org/docs/api_reference/html5.h.html#callback-functions
#define EM_EVENT_STOP      true  // The handler consumed the event (calls .preventDefault()).
#define EM_EVENT_PROPAGATE false // Event not consumed (carries default browser event action).

namespace crown
{
extern PlatformData g_platform_data;

static void crown_js_request_keyboard_lock()
{
	// code-format off
	MAIN_THREAD_EM_ASM({
			if (!navigator.keyboard || !navigator.keyboard.lock || Module.crown_keyboard_lock) {
				return;
			}
			function keyboard_locked() {
				Module.crown_keyboard_lock = 'locked';
			}
			function keyboard_lock_failed() {
				Module.crown_keyboard_lock = null;
			}
			Module.crown_keyboard_lock = 'pending';
			navigator.keyboard.lock().then(keyboard_locked, keyboard_lock_failed);
		});
	// code-format on
}

#if CROWN_SOUND_OPENAL
// code-format off
EM_JS(void, crown_js_resume_audio, (void), {
	const context = AL.currentCtx?.audioCtx;
	if (context?.state === 'suspended' && navigator.userActivation?.hasBeenActive)
		context.resume();
});
EM_JS_DEPS(crown_js_resume_audio, "$AL");
// code-format on
#endif

static void sample_gamepad_data(void *user_data)
{
	CE_UNUSED(user_data);
	// Gamepad polling can grant browser user activation.
	emscripten_sample_gamepad_data();
#if CROWN_SOUND_OPENAL
	crown_js_resume_audio();
#endif
}

static void handle_user_activation()
{
#if CROWN_SOUND_OPENAL
	crown_js_resume_audio();
#endif
	crown_js_request_keyboard_lock();
}

struct PointerLockRequest
{
	enum State
	{
		IDLE,
		RAW,
		ADJUSTED
	};

	State state;
	bool cancelled;
};

// Accessed only on the browser thread.
static PointerLockRequest _pointer_lock_request = { PointerLockRequest::IDLE, false };

// code-format off
EM_JS(void, crown_js_request_pointer_lock, (int unadjusted_movement), {
	async function request_pointer_lock() {
		let unsupported = false;
		try {
			await Module.canvas.requestPointerLock({ unadjustedMovement: !!unadjusted_movement });
		} catch (error) {
			unsupported = error.name === 'NotSupportedError';
		}
		_crown_pointer_lock_done(unsupported);
	}
	request_pointer_lock();
});
// code-format on

static bool pointer_locked()
{
	EmscriptenPointerlockChangeEvent status;
	return emscripten_get_pointerlock_status(&status) == EMSCRIPTEN_RESULT_SUCCESS
		&& status.isActive
		&& strcmp(status.id, CROWN_HTML5_CANVAS_NAME) == 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE void crown_pointer_lock_done(int unsupported)
{
	if (!_pointer_lock_request.cancelled
		&& _pointer_lock_request.state == PointerLockRequest::RAW
		&& unsupported
		) {
		_pointer_lock_request.state = PointerLockRequest::ADJUSTED;
		crown_js_request_pointer_lock(false);
		return;
	}

	_pointer_lock_request.state = PointerLockRequest::IDLE;
	if (_pointer_lock_request.cancelled && pointer_locked())
		emscripten_exit_pointerlock();
}

struct CursorModeRequest
{
	CursorMode::Enum mode;
	bool accepted;
};

static void set_cursor_mode(void *user_data)
{
	CursorModeRequest &request = *(CursorModeRequest *)user_data;
	if (request.mode == CursorMode::DISABLED) {
		EmscriptenPointerlockChangeEvent status;
		request.accepted = emscripten_get_pointerlock_status(&status) == EMSCRIPTEN_RESULT_SUCCESS;
		if (!request.accepted)
			return;

		_pointer_lock_request.cancelled = false;
		if (_pointer_lock_request.state != PointerLockRequest::IDLE || pointer_locked())
			return;

		_pointer_lock_request.state = PointerLockRequest::RAW;
		crown_js_request_pointer_lock(true);
	} else if (request.mode == CursorMode::NORMAL) {
		_pointer_lock_request.cancelled = true;
		if (pointer_locked())
			emscripten_exit_pointerlock();
	}
}

static bool crown_js_has_focus()
{
	// code-format off
	return MAIN_THREAD_EM_ASM_INT({
			return document.hasFocus() && !document.hidden;
		}) != 0;
	// code-format on
}

static void remove_event_listeners(void *user_data)
{
	CE_UNUSED(user_data);
	emscripten_html5_remove_all_event_listeners();
}

void splash_progress(u32 completed, u32 total)
{
	// code-format off
	MAIN_THREAD_ASYNC_EM_ASM({
			if (Module['onSplashProgress'])
				Module['onSplashProgress']($0, $1);
		}, completed, total);
	// code-format on
}

void open_uri(const char *uri)
{
	// code-format off
	MAIN_THREAD_EM_ASM({
			window.open(UTF8ToString($0), "_blank");
		}, uri);
	// code-format on
}

extern "C" EMSCRIPTEN_KEEPALIVE char *crown_user_agent_allocate(u32 size)
{
	g_platform_data._user_agent = (char *)default_allocator().allocate(size);
	return g_platform_data._user_agent;
}

// code-format off
EM_JS(void, crown_js_user_agent, (void), {
	const user_agent = typeof navigator !== 'undefined' && navigator.userAgent;
	if (!user_agent)
		return;

	const size = lengthBytesUTF8(user_agent) + 1;
	const destination = _crown_user_agent_allocate(size);
	stringToUTF8(user_agent, Number(destination), size);
});
// code-format on
EM_JS_DEPS(crown_js_user_agent, "$lengthBytesUTF8,$stringToUTF8");

static const char *s_cursor_name[] =
{
	"default",   // MouseCursor::ARROW
	"pointer",   // MouseCursor::HAND
	"text",      // MouseCursor::TEXT_INPUT
	"nw-resize", // MouseCursor::CORNER_TOP_LEFT
	"ne-resize", // MouseCursor::CORNER_TOP_RIGHT
	"sw-resize", // MouseCursor::CORNER_BOTTOM_LEFT
	"se-resize", // MouseCursor::CORNER_BOTTOM_RIGHT
	"ew-resize", // MouseCursor::SIZE_HORIZONTAL
	"ns-resize", // MouseCursor::SIZE_VERTICAL
	"wait"       // MouseCursor::WAIT
};
CE_STATIC_ASSERT(countof(s_cursor_name) == MouseCursor::COUNT);

struct WindowEmscripten : public Window
{
	MouseCursor::Enum _cursor;
	bool _cursor_visible;

	WindowEmscripten()
		: _cursor(MouseCursor::ARROW)
		, _cursor_visible(true)
	{
	}

	void open(u16 x, u16 y, u16 width, u16 height, u32 parent) override
	{
		CE_UNUSED_5(x, y, width, height, parent);
	}

	void close() override
	{
		const bool success = emscripten_proxy_sync(emscripten_proxy_get_system_queue()
			, emscripten_main_runtime_thread_id()
			, remove_event_listeners
			, NULL
			);
		CE_ENSURE(success);
		CE_UNUSED(success);
	}

	void show() override
	{
	}

	void hide() override
	{
	}

	void resize(u16 width, u16 height) override
	{
		CE_UNUSED_2(width, height);
	}

	void move(u16 x, u16 y) override
	{
		CE_UNUSED_2(x, y);
	}

	void minimize() override
	{
	}

	void maximize() override
	{
	}

	void restore() override
	{
	}

	const char *title() override
	{
		return NULL;
	}

	void set_title(const char *title) override
	{
		CE_UNUSED(title);
	}

	void apply_cursor()
	{
		// code-format off
		MAIN_THREAD_EM_ASM({
				Module.canvas.style.cursor = UTF8ToString($0);
			}, _cursor_visible ? s_cursor_name[_cursor] : "none");
		// code-format on
	}

	void show_cursor(bool show) override
	{
		_cursor_visible = show;
		apply_cursor();
	}

	f32 pixel_density() override;

	bool is_fullscreen() override;

	bool has_focus() override;

	void set_fullscreen(bool fullscreen) override
	{
		if (fullscreen)
			emscripten_request_fullscreen("#" CROWN_HTML5_CANVAS_NAME, true);
		else
			emscripten_exit_fullscreen();
	}

	void set_cursor(MouseCursor::Enum cursor) override
	{
		_cursor = cursor;
		if (_cursor_visible)
			apply_cursor();
	}

	CursorMode::Enum cursor_mode() override
	{
		return pointer_locked() ? CursorMode::DISABLED : CursorMode::NORMAL;
	}

	bool set_cursor_mode(CursorMode::Enum mode) override
	{
		CursorModeRequest request = { mode, true };
		const bool success = emscripten_proxy_sync(emscripten_proxy_get_system_queue()
			, emscripten_main_runtime_thread_id()
			, crown::set_cursor_mode
			, &request
			);
		return success && request.accepted;
	}

	void *native_handle() override
	{
		return (void *)"#" CROWN_HTML5_CANVAS_NAME;
	}

	void *native_handle_type() override
	{
		return (void *)(uintptr_t)bgfx::NativeWindowHandleType::Default;
	}

	void *native_display() override
	{
		return NULL;
	}
};

namespace window
{
	Window *create(Allocator &a)
	{
		return CE_NEW(a, WindowEmscripten)();
	}

	void destroy(Allocator &a, Window &w)
	{
		CE_DELETE(a, &w);
	}

} // namespace window

struct DisplayEmscripten : public Display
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
		return CE_NEW(a, DisplayEmscripten)();
	}

	void destroy(Allocator &a, Display &d)
	{
		CE_DELETE(a, &d);
	}

} // namespace display

struct EmKeyInfo
{
	const char *key;
	KeyboardButton::Enum kb;
};

static const EmKeyInfo em_key_info[] =
{
	{ "Backspace",      KeyboardButton::BACKSPACE       },
	{ "Tab",            KeyboardButton::TAB             },
	{ "Space",          KeyboardButton::SPACE           },
	{ "Escape",         KeyboardButton::ESCAPE          },
	{ "Enter",          KeyboardButton::ENTER           },
	{ "F1",             KeyboardButton::F1              },
	{ "F2",             KeyboardButton::F2              },
	{ "F3",             KeyboardButton::F3              },
	{ "F4",             KeyboardButton::F4              },
	{ "F5",             KeyboardButton::F5              },
	{ "F6",             KeyboardButton::F6              },
	{ "F7",             KeyboardButton::F7              },
	{ "F8",             KeyboardButton::F8              },
	{ "F9",             KeyboardButton::F9              },
	{ "F10",            KeyboardButton::F10             },
	{ "F11",            KeyboardButton::F11             },
	{ "F12",            KeyboardButton::F12             },
	{ "Home",           KeyboardButton::HOME            },
	{ "ArrowLeft",      KeyboardButton::LEFT            },
	{ "ArrowUp",        KeyboardButton::UP              },
	{ "ArrowRight",     KeyboardButton::RIGHT           },
	{ "ArrowDown",      KeyboardButton::DOWN            },
	{ "PageUp",         KeyboardButton::PAGE_UP         },
	{ "PageDown",       KeyboardButton::PAGE_DOWN       },
	{ "Insert",         KeyboardButton::INS             },
	{ "Delete",         KeyboardButton::DEL             },
	{ "End",            KeyboardButton::END             },
	{ "PrintScreen",    KeyboardButton::PRINT_SCREEN    },
	{ "ScrollLock",     KeyboardButton::SCROLL_LOCK     },
	{ "Pause",          KeyboardButton::BREAK           },
	{ "ShiftLeft",      KeyboardButton::SHIFT_LEFT      },
	{ "ShiftRight",     KeyboardButton::SHIFT_RIGHT     },
	{ "ControlLeft",    KeyboardButton::CTRL_LEFT       },
	{ "ControlRight",   KeyboardButton::CTRL_RIGHT      },
	{ "CapsLock",       KeyboardButton::CAPS_LOCK       },
	{ "AltLeft",        KeyboardButton::ALT_LEFT        },
	{ "AltRight",       KeyboardButton::ALT_RIGHT       },
	{ "OSLeft",         KeyboardButton::SUPER_LEFT      },
	{ "OSRight",        KeyboardButton::SUPER_RIGHT     },
	{ "NumLock",        KeyboardButton::NUM_LOCK        },
	{ "NumpadEnter",    KeyboardButton::NUMPAD_ENTER    },
	{ "NumpadDelete",   KeyboardButton::NUMPAD_DELETE   },
	{ "NumpadMultiply", KeyboardButton::NUMPAD_MULTIPLY },
	{ "NumpadAdd",      KeyboardButton::NUMPAD_ADD      },
	{ "NumpadSubtract", KeyboardButton::NUMPAD_SUBTRACT },
	{ "NumpadDivide",   KeyboardButton::NUMPAD_DIVIDE   },
	{ "Numpad0",        KeyboardButton::NUMPAD_0        },
	{ "Numpad1",        KeyboardButton::NUMPAD_1        },
	{ "Numpad2",        KeyboardButton::NUMPAD_2        },
	{ "Numpad3",        KeyboardButton::NUMPAD_3        },
	{ "Numpad4",        KeyboardButton::NUMPAD_4        },
	{ "Numpad5",        KeyboardButton::NUMPAD_5        },
	{ "Numpad6",        KeyboardButton::NUMPAD_6        },
	{ "Numpad7",        KeyboardButton::NUMPAD_7        },
	{ "Numpad8",        KeyboardButton::NUMPAD_8        },
	{ "Numpad9",        KeyboardButton::NUMPAD_9        },
	{ "Digit0",         KeyboardButton::NUMBER_0        },
	{ "Digit1",         KeyboardButton::NUMBER_1        },
	{ "Digit2",         KeyboardButton::NUMBER_2        },
	{ "Digit3",         KeyboardButton::NUMBER_3        },
	{ "Digit4",         KeyboardButton::NUMBER_4        },
	{ "Digit5",         KeyboardButton::NUMBER_5        },
	{ "Digit6",         KeyboardButton::NUMBER_6        },
	{ "Digit7",         KeyboardButton::NUMBER_7        },
	{ "Digit8",         KeyboardButton::NUMBER_8        },
	{ "Digit9",         KeyboardButton::NUMBER_9        },
	{ "Backquote",      KeyboardButton::BACKTICK        },
	{ "Minus",          KeyboardButton::MINUS           },
	{ "Equal",          KeyboardButton::EQUAL           },
	{ "BracketLeft",    KeyboardButton::OPEN_BRACKET    },
	{ "BracketRight",   KeyboardButton::CLOSE_BRACKET   },
	{ "Backslash",      KeyboardButton::BACKSLASH       },
	{ "Semicolon",      KeyboardButton::SEMICOLON       },
	{ "Quote",          KeyboardButton::QUOTE           },
	{ "Comma",          KeyboardButton::COMMA           },
	{ "Period",         KeyboardButton::PERIOD          },
	{ "Slash",          KeyboardButton::SLASH           },
	{ "KeyA",           KeyboardButton::A               },
	{ "KeyB",           KeyboardButton::B               },
	{ "KeyC",           KeyboardButton::C               },
	{ "KeyD",           KeyboardButton::D               },
	{ "KeyE",           KeyboardButton::E               },
	{ "KeyF",           KeyboardButton::F               },
	{ "KeyG",           KeyboardButton::G               },
	{ "KeyH",           KeyboardButton::H               },
	{ "KeyI",           KeyboardButton::I               },
	{ "KeyJ",           KeyboardButton::J               },
	{ "KeyK",           KeyboardButton::K               },
	{ "KeyL",           KeyboardButton::L               },
	{ "KeyM",           KeyboardButton::M               },
	{ "KeyN",           KeyboardButton::N               },
	{ "KeyO",           KeyboardButton::O               },
	{ "KeyP",           KeyboardButton::P               },
	{ "KeyQ",           KeyboardButton::Q               },
	{ "KeyR",           KeyboardButton::R               },
	{ "KeyS",           KeyboardButton::S               },
	{ "KeyT",           KeyboardButton::T               },
	{ "KeyU",           KeyboardButton::U               },
	{ "KeyV",           KeyboardButton::V               },
	{ "KeyW",           KeyboardButton::W               },
	{ "KeyX",           KeyboardButton::X               },
	{ "KeyY",           KeyboardButton::Y               },
	{ "KeyZ",           KeyboardButton::Z               }
};

static KeyboardButton::Enum keyboard_button_from_code(const char *code)
{
	for (u32 ii = 0; ii < countof(em_key_info); ++ii) {
		if (strcmp(em_key_info[ii].key, code) == 0)
			return em_key_info[ii].kb;
	}

	return KeyboardButton::COUNT;
}

struct EmJoypadButtonInfo
{
	u8 gb;
	JoypadButton::Enum jb;
};

static const EmJoypadButtonInfo em_joypad_button_info[] =
{
	{ 12, JoypadButton::UP             },
	{ 13, JoypadButton::DOWN           },
	{ 14, JoypadButton::LEFT           },
	{ 15, JoypadButton::RIGHT          },
	{ 9,  JoypadButton::START          },
	{ 8,  JoypadButton::BACK           },
	{ 16, JoypadButton::GUIDE          },
	{ 10, JoypadButton::THUMB_LEFT     },
	{ 11, JoypadButton::THUMB_RIGHT    },
	{ 4,  JoypadButton::SHOULDER_LEFT  },
	{ 5,  JoypadButton::SHOULDER_RIGHT },
	{ 0,  JoypadButton::A              },
	{ 1,  JoypadButton::B              }
};

static bool push_event(const OsEvent &ev);
struct EmscriptenDevice;

struct Joypad
{
	struct State
	{
		bool connected;
		u16 button_state;
		s16 lx, ly, lz;
		s16 rx, ry, rz;
	};

	DeviceEventQueue *_queue;
	EmscriptenDevice *_device;
	State _state[CROWN_MAX_JOYPADS];

	explicit Joypad(DeviceEventQueue &queue, EmscriptenDevice &device);

	static s16 axis(f32 value)
	{
		const f32 clamped = clamp(value, -1.0f, 1.0f);
		return (s16)(clamped * (f32)INT16_MAX);
	}

	static f32 trigger_normalize(f32 value)
	{
		// Triggers are exposed on [0; 1] or [-1; 1] depending on browser/controller mapping.
		return clamp(value < 0.0f ? (value + 1.0f) * 0.5f : value, 0.0f, 1.0f);
	}

	static s16 trigger(f32 value)
	{
		const f32 clamped = clamp(value, 0.0f, 1.0f);
		return (s16)(clamped * (f32)INT16_MAX);
	}

	static bool button_pressed(const EmscriptenGamepadEvent &event, u8 button)
	{
		return button < event.numButtons
			&& (event.digitalButton[button] || event.analogButton[button] > 0.5);
	}

	static f32 trigger_value(const EmscriptenGamepadEvent &event, u8 axis_0, u8 axis_1, u8 button)
	{
		const bool has_axis_0 = axis_0 < event.numAxes;
		const bool has_axis_1 = axis_1 < event.numAxes;
		if (has_axis_0 || has_axis_1) {
			const f32 axis_0_value = has_axis_0 ? trigger_normalize((f32)event.axis[axis_0]) : 0.0f;
			const f32 axis_1_value = has_axis_1 ? trigger_normalize((f32)event.axis[axis_1]) : 0.0f;
			return max(axis_0_value, axis_1_value);
		}

		if (button < event.numButtons) {
			const f32 analog = clamp((f32)event.analogButton[button], 0.0f, 1.0f);
			if (analog > 0.0f || !event.digitalButton[button])
				return analog;
			return 1.0f;
		}

		return 0.0f;
	}

	void xy_buttons(u8 &x_button, u8 &y_button) const;

	static EM_BOOL callback(int event_type, const EmscriptenGamepadEvent *event, void *user_data)
	{
		Joypad *joypad = (Joypad *)user_data;
		const int ii = event->index;
		if (ii < 0 || ii >= CROWN_MAX_JOYPADS)
			return EM_EVENT_PROPAGATE;

		if (event_type == EMSCRIPTEN_EVENT_GAMEPADCONNECTED) {
			if (!joypad->_state[ii].connected) {
				joypad->_state[ii].connected = true;
				joypad->_queue->push_status_event(InputDeviceType::JOYPAD, ii, true);
			}
			return EM_EVENT_STOP;
		}

		if (event_type == EMSCRIPTEN_EVENT_GAMEPADDISCONNECTED) {
			if (joypad->_state[ii].connected) {
				memset(&joypad->_state[ii], 0, sizeof(joypad->_state[ii]));
				joypad->_queue->push_status_event(InputDeviceType::JOYPAD, ii, false);
			}
			return EM_EVENT_STOP;
		}

		return EM_EVENT_PROPAGATE;
	}

	void poll()
	{
		emscripten_proxy_sync(emscripten_proxy_get_system_queue()
			, emscripten_main_runtime_thread_id()
			, sample_gamepad_data
			, NULL
			);

		for (s8 ii = 0; ii < CROWN_MAX_JOYPADS; ++ii) {
			EmscriptenGamepadEvent event;
			memset(&event, 0, sizeof(event));

			const EMSCRIPTEN_RESULT result = emscripten_get_gamepad_status(ii, &event);
			const bool connected = result == EMSCRIPTEN_RESULT_SUCCESS && event.connected;
			State &jp = _state[ii];
			if (!connected) {
				if (jp.connected) {
					memset(&jp, 0, sizeof(jp));
					_queue->push_status_event(InputDeviceType::JOYPAD, ii, false);
				}
				continue;
			}

			if (!jp.connected) {
				jp.connected = true;
				_queue->push_status_event(InputDeviceType::JOYPAD, ii, true);
			}

			u16 button_state = 0;
			for (u32 ii = 0; ii < countof(em_joypad_button_info); ++ii) {
				const EmJoypadButtonInfo &gb = em_joypad_button_info[ii];
				if (button_pressed(event, gb.gb))
					button_state |= (u16)1 << gb.jb;
			}

			u8 x_button;
			u8 y_button;
			xy_buttons(x_button, y_button);
			if (button_pressed(event, x_button))
				button_state |= (u16)1 << JoypadButton::X;
			if (button_pressed(event, y_button))
				button_state |= (u16)1 << JoypadButton::Y;

			const u16 button_diff = button_state ^ jp.button_state;
			for (u8 jb = 0; jb < JoypadButton::COUNT; ++jb) {
				const u16 mask = (u16)1 << jb;
				if (button_diff & mask) {
					_queue->push_button_event(InputDeviceType::JOYPAD
						, ii
						, jb
						, (button_state & mask) != 0
						);
				}
			}
			jp.button_state = button_state;

			const u8 stick_axis_x[] = { 0, 2 };
			const u8 stick_axis_y[] = { 1, 3 };
			const JoypadAxis::Enum stick_out_axis[] = { JoypadAxis::LEFT, JoypadAxis::RIGHT };
			s16 *stick_state_x[] = { &jp.lx, &jp.rx };
			s16 *stick_state_y[] = { &jp.ly, &jp.ry };
			for (u8 stick = 0; stick < 2; ++stick) {
				const s16 x = stick_axis_x[stick] < event.numAxes
						? axis((f32)event.axis[stick_axis_x[stick]])
						: 0;
				const s16 y = stick_axis_y[stick] < event.numAxes
						? -axis((f32)event.axis[stick_axis_y[stick]])
						: 0;
				if (x != *stick_state_x[stick] || y != *stick_state_y[stick]) {
					*stick_state_x[stick] = x;
					*stick_state_y[stick] = y;
					_queue->push_axis_event(InputDeviceType::JOYPAD
						, ii
						, stick_out_axis[stick]
						, x
						, y
						, 0
						);
				}
			}

			const u8 trigger_axis_0[] = { 4, 5 };
			const u8 trigger_axis_1[] = { 6, 7 };
			const u8 trigger_button[] = { 6, 7 };
			const JoypadAxis::Enum trigger_out_axis[] = { JoypadAxis::TRIGGER_LEFT, JoypadAxis::TRIGGER_RIGHT };
			s16 *trigger_state[] = { &jp.lz, &jp.rz };
			for (u8 trigger_id = 0; trigger_id < 2; ++trigger_id) {
				const s16 z = trigger(trigger_value(event
					, trigger_axis_0[trigger_id]
					, trigger_axis_1[trigger_id]
					, trigger_button[trigger_id]
					));
				if (z != *trigger_state[trigger_id]) {
					*trigger_state[trigger_id] = z;
					_queue->push_axis_event(InputDeviceType::JOYPAD
						, ii
						, trigger_out_axis[trigger_id]
						, 0
						, 0
						, z
						);
				}
			}
		}
	}
};

struct EmscriptenDevice
{
	SPSCQueue<OsEvent, CROWN_MAX_OS_EVENTS> _events;
	DeviceEventQueue _queue;
	s32 _touch_pointer_ids[TouchButton::COUNT];
	f32 _pixel_density;
	bool _pointer_locked;
	bool _fullscreen;
	bool _focused;
	bool _is_firefox;
	bool _joypad_polled;
	Joypad _joypad;

	explicit EmscriptenDevice(Allocator &a)
		: _events(a)
		, _queue(push_event)
		, _pixel_density(1.0f)
		, _pointer_locked(false)
		, _fullscreen(false)
		, _focused(false)
		, _is_firefox(g_platform_data._user_agent && strstr(g_platform_data._user_agent, "Firefox/"))
		, _joypad_polled(false)
		, _joypad(_queue, *this)
	{
		for (u32 i = 0; i < TouchButton::COUNT; ++i)
			_touch_pointer_ids[i] = -1;
	}

	s32 touch_pointer_index(s32 pointer_id) const
	{
		if (pointer_id < 0)
			return -1;
		for (u32 i = 0; i < TouchButton::COUNT; ++i) {
			if (_touch_pointer_ids[i] == pointer_id)
				return i;
		}
		return -1;
	}

	void release_touches()
	{
		for (u32 i = 0; i < TouchButton::COUNT; ++i) {
			if (_touch_pointer_ids[i] == -1)
				continue;
			_queue.push_button_event(InputDeviceType::TOUCHSCREEN, 0, i, false);
			_touch_pointer_ids[i] = -1;
		}
	}

	static const char *beforeunload_callback(int event_type, const void *reserved, void *user_data)
	{
		CE_UNUSED_3(event_type, reserved, user_data);
		// code-format off
		return MAIN_THREAD_EM_ASM_INT({ return Module.crown_keyboard_lock === 'locked'; })
			? NULL
			: "Leave the game?"
			;
		// code-format on
	}

	static EM_BOOL key_prevent_default_callback(int event_type, const EmscriptenKeyboardEvent *key_event, void *user_data)
	{
		CE_UNUSED(user_data);
		if (event_type == EMSCRIPTEN_EVENT_KEYDOWN)
			handle_user_activation();

		return keyboard_button_from_code(key_event->code) == KeyboardButton::COUNT
			? EM_EVENT_PROPAGATE
			: EM_EVENT_STOP
			;
	}

	static EM_BOOL mouse_prevent_default_callback(int event_type, const EmscriptenMouseEvent *event, void *user_data)
	{
		CE_UNUSED_2(event, user_data);
		if (event_type == EMSCRIPTEN_EVENT_MOUSEDOWN)
			handle_user_activation();

		return EM_EVENT_STOP;
	}

	static EM_BOOL wheel_prevent_default_callback(int event_type, const EmscriptenWheelEvent *event, void *user_data)
	{
		CE_UNUSED_3(event_type, event, user_data);
		return EM_EVENT_STOP;
	}

	static EM_BOOL touch_prevent_default_callback(int event_type, const EmscriptenTouchEvent *event, void *user_data)
	{
		CE_UNUSED_2(event, user_data);
		if (event_type == EMSCRIPTEN_EVENT_TOUCHEND)
			handle_user_activation();

		return EM_EVENT_STOP;
	}

	static EM_BOOL key_callback(int event_type, const EmscriptenKeyboardEvent *key_event, void *user_data)
	{
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;

		const KeyboardButton::Enum kb = keyboard_button_from_code(key_event->code);
		if (kb == KeyboardButton::COUNT)
			return EM_EVENT_PROPAGATE;

		switch (event_type) {
		case EMSCRIPTEN_EVENT_KEYPRESS:
		case EMSCRIPTEN_EVENT_KEYDOWN:
		case EMSCRIPTEN_EVENT_KEYUP:
			ed->_queue.push_button_event(InputDeviceType::KEYBOARD
				, 0
				, kb
				, event_type != EMSCRIPTEN_EVENT_KEYUP
				);
			return EM_EVENT_STOP;
		}

		return EM_EVENT_PROPAGATE;
	}

	static EM_BOOL mouse_callback(int event_type, const EmscriptenMouseEvent *event, void *user_data)
	{
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;

		switch (event_type) {
		case EMSCRIPTEN_EVENT_MOUSEDOWN:
		case EMSCRIPTEN_EVENT_MOUSEUP: {
			MouseButton::Enum mb;
			switch (event->button) {
			case 0: mb = MouseButton::LEFT; break;
			case 1: mb = MouseButton::MIDDLE; break;
			case 2: mb = MouseButton::RIGHT; break;
			default: mb = MouseButton::COUNT; break;
			}

			ed->_queue.push_button_event(InputDeviceType::MOUSE
				, 0
				, mb
				, event_type == EMSCRIPTEN_EVENT_MOUSEDOWN
				);
			return EM_EVENT_STOP;
		}

		case EMSCRIPTEN_EVENT_MOUSEMOVE:
			if (!ed->_pointer_locked) {
				ed->_queue.push_axis_event(InputDeviceType::MOUSE
					, 0
					, MouseAxis::CURSOR
					, (s16)event->targetX
					, (s16)event->targetY
					, 0
					);
			}

			ed->_queue.push_axis_event(InputDeviceType::MOUSE
				, 0
				, MouseAxis::CURSOR_DELTA
				, (s16)event->movementX
				, (s16)event->movementY
				, 0
				);
			return EM_EVENT_STOP;
		}

		return EM_EVENT_PROPAGATE;
	}

	static EM_BOOL wheel_callback(int event_type, const EmscriptenWheelEvent *event, void *user_data)
	{
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;

		if (event_type == EMSCRIPTEN_EVENT_WHEEL) {
			ed->_queue.push_axis_event(InputDeviceType::MOUSE
				, 0
				, MouseAxis::WHEEL
				, event->deltaX > 0.0 ? -1.0f : event->deltaX != 0.0 ? 1.0f : 0.0f
				, event->deltaY > 0.0 ? -1.0f : event->deltaY != 0.0 ? 1.0f : 0.0f
				, event->deltaZ > 0.0 ? -1.0f : event->deltaZ != 0.0 ? 1.0f : 0.0f
				);
			return EM_EVENT_STOP;
		}

		return EM_EVENT_PROPAGATE;
	}

	static EM_BOOL touch_callback(int event_type, const EmscriptenTouchEvent *event, void *user_data)
	{
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;
		if (event_type == EMSCRIPTEN_EVENT_TOUCHCANCEL) {
			ed->release_touches();
			return EM_EVENT_STOP;
		}

		for (int i = 0; i < event->numTouches; ++i) {
			const EmscriptenTouchPoint *touch = &event->touches[i];
			if (!touch->isChanged)
				continue;

			// Touch positions are in canvas CSS pixels.
			const s32 index = ed->touch_pointer_index(touch->identifier);
			switch (event_type) {
			case EMSCRIPTEN_EVENT_TOUCHSTART:
				if (touch->identifier < 0 || index != -1)
					break;
				for (u32 j = 0; j < TouchButton::COUNT; ++j) {
					if (ed->_touch_pointer_ids[j] != -1)
						continue;
					ed->_touch_pointer_ids[j] = touch->identifier;
					ed->_queue.push_axis_event(InputDeviceType::TOUCHSCREEN, 0, j, touch->targetX, touch->targetY, 0);
					ed->_queue.push_button_event(InputDeviceType::TOUCHSCREEN, 0, j, true);
					break;
				}
				break;
			case EMSCRIPTEN_EVENT_TOUCHEND:
				if (index == -1)
					break;
				ed->_queue.push_axis_event(InputDeviceType::TOUCHSCREEN, 0, index, touch->targetX, touch->targetY, 0);
				ed->_queue.push_button_event(InputDeviceType::TOUCHSCREEN, 0, index, false);
				ed->_touch_pointer_ids[index] = -1;
				break;
			case EMSCRIPTEN_EVENT_TOUCHMOVE:
				if (index != -1)
					ed->_queue.push_axis_event(InputDeviceType::TOUCHSCREEN, 0, index, touch->targetX, touch->targetY, 0);
				break;
			default:
				return EM_EVENT_PROPAGATE;
			}
		}
		return EM_EVENT_STOP;
	}

	static EM_BOOL focus_callback(int event_type, const EmscriptenFocusEvent *event, void *user_data)
	{
		CE_UNUSED_2(event_type, event);
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;
		ed->_focused = crown_js_has_focus();
		if (!ed->_focused)
			ed->release_touches();
		return EM_EVENT_PROPAGATE;
	}

	static EM_BOOL visibilitychange_callback(int event_type, const EmscriptenVisibilityChangeEvent *event, void *user_data)
	{
		CE_UNUSED_2(event_type, event);
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;
		ed->_focused = crown_js_has_focus();
		if (!ed->_focused)
			ed->release_touches();
		return EM_EVENT_PROPAGATE;
	}

	static EM_BOOL pointerlockchange_callback(int event_type, const EmscriptenPointerlockChangeEvent *event, void *user_data)
	{
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;

		if (event_type == EMSCRIPTEN_EVENT_POINTERLOCKCHANGE) {
			ed->_pointer_locked = event->isActive;
			return EM_EVENT_STOP;
		}

		return EM_EVENT_PROPAGATE;
	}

	static EM_BOOL fullscreenchange_callback(int event_type, const EmscriptenFullscreenChangeEvent *event, void *user_data)
	{
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;

		if (event_type == EMSCRIPTEN_EVENT_FULLSCREENCHANGE) {
			ed->_fullscreen = event->isFullscreen;
			return EM_EVENT_STOP;
		}

		return EM_EVENT_PROPAGATE;
	}

	static u16 canvas_dimension(f64 size)
	{
		return u16(clamp(size + 0.5, 1.0, f64(UINT16_MAX)));
	}

	void push_canvas_resolution()
	{
		f64 width;
		f64 height;
		if (emscripten_get_element_css_size("#" CROWN_HTML5_CANVAS_NAME, &width, &height) != EMSCRIPTEN_RESULT_SUCCESS
			|| width <= 0.0 || height <= 0.0)
			return;

		_pixel_density = f32(emscripten_get_device_pixel_ratio());
		_queue.push_resolution_event(canvas_dimension(width * _pixel_density), canvas_dimension(height * _pixel_density));
	}

	static EM_BOOL resize_callback(int event_type, const EmscriptenUiEvent *event, void *user_data)
	{
		CE_UNUSED_2(event_type, event);
		EmscriptenDevice *ed = (EmscriptenDevice *)user_data;
		ed->push_canvas_resolution();
		return EM_EVENT_STOP;
	}

	int run(DeviceOptions *opts)
	{
		emscripten_set_beforeunload_callback(NULL, EmscriptenDevice::beforeunload_callback);

		// Browser default actions must be suppressed synchronously on the main thread.
		emscripten_set_keypress_callback_on_thread(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, NULL, true, EmscriptenDevice::key_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_keydown_callback_on_thread(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, NULL, true, EmscriptenDevice::key_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_keyup_callback_on_thread(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, NULL, true, EmscriptenDevice::key_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);

		emscripten_set_mousedown_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::mouse_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_mouseup_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::mouse_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_mousemove_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::mouse_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_wheel_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::wheel_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);

		emscripten_set_touchstart_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::touch_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_touchend_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::touch_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_touchmove_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::touch_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);
		emscripten_set_touchcancel_callback_on_thread(CROWN_HTML5_CANVAS_NAME, NULL, true, EmscriptenDevice::touch_prevent_default_callback, EM_CALLBACK_THREAD_CONTEXT_MAIN_RUNTIME_THREAD);

		// Engine-thread callbacks deliver events.
		emscripten_set_focus_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, true, EmscriptenDevice::focus_callback);
		emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, true, EmscriptenDevice::focus_callback);
		emscripten_set_visibilitychange_callback(this, true, EmscriptenDevice::visibilitychange_callback);
		_focused = crown_js_has_focus();

		emscripten_set_keypress_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, this, true, EmscriptenDevice::key_callback);
		emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, this, true, EmscriptenDevice::key_callback);
		emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, this, true, EmscriptenDevice::key_callback);

		emscripten_set_mousedown_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::mouse_callback);
		emscripten_set_mouseup_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::mouse_callback);
		emscripten_set_mousemove_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::mouse_callback);
		emscripten_set_wheel_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::wheel_callback);

		emscripten_set_touchstart_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::touch_callback);
		emscripten_set_touchend_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::touch_callback);
		emscripten_set_touchmove_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::touch_callback);
		emscripten_set_touchcancel_callback(CROWN_HTML5_CANVAS_NAME, this, true, EmscriptenDevice::touch_callback);

		emscripten_set_gamepadconnected_callback(&_joypad, true, Joypad::callback);
		emscripten_set_gamepaddisconnected_callback(&_joypad, true, Joypad::callback);

		emscripten_set_pointerlockchange_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, this, true, EmscriptenDevice::pointerlockchange_callback);
		emscripten_set_fullscreenchange_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, this, true, EmscriptenDevice::fullscreenchange_callback);

		emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, true, EmscriptenDevice::resize_callback);
		push_canvas_resolution();

		return crown::main_runtime(*opts);
	}
};

Joypad::Joypad(DeviceEventQueue &queue, EmscriptenDevice &device)
	: _queue(&queue)
	, _device(&device)
{
	memset(&_state, 0, sizeof(_state));
}

void Joypad::xy_buttons(u8 &x_button, u8 &y_button) const
{
	// Firefox reports swapped X/Y compared to Chromium.
	x_button = _device->_is_firefox ? 3 : 2;
	y_button = _device->_is_firefox ? 2 : 3;
}

static EmscriptenDevice *s_emscripten_device;

f32 WindowEmscripten::pixel_density()
{
	return s_emscripten_device->_pixel_density;
}

bool WindowEmscripten::is_fullscreen()
{
	return s_emscripten_device->_fullscreen;
}

bool WindowEmscripten::has_focus()
{
	return s_emscripten_device->_focused;
}

static bool push_event(const OsEvent &ev)
{
	return s_emscripten_device->_events.push(ev);
}

bool next_event(OsEvent &ev)
{
	if (!s_emscripten_device->_joypad_polled) {
		s_emscripten_device->_joypad.poll();
		s_emscripten_device->_joypad_polled = true;
	}

	if (s_emscripten_device->_events.pop(ev))
		return true;

	s_emscripten_device->_joypad_polled = false;
	return false;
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

static int run(int argc, char **argv)
{
	InitGlobals m;
	CE_UNUSED(m);

	DeviceOptions opts(default_allocator(), argc, (const char **)argv);
	bool quit = false;
	int ec = opts.parse(&quit);

	if (quit)
		return ec;

	if (ec == EXIT_SUCCESS) {
		crown_js_user_agent();
		// code-format off
		g_platform_data._has_animation_frame = EM_ASM_INT({
			return typeof requestAnimationFrame === 'function';
		}) != 0;
		// code-format on

		s_emscripten_device = CE_NEW(default_allocator(), EmscriptenDevice)(default_allocator());
		ec = s_emscripten_device->run(&opts);
		CE_DELETE(default_allocator(), s_emscripten_device);

		default_allocator().deallocate(g_platform_data._user_agent);
		g_platform_data._user_agent = NULL;
	}

	return ec;
}

struct MainArgs
{
	int argc;
	char **argv;
};

static void *main_thread(void *user_data)
{
	MainArgs *args = (MainArgs *)user_data;
	const int ec = run(args->argc, args->argv);
	emscripten_force_exit(ec);
	return NULL;
}

} // namespace crown

int main(int argc, char **argv)
{
	using namespace crown;

#if CROWN_BUILD_UNIT_TESTS
	CommandLine cl(argc, (const char **)argv);
	if (cl.has_option("run-unit-tests")) {
		return main_unit_tests();
	}
#endif

	static MainArgs args = { argc, argv };
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attr, emscripten_stack_get_base() - emscripten_stack_get_end());
	emscripten_pthread_attr_settransferredcanvases(&attr, "#" CROWN_HTML5_CANVAS_NAME);
	pthread_t thread;
	const int err = pthread_create(&thread, &attr, main_thread, &args);
	pthread_attr_destroy(&attr);
	if (err != 0)
		return err;

	emscripten_exit_with_live_runtime();
}

#endif // if CROWN_PLATFORM_LINUX
