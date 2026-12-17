/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public struct GradientStop
{
	public Guid id;
	public double position;
	public Vector4 color;

	public static int compare_func(GradientStop? a, GradientStop? b)
	{
		if (a.position == b.position)
			return Guid.compare_func(a.id, b.id);

		return a.position < b.position ? -1 : 1;
	}

	public static Vector4 sample(GradientStop?[] stops, double position)
	{
		if (stops.length == 0)
			return VECTOR4_ONE;

		if (position <= stops[0].position)
			return stops[0].color;

		for (int i = 1; i < stops.length; ++i) {
			if (position > stops[i].position)
				continue;

			Vector4 a = stops[i - 1].color;
			Vector4 b = stops[i].color;
			double start = stops[i - 1].position;
			double t = (position - start)/(stops[i].position - start);
			return Vector4(a.x + (b.x - a.x)*t
				, a.y + (b.y - a.y)*t
				, a.z + (b.z - a.z)*t
				, a.w + (b.w - a.w)*t
				);
		}

		return stops[stops.length - 1].color;
	}
}

public class GradientFields
{
	public PropertyDefinition position;
	public PropertyDefinition color;
	public PropertyDefinition alpha;

	public GradientFields(PropertyDefinition[] properties)
	{
		foreach (unowned PropertyDefinition def in properties) {
			if (def.type == PropertyType.DOUBLE && def.editor == PropertyEditorType.DEFAULT) {
				if (position.type != PropertyType.DOUBLE) {
					position = def;
				} else if (color.type == PropertyType.VECTOR3) {
					alpha = def;
					break;
				}
			} else if (color.editor != PropertyEditorType.COLOR
				&& def.editor == PropertyEditorType.COLOR
				&& (def.type == PropertyType.VECTOR3 || def.type == PropertyType.QUATERNION)) {
				color = def;
			}
		}
	}

	public bool is_valid()
	{
		return position.type == PropertyType.DOUBLE && color.editor == PropertyEditorType.COLOR;
	}

	public GradientStop?[] read(Database db, Guid?[] children)
	{
		GradientStop?[] stops = new GradientStop?[children.length];
		for (int i = 0; i < children.length; ++i) {
			Guid id = children[i];
			double x = db.get_double(id
				, db.property_index(id, StringId64(position.name))
				, (double)position.deffault
				);
			uint32 key = db.property_index(id, StringId64(color.name));
			Vector4 rgba;
			if (color.type == PropertyType.QUATERNION) {
				Quaternion q = db.get_quaternion(id, key, (Quaternion)color.deffault);
				rgba = Vector4(q.x, q.y, q.z, q.w);
			} else {
				rgba = Vector4.from_vector3(db.get_vector3(id, key, (Vector3)color.deffault));
				if (alpha.type == PropertyType.DOUBLE)
					rgba.w = db.get_double(id
						, db.property_index(id, StringId64(alpha.name))
						, (double)alpha.deffault
						);
			}

			stops[i] = GradientStop()
			{
				id = id, position = x, color = rgba
			};
		}

		GLib.qsort_with_data<GradientStop?>(stops
			, sizeof(GradientStop?)
			, GradientStop.compare_func
			);
		return stops;
	}

	public void write(Database db, Guid id, double x, Vector4 rgba)
	{
		db.set_double(id, db.property_index(id, StringId64(position.name)), x);
		uint32 key = db.property_index(id, StringId64(color.name));
		if (color.type == PropertyType.QUATERNION) {
			db.set_quaternion(id, key, Quaternion(rgba.x, rgba.y, rgba.z, rgba.w));
		} else {
			db.set_vector3(id, key, rgba.to_vector3());
			if (alpha.type == PropertyType.DOUBLE)
				db.set_double(id, db.property_index(id, StringId64(alpha.name)), rgba.w);
		}
	}
}

public class GradientEditor : Gtk.DrawingArea
{
	public const double MARGIN = 9.0;
	public const double HANDLE = 18.0;

	// Data
	public GradientFields _fields;
	public GradientStop?[] _stops;
	public int _selected = -1;
	public bool _dragging;
	public double _start;

	// Widgets
	public Gtk.GestureDrag _motion;
	public Gtk.GestureSingle _click;
	public Gtk.EventControllerKey _key;

	// Signals
	///
	public signal void selected(Guid id);

	///
	public signal void activated();

	///
	public signal void inserted(double position, Vector4 color);

	///
	public signal void moved(Guid id, double position);

	///
	public signal void removed();

	public GradientEditor(GradientFields fields)
	{
		_fields = fields;
#if CROWN_GTK3
		can_focus = true;
		_motion = new Gtk.GestureDrag(this);
		_click = new Gtk.GestureMultiPress(this);
		((Gtk.GestureMultiPress)_click).pressed.connect(on_pressed);
		_key = new Gtk.EventControllerKey(this);
		draw.connect(on_draw);
#else
		focusable = true;
		_motion = new Gtk.GestureDrag();
		_click = new Gtk.GestureClick();
		((Gtk.GestureClick)_click).pressed.connect(on_pressed);
		_key = new Gtk.EventControllerKey();
		add_controller(_motion);
		add_controller(_click);
		add_controller(_key);
		set_draw_func(on_draw);
#endif /* if CROWN_GTK3 */
		_motion.group(_click);
		_motion.drag_begin.connect(on_drag_begin);
		_motion.drag_update.connect(on_drag_update);
		_motion.drag_end.connect(on_drag_end);
		_motion.cancel.connect(on_drag_cancel);
		_key.key_pressed.connect(on_key_pressed);
	}

	public bool is_endpoint()
	{
		if (_selected < 0)
			return false;

		return (_selected == 0 && _stops[_selected].position == 0.0)
			|| (_selected == _stops.length - 1 && _stops[_selected].position == 1.0);
	}

	public void position_range(out double low, out double high, double spacing)
	{
		// Preserve existing stops closer together than the input precision.
		double x = _dragging ? _start : _stops[_selected].position;
		low = _selected == 0 ? 0.0 : double.min(x, _stops[_selected - 1].position + spacing);
		high = _selected + 1 == _stops.length
			? 1.0
			: double.max(x, _stops[_selected + 1].position - spacing);
	}

	public double width_px()
	{
		return double.max(1, get_allocated_width() - 2*MARGIN);
	}

	public double strip_bottom()
	{
		return get_allocated_height() - HANDLE - 2;
	}

	public double px(int i)
	{
		return MARGIN + _stops[i].position*width_px();
	}

	public void insert_stop(double x)
	{
		foreach (unowned GradientStop? stop in _stops) {
			if ((float)stop.position == (float)x)
				return;
		}

		inserted(x, GradientStop.sample(_stops, x));
	}

	public int hit(double x, double y)
	{
		if (y < strip_bottom() - 3)
			return -1;

		double distance = MARGIN;
		int nearest = -1;
		for (int i = 0; i < _stops.length; ++i) {
			double d = GLib.Math.fabs(px(i) - x);
			if (d < distance) {
				distance = d;
				nearest = i;
			}
		}

		return nearest;
	}

	public void on_pressed(int count, double x, double y)
	{
		grab_focus();
		if (count != 2)
			return;

		_dragging = false;
		if (hit(x, y) >= 0)
			activated();
		else if (x >= MARGIN && x <= MARGIN + width_px())
			insert_stop((x - MARGIN)/width_px());
	}

	public void select_stop(int i)
	{
		_selected = i;
		selected(_stops[i].id);
		queue_draw();
	}

	public void on_drag_begin(double x, double y)
	{
		int i = hit(x, y);
		if (i < 0)
			return;

		_start = _stops[i].position;
		select_stop(i);
		_dragging = !is_endpoint();
	}

	public void on_drag_update(double x, double y)
	{
		if (!_dragging)
			return;

		double low, high;
		position_range(out low, out high, 1.0/width_px());
		_stops[_selected].position = (_start + x/width_px()).clamp(low, high);
		queue_draw();
	}

	public void on_drag_end(double x, double y)
	{
		if (!_dragging)
			return;

		_dragging = false;
		unowned GradientStop? stop = _stops[_selected];
		if (stop.position != _start)
			moved(stop.id, stop.position);
	}

	public void on_drag_cancel()
	{
		if (_dragging) {
			_stops[_selected].position = _start;
			_dragging = false;
			queue_draw();
		}
	}

	public bool on_key_pressed(uint keyval, uint keycode, Gdk.ModifierType state)
	{
		if (keyval == Gdk.Key.Escape)
			on_drag_cancel();
		else if (keyval == Gdk.Key.Delete && _selected >= 0)
			removed();
		else if (!_dragging && keyval == Gdk.Key.Left && _selected > 0)
			select_stop(_selected - 1);
		else if (!_dragging && keyval == Gdk.Key.Right && _selected + 1 < _stops.length)
			select_stop(_selected + 1);
		else
			return Gdk.EVENT_PROPAGATE;

		return Gdk.EVENT_STOP;
	}

#if CROWN_GTK3
	public bool on_draw(Cairo.Context cr)
#else
	public void on_draw(Gtk.DrawingArea area, Cairo.Context cr, int width, int height)
#endif
	{
		unowned Gtk.StyleContext style = get_style_context();
#if CROWN_GTK3
		Gdk.RGBA fg = style.get_color(get_state_flags());
#else
		Gdk.RGBA fg = style.get_color();
#endif
		Gdk.RGBA selected_color;
		if (!style.lookup_color("theme_selected_bg_color", out selected_color))
			selected_color = fg;

		double w = width_px();
		double bottom = strip_bottom();
		Cairo.Pattern gradient = new Cairo.Pattern.linear(MARGIN, 0, MARGIN + w, 0);
		foreach (unowned GradientStop? stop in _stops) {
			Vector4 c = stop.color;
			gradient.add_color_stop_rgba(stop.position, c.x, c.y, c.z, c.w);
		}

		cr.rectangle(MARGIN, 2, w, bottom - 2);
		PixbufView.create_checkered_pattern();
		cr.set_source(PixbufView._checker_pattern);
		cr.fill_preserve();
		cr.set_source(gradient);
		cr.fill_preserve();
		cr.set_source_rgba(fg.red, fg.green, fg.blue, 0.45);
		cr.set_line_width(1);
		cr.stroke();

		for (int i = 0; i < _stops.length; ++i)
			if (i != _selected)
				draw_stop(cr, i, fg);

		if (_selected >= 0)
			draw_stop(cr, _selected, selected_color);

#if CROWN_GTK3
		return Gdk.EVENT_PROPAGATE;
#endif
	}

	public void draw_stop(Cairo.Context cr, int i, Gdk.RGBA outline)
	{
		double x = px(i);
		double bottom = strip_bottom();
		Vector4 c = _stops[i].color;
		cr.move_to(x, bottom);
		cr.line_to(x + 6, bottom + 6);
		cr.line_to(x + 6, bottom + 16);
		cr.line_to(x - 6, bottom + 16);
		cr.line_to(x - 6, bottom + 6);
		cr.close_path();
		cr.set_source_rgb(c.x, c.y, c.z);
		cr.fill_preserve();
		Gdk.cairo_set_source_rgba(cr, outline);
		cr.set_line_width(i == _selected ? 3 : 1);
		cr.stroke();
	}
}

public class GradientSetEditor : SetEditor
{
	// Widgets
	public GradientEditor _gradient;

	public GradientSetEditor(PropertyGrid grid
		, PropertyDefinition definition
		, GradientFields fields
		)
	{
		_gradient = new GradientEditor(fields);
		_gradient.set_tooltip_text(
			_("Double-click to add a stop or edit its color. Delete to remove.")
			);
		_gradient.selected.connect(select_object);
		_gradient.activated.connect(on_gradient_activated);
		_gradient.inserted.connect(on_gradient_inserted);
		_gradient.moved.connect(on_gradient_moved);
		_gradient.removed.connect(on_remove_clicked);
		_gradient.set_size_request(-1, 34);
		_gradient.valign = Gtk.Align.START;
		this.spacing = 4;
		setup(grid, definition, _gradient);
	}

	public override Guid read_items(Guid owner_id, Guid?[] children, Guid selection)
	{
		_gradient._dragging = false;
		_gradient._stops = _gradient._fields.read(_grid._db, children);
		_gradient._selected = -1;
		for (int i = 0; i < _gradient._stops.length; ++i) {
			if (_gradient._stops[i].id == selection)
				_gradient._selected = i;
		}

		_gradient.queue_draw();
		return _gradient._selected < 0 ? GUID_ZERO : selection;
	}

	public override void on_add_clicked()
	{
		if (!can_add())
			return;

		unowned GradientStop?[] stops = _gradient._stops;
		if (stops.length == 0 || stops[0].position > 0.0) {
			_gradient.insert_stop(0.0);
		} else if (stops[stops.length - 1].position < 1.0) {
			_gradient.insert_stop(1.0);
		} else {
			double gap = 0.0;
			double x = 0.0;
			for (int i = 1; i < stops.length; ++i) {
				double length = stops[i].position - stops[i - 1].position;
				if (length > gap) {
					gap = length;
					x = stops[i - 1].position + gap*0.5;
				}
			}

			_gradient.insert_stop(x);
		}
	}

	public override bool can_remove()
	{
		return !_gradient.is_endpoint() && base.can_remove();
	}

	public override void select_object(Guid id)
	{
		base.select_object(id);
		if (_editor_grid == null)
			return;

		InputDouble position = (InputDouble)_editor_grid._widgets[_gradient._fields.position.name];
		position.sensitive = !_gradient.is_endpoint();
		if (position.sensitive) {
			double low, high;
			_gradient.position_range(out low
				, out high
				, GLib.Math.pow(10, -position._preview_decimals)
				);
			position.set_min(low);
			position.set_max(high);
		}
	}

	public void on_gradient_activated()
	{
		if (_editor_grid != null) {
			InputColor4 color = (InputColor4)_editor_grid._widgets[_gradient._fields.color.name];
			color._popover.popup();
		}
	}

	public void on_gradient_inserted(double position, Vector4 color)
	{
		if (!can_add())
			return;

		Database db = _grid._db;
		Guid id = Guid.new_guid();
		db.create(id, _definition.object_type);
		_gradient._fields.write(db, id, position, color);
		add_to_set(id);
	}

	public void on_gradient_moved(Guid id, double position)
	{
		if (_editor_grid == null || _object_id != id)
			return;

		_editor_grid.ensure_local_object();
		_editor_grid.write_property_if_changed(_gradient._fields.position, position);
		_editor_grid.commit_changes();
	}
}

} /* namespace Crown */
