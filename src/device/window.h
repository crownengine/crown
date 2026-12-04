/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "core/memory/types.h"
#include "core/types.h"

namespace crown
{
/// Mouse cursor.
///
/// @ingroup Device
struct MouseCursor
{
	enum Enum
	{
		ARROW,
		HAND,
		TEXT_INPUT,
		CORNER_TOP_LEFT,
		CORNER_TOP_RIGHT,
		CORNER_BOTTOM_LEFT,
		CORNER_BOTTOM_RIGHT,
		SIZE_HORIZONTAL,
		SIZE_VERTICAL,
		WAIT,

		COUNT
	};
};

/// Cursor Mode
///
/// @ingroup Device
struct CursorMode
{
	enum Enum
	{
		NORMAL,
		DISABLED,

		COUNT
	};
};

/// Window interface.
///
/// @ingroup Device
struct Window
{
	///
	virtual ~Window()
	{
	}

	/// Opens the window.
	virtual void open(u16 x, u16 y, u16 width, u16 height, u32 parent) = 0;

	/// Closes the window.
	virtual void close() = 0;

	/// Shows the window.
	virtual void show() = 0;

	/// Hides the window.
	virtual void hide() = 0;

	/// Resizes the window to @a width and @a height.
	virtual void resize(u16 width, u16 height) = 0;

	/// Moves the window to @a x and @a y.
	virtual void move(u16 x, u16 y) = 0;

	/// Minimizes the window.
	virtual void minimize() = 0;

	/// Maximizes the window.
	virtual void maximize() = 0;

	/// Restores the window.
	virtual void restore() = 0;

	/// Returns the title of the window.
	virtual const char *title() = 0;

	/// Sets the title of the window.
	virtual void set_title(const char *title) = 0;

	/// Sets whether to @a show the cursor.
	virtual void show_cursor(bool show) = 0;

	/// Returns the number of backbuffer pixels per window coordinate unit.
	virtual f32 pixel_density()
	{
		return 1.0f;
	}

	/// Returns whether the window is fullscreen.
	virtual bool is_fullscreen() = 0;

	/// Returns whether the window has focus.
	virtual bool has_focus() = 0;

	/// Sets whether the window is @a fullscreen.
	virtual void set_fullscreen(bool fullscreen) = 0;

	/// Sets the mouse @a cursor on this window. Setting the mode to
	virtual void set_cursor(MouseCursor::Enum cursor) = 0;

	/// Returns the current mouse cursor mode.
	virtual CursorMode::Enum cursor_mode() = 0;

	/// Sets the mouse cursor @a mode on this window.
	/// CursorMode::DISABLED hides the cursor and automatically re-centers it
	/// every time it is moved.
	virtual bool set_cursor_mode(CursorMode::Enum mode) = 0;

	/// Returns the native window handle or NULL if the platform does not support it.
	virtual void *native_handle() = 0;

	/// Return the type of the native window handle.
	virtual void *native_handle_type() = 0;

	/// Returns the native display handle or NULL if the platform does not support it.
	virtual void *native_display() = 0;
};

/// Functions to manipulate Window
///
/// @ingroup Device
namespace window
{
	/// Creates a new window.
	Window *create(Allocator &a);

	/// Destroys the window @a w.
	void destroy(Allocator &a, Window &w);

} // namespace window

} // namespace crown
