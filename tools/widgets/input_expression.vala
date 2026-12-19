/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public class InputExpression : InputField
{
	public enum Mode
	{
		NUMBER,
		ANGLE,
	}

	public Gtk.Entry _entry;
	public Gtk.Widget _handle;
	public InfiniteDragController _drag;
	public Gtk.GestureSingle _click;
	public Gtk.EventControllerKey _keys;
#if CROWN_GTK3
	public Gtk.EventControllerMotion _motion;
#else
	public Gtk.EventControllerFocus _focus;
#endif
	public bool _inconsistent;
	public bool _editing;
	public bool _resetting;
	public Mode _mode;
	public double _min;
	public double _max;
	public string _value;
	public string _original;
	public double _start;
	public double _offset;

	public InputExpression(string val, double min, double max, Mode mode = Mode.NUMBER)
	{
		_min = min;
		_max = max;
		_mode = mode;

		_entry = new Gtk.Entry();
		_entry.set_width_chars(0);
		_entry.activate.connect(clear_focus);
		Gtk.Overlay overlay = new Gtk.Overlay();
#if CROWN_GTK3
		_entry.notify["is-focus"].connect(() => focus_changed(_entry.is_focus));
		_keys = new Gtk.EventControllerKey(_entry);
		Gtk.EventBox box = new Gtk.EventBox();
		box.visible_window = false;
		box.no_show_all = true;
		_handle = box;
		_motion = new Gtk.EventControllerMotion(_handle);
		_motion.enter.connect(() => {
				if (!_drag.dragging)
					set_cursor("ew-resize");
			});
		_motion.leave.connect(() => {
				if (!_drag.dragging)
					set_cursor("default");
			});
		Gtk.GestureMultiPress click = new Gtk.GestureMultiPress(_handle);
		overlay.add(_entry);
		this.add(overlay);
#else
		_focus = new Gtk.EventControllerFocus();
		_focus.enter.connect(() => focus_changed(true));
		_focus.leave.connect(() => focus_changed(false));
		_entry.add_controller(_focus);
		_keys = new Gtk.EventControllerKey();
		_entry.add_controller(_keys);
		_handle = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
		set_cursor("ew-resize");
		Gtk.GestureClick click = new Gtk.GestureClick();
		_handle.add_controller(click);
		overlay.set_child(_entry);
		this.set_child(overlay);
#endif /* if CROWN_GTK3 */
		overlay.add_overlay(_handle);
		_keys.key_pressed.connect((key, code, state) => {
				if (key != Gdk.Key.Escape)
					return Gdk.EVENT_PROPAGATE;

				_entry.text = display_value();
				clear_focus();
				return Gdk.EVENT_STOP;
			});

		_drag = new InfiniteDragController(_handle);
		_drag.preserve_legacy_events = true;
		_drag.drag_started.connect(() => {
				_offset = -_drag._total_dx;
				set_cursor("none");
			});
		_drag.drag_delta.connect(on_drag_delta);
		_drag.drag_cancelled.connect(() => commit(_original, 0));
		_drag.drag_committed.connect(() => {
				// Restore the initial value so one drag produces one undo entry.
				string result = _value;
				commit(_original, -1);
				commit(result, 1);
			});
		_drag.drag_finished.connect((dragged) => {
				if (dragged)
					set_cursor("ew-resize");
				else
					_entry.grab_focus();
			});
		_drag.release_detected_externally.connect(() => {
				_resetting = true;
				_click.reset();
				_resetting = false;
			});
		_click = click;
		click.set_button(Gdk.BUTTON_PRIMARY);
		click.pressed.connect(() => {
				clear_focus();
				_original = _value;
				_start = to_display(double.parse(_value));
				_drag.start();
				if (!_drag._pressed)
					_entry.grab_focus();
			});
		click.released.connect(() => _drag.release());
		click.cancel.connect(() => {
				if (!_resetting)
					_drag.cancel();
			});

		set_union_value(val);
	}

	public override void set_inconsistent(bool inconsistent)
	{
		_inconsistent = inconsistent;
		refresh();
	}

	public override bool is_inconsistent()
	{
		return _inconsistent;
	}

	public override GLib.Value union_value()
	{
		return _value;
	}

	public override void set_union_value(GLib.Value v)
	{
		_value = (string)v;
		_inconsistent = false;
		refresh();
	}

	public void set_cursor(string name)
	{
#if CROWN_GTK3
		if (_handle.get_realized())
			_handle.get_window().set_cursor(new Gdk.Cursor.from_name(_handle.get_display(), name));
#else
		_handle.set_cursor_from_name(name);
#endif
	}

	public void clear_focus()
	{
#if CROWN_GTK3
		Gtk.Window? window = get_toplevel() as Gtk.Window;
#else
		Gtk.Root? window = get_root();
#endif
		if (window != null)
			window.set_focus(null);
	}

	public double to_display(double value)
	{
		return _mode == Mode.ANGLE ? MathUtils.deg(value) : value;
	}

	public static bool parse_literal(out double number, string text)
	{
		string trimmed = text.strip();
		number = 0.0;
		return trimmed != "" && double.try_parse(trimmed, out number) && number.is_finite();
	}

	public string display_value()
	{
		if (_inconsistent)
			return _editing ? "" : INCONSISTENT_LABEL;

		double number;
		if (!parse_literal(out number, _value))
			return _value;

		char buffer[PRINT_MAX_DECIMALS_BUFFER_SIZE];
		return print_max_decimals(buffer, to_display(number), _editing ? 5 : 4);
	}

	public void refresh()
	{
		_entry.text = display_value();
		double number;
		_handle.visible = !_editing && !_inconsistent && parse_literal(out number, _value);
#if CROWN_GTK3
		if (!_editing)
			_entry.get_style_context().add_class("label-button");
		else
			_entry.get_style_context().remove_class("label-button");
#else
		if (!_editing)
			_entry.add_css_class("label-button");
		else
			_entry.remove_css_class("label-button");
#endif
	}

	public void focus_changed(bool editing)
	{
		var app = (LevelEditorApplication)GLib.Application.get_default();
		if (editing) {
			app.entry_any_focus_in(_entry);
			_editing = true;
			refresh();
			_entry.select_region(0, -1);
		} else {
			app.entry_any_focus_out(_entry);
			string text = _entry.text;
			bool changed = text != display_value();
			_editing = false;
			if (changed) {
				double number;
				if (parse_literal(out number, text))
					text = from_display(number);

				commit(text, 1);
			}

			refresh();
		}
	}

	public string from_display(double number)
	{
		number = number.clamp(_min, _max);
		return (_mode == Mode.ANGLE ? MathUtils.rad(number) : number).to_string();
	}

	public void on_drag_delta(double dx, double dy, double total_dx, double total_dy)
	{
		Gdk.Device pointer = _handle.get_display().get_default_seat().get_pointer();
#if CROWN_GTK3
		Gdk.ModifierType state;
		pointer.get_state(_handle.get_window(), null, out state);
#else
		Gdk.ModifierType state = pointer.get_modifier_state();
#endif
		double increment = _mode == Mode.ANGLE ? 1.0 : 0.01;
		if ((state & Gdk.ModifierType.SHIFT_MASK) != 0)
			increment *= 0.1;

		double target = _start + (int)(total_dx + _offset) * increment;
		if ((state & Gdk.ModifierType.CONTROL_MASK) != 0) {
			double snap = _mode == Mode.ANGLE ? 10.0 : 1.0;
			target = Math.round(target / snap) * snap;
		}

		_offset += (target.clamp(_min, _max) - target) / increment;
		commit(from_display(target), 0);
	}

	public void commit(string text, int undo_redo)
	{
		if (!_inconsistent && text == _value)
			return;

		_inconsistent = false;
		_value = text;
		refresh();
		value_changed(this, undo_redo);
	}
}

} /* namespace Crown */
