/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public class InputUint32 : InputField
{
	public const int DRAG_ACTIVATION_INTERVAL_MS = 1;
	public const int DRAG_UPDATE_INTERVAL_MS = 8;
	public const double DRAG_ACTIVATION_MARGIN = 5.0;

	public bool _inconsistent;
	public uint32 _min;
	public uint32 _max;
	public uint32 _value;
	public Gtk.Entry _entry;
	public Gtk.Widget _drag_widget;
	public Gtk.Overlay _overlay;
	public Gtk.EventControllerKey _controller_key;
	public Gtk.EventControllerMotion _controller_motion;
#if !CROWN_GTK3
	public Gtk.EventControllerFocus _controller_focus;
#endif
	public Gtk.GestureSingle _gesture_click;

	public InfiniteDragController _drag;
	public uint32 _drag_start_value;
	public double _drag_offset;
	public bool _resetting_click_gesture;

	public override void set_inconsistent(bool inconsistent)
	{
		if (_inconsistent != inconsistent) {
			_inconsistent = inconsistent;
			_entry.text = inconsistent ? INCONSISTENT_LABEL : _value.to_string();
		}
	}

	public override bool is_inconsistent()
	{
		return _inconsistent;
	}

	public override GLib.Value union_value()
	{
		return this.value;
	}

	public override void set_union_value(GLib.Value v)
	{
		this.value = (uint32)v;
	}

	public uint32 value
	{
		get
		{
			return _value;
		}
		set
		{
			set_value_safe(value);
		}
	}

	public InputUint32(uint32 val, uint32 min, uint32 max)
	{
		_entry = new Gtk.Entry();
		_entry.input_purpose = Gtk.InputPurpose.DIGITS;
		_entry.set_width_chars(0);
		_entry.editable = false;
		_entry.activate.connect(on_activate);
#if CROWN_GTK3
		_entry.notify["is-focus"].connect(on_focus_changed);
#else
		_controller_focus = new Gtk.EventControllerFocus();
		_controller_focus.enter.connect(on_focus_in);
		_controller_focus.leave.connect(on_focus_out);
		_entry.add_controller(_controller_focus);
#endif

#if CROWN_GTK3
		Gtk.EventBox event_box = new Gtk.EventBox();
		event_box.can_focus = false;
		event_box.set_visible_window(false);
		_drag_widget = event_box;
		_entry.get_style_context().add_class("label-button");
#else
		_drag_widget = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
		_entry.add_css_class("label-button");
#endif
		_drag = new InfiniteDragController(_drag_widget);
		_drag.activation_margin = DRAG_ACTIVATION_MARGIN;
		_drag.activation_poll_ms = DRAG_ACTIVATION_INTERVAL_MS;
		_drag.update_interval_ms = DRAG_UPDATE_INTERVAL_MS;
		_drag.axis_mode = InfiniteDragController.Axis.X;
		_drag.cancel_button = Gdk.BUTTON_SECONDARY;
		_drag.preserve_legacy_events = true; // let GTK observe the matching primary-button release
		_drag.drag_started.connect(on_drag_started);
		_drag.drag_delta.connect(on_drag_delta);
		_drag.drag_committed.connect(on_drag_committed);
		_drag.drag_cancelled.connect(on_drag_cancelled);
		_drag.drag_finished.connect(on_drag_finished);
		_drag.release_detected_externally.connect(reset_click_gesture_after_sampler_release);

		_overlay = new Gtk.Overlay();
#if CROWN_GTK3
		_overlay.add(_entry);
#else
		_overlay.set_child(_entry);
#endif
		_overlay.add_overlay(_drag_widget);

		_inconsistent = false;
		_min = min;
		_max = max;

		_value = val.clamp(_min, _max);
		_entry.text = _value.to_string();

#if CROWN_GTK3
		_gesture_click = new Gtk.GestureMultiPress(_drag_widget);
		((Gtk.GestureMultiPress)_gesture_click).pressed.connect(on_button_pressed);
		((Gtk.GestureMultiPress)_gesture_click).released.connect(on_button_released);
		((Gtk.GestureMultiPress)_gesture_click).cancel.connect(on_gesture_cancelled);
#else
		_gesture_click = new Gtk.GestureClick();
		((Gtk.GestureClick)_gesture_click).pressed.connect(on_button_pressed);
		((Gtk.GestureClick)_gesture_click).released.connect(on_button_released);
		((Gtk.GestureClick)_gesture_click).cancel.connect(on_gesture_cancelled);
		_drag_widget.add_controller(_gesture_click);
#endif
		_gesture_click.set_button(Gdk.BUTTON_PRIMARY);

#if CROWN_GTK3
		_controller_key = new Gtk.EventControllerKey(_entry);
#else
		_controller_key = new Gtk.EventControllerKey();
		_entry.add_controller(_controller_key);
#endif
		_controller_key.key_pressed.connect(on_key_pressed);

#if CROWN_GTK3
		_controller_motion = new Gtk.EventControllerMotion(_drag_widget);
#else
		_controller_motion = new Gtk.EventControllerMotion();
		_drag_widget.add_controller(_controller_motion);
#endif
		_controller_motion.enter.connect(on_enter);
		_controller_motion.leave.connect(on_leave);

#if CROWN_GTK3
		_entry.scroll_event.connect(on_scroll_event);
#endif

#if CROWN_GTK3
		this.add(_overlay);
#else
		this.set_child(_overlay);
#endif
	}

	public void clear_focus()
	{
#if CROWN_GTK3
		var window = get_toplevel() as Gtk.Window;
		if (window != null && window.get_focus() != null)
			window.set_focus(null);
#else
		Gtk.Root? root = this.get_root();
		if (root != null && root.get_focus() != null)
			root.set_focus(null);
#endif
	}

	public bool on_scroll_event()
	{
		// Consume the event to avoid GTK changing values when scrolling over the widget.
		GLib.Signal.stop_emission_by_name(_entry, "scroll-event");
		return Gdk.EVENT_PROPAGATE;
	}

	public bool on_key_pressed(uint keyval, uint keycode, Gdk.ModifierType state)
	{
		if (keyval != Gdk.Key.Escape || !_entry.editable)
			return Gdk.EVENT_PROPAGATE;

		_entry.text = _inconsistent ? "" : _value.to_string();

		clear_focus();

		return Gdk.EVENT_STOP;
	}

	public void on_button_pressed(int n_press, double x, double y)
	{
		clear_focus();

		_drag_start_value = _value;
		_drag_offset = 0.0;
		_drag.start();
	}

	public void on_button_released(int n_press, double x, double y)
	{
		_drag.release();
	}

	public void on_gesture_cancelled(Gdk.EventSequence? sequence)
	{
		if (_resetting_click_gesture)
			return;

		_drag.cancel();
	}

	public void reset_click_gesture_after_sampler_release()
	{
		_resetting_click_gesture = true;
		_gesture_click.reset();
		_resetting_click_gesture = false;
	}

	public void on_enter()
	{
		if (_drag.dragging)
			return;

		set_drag_cursor("ew-resize");
	}

	public void on_leave()
	{
		if (_drag.dragging)
			return;

		set_drag_cursor("default");
	}

	public void set_drag_cursor(string name)
	{
#if CROWN_GTK3
		_drag_widget.get_window().set_cursor(new Gdk.Cursor.from_name(Gdk.Display.get_default(), name));
#else
		_drag_widget.set_cursor_from_name(name);
#endif
	}

	public void on_drag_started()
	{
		_drag_offset = -_drag._total_dx;
		set_drag_cursor("none");
	}

	public void on_drag_delta(double dx, double dy, double total_dx, double total_dy)
	{
		Gdk.Seat seat = _drag_widget.get_display().get_default_seat();
#if CROWN_GTK3
		Gdk.ModifierType state;
		seat.get_pointer().get_state(_drag_widget.get_window(), null, out state);
#else
		unowned Gdk.Device? keyboard = seat.get_keyboard();
		Gdk.ModifierType state = keyboard != null? keyboard.get_modifier_state() : 0;
#endif
		int pixels_per_unit = (state & Gdk.ModifierType.SHIFT_MASK) != 0 ? 10 : 1;
		double offset = total_dx + _drag_offset;
		uint64 delta = (uint64)(offset.abs() / pixels_per_unit);

		// Limit the displacement before adding or subtracting it.
		uint32 limit = offset >= 0.0 ? _max - _drag_start_value : _drag_start_value - _min;
		if (delta > limit) {
			_drag_offset = (offset >= 0.0 ? (double)limit : -(double)limit) * pixels_per_unit - total_dx;
			delta = limit;
		}

		set_value_safe(offset >= 0.0
			? _drag_start_value + (uint32)delta
			: _drag_start_value - (uint32)delta
			);
	}

	public void on_drag_committed()
	{
		uint32 drag_end_value = _value;
		set_value_safe(_drag_start_value, -1);             // avoid a redundant undo entry
		set_value_safe(drag_end_value);                    // fires the real commit
		set_drag_cursor("ew-resize");
	}

	public void on_drag_cancelled()
	{
		set_value_safe(_drag_start_value, 0);              // revert, undo disabled
		set_drag_cursor("ew-resize");
	}

	public void on_drag_finished(bool was_dragging)
	{
		if (was_dragging)
			return; // already handled by drag_committed/drag_cancelled

		_drag_widget.visible = false;
#if CROWN_GTK3
		_entry.get_style_context().remove_class("label-button");
#else
		_entry.remove_css_class("label-button");
#endif
		_entry.editable = true;
		_entry.grab_focus();

		_entry.text = _inconsistent ? "" : _value.to_string();

		GLib.Idle.add(select_all);
	}

	public bool select_all()
	{
		_entry.set_position(-1);
		_entry.select_region(0, -1);
		return GLib.Source.REMOVE;
	}

	public void on_activate()
	{
		commit_value();
		clear_focus();
	}

#if CROWN_GTK3
	public void on_focus_changed(GLib.ParamSpec pspec)
	{
		if (!_entry.is_focus) {
			on_focus_out();
			return;
		}

		on_focus_in();
	}
#endif

	public void on_focus_in()
	{
		var app = (LevelEditorApplication)GLib.Application.get_default();
		app.entry_any_focus_in(_entry);

		if (_drag_widget.visible) {
			_drag_widget.visible = false;
#if CROWN_GTK3
			_entry.get_style_context().remove_class("label-button");
#else
			_entry.remove_css_class("label-button");
#endif
		}

		_entry.editable = true;

		_entry.text = _inconsistent ? "" : _value.to_string();

		_entry.set_position(-1);
		_entry.select_region(0, -1);
	}

	public void on_focus_out()
	{
		var app = (LevelEditorApplication)GLib.Application.get_default();
		app.entry_any_focus_out(_entry);
		commit_value();

		_entry.select_region(0, 0);
		_entry.editable = false;
		_drag_widget.visible = true;
#if CROWN_GTK3
		_entry.get_style_context().add_class("label-button");
#else
		_entry.add_css_class("label-button");
#endif
	}

	public void commit_value()
	{
		unowned string text = _entry.text;
		uint64 val = 0;
		if (text[0].isdigit()
			&& uint64.try_parse(text, out val, null, 10)
			&& val <= uint32.MAX
			)
			set_value_safe((uint32)val);

		_entry.text = _inconsistent ? INCONSISTENT_LABEL : _value.to_string();
	}

	public void set_value_safe(uint32 val, int undo_redo = (int)!_drag.dragging)
	{
		uint32 clamped = val.clamp(_min, _max);
		if (_value != clamped || _inconsistent) {
			_inconsistent = false;
			_value = clamped;
			_entry.text = _value.to_string();
			value_changed(this, undo_redo);
		}
	}

	public void set_min(uint32 min)
	{
		_min = min;
		set_value_safe(_value);
	}

	public void set_max(uint32 max)
	{
		_max = max;
		set_value_safe(_value);
	}
}

} /* namespace Crown */
