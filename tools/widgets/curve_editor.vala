/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public enum CurveTangentMode
{
	LINEAR,
	FREE,
	STEP,
}

public struct CurvePoint
{
	public Guid id;
	public double x;
	public double y;
	public double left_tangent;
	public double right_tangent;
	public CurveTangentMode left_mode;
	public CurveTangentMode right_mode;

	public static int compare_func(CurvePoint? a, CurvePoint? b)
	{
		if (a.x == b.x)
			return Guid.compare_func(a.id, b.id);

		return a.x < b.x ? -1 : 1;
	}

	public bool step_to(CurvePoint next)
	{
		return right_mode == CurveTangentMode.STEP || next.left_mode == CurveTangentMode.STEP;
	}
}

public class CurveFields
{
	public PropertyDefinition x;
	public PropertyDefinition y;
	public PropertyDefinition left_tangent;
	public PropertyDefinition right_tangent;
	public PropertyDefinition left_mode;
	public PropertyDefinition right_mode;

	public CurveFields(PropertyDefinition[] properties)
	{
		int axes = 0;
		foreach (unowned PropertyDefinition def in properties) {
			if (def.type == PropertyType.DOUBLE) {
				if (axes == 0)
					x = def;
				else if (axes == 1)
					y = def;
				else if (def.name == "left_tangent")
					left_tangent = def;
				else if (def.name == "right_tangent")
					right_tangent = def;

				++axes;
			} else if (def.type == PropertyType.STRING) {
				if (def.name == "left_mode")
					left_mode = def;
				else if (def.name == "right_mode")
					right_mode = def;
			}
		}
	}

	public bool is_valid()
	{
		return y.type == PropertyType.DOUBLE;
	}

	public static CurveTangentMode read_mode(Database db
		, Guid id
		, PropertyDefinition def
		, PropertyDefinition tangent
		)
	{
		if (def.type != PropertyType.STRING)
			return CurveTangentMode.LINEAR;

		string mode = db.get_string(id
			, db.property_index(id, StringId64(def.name))
			, (string)def.deffault
			);
		if (mode == "step")
			return CurveTangentMode.STEP;

		if (mode == "free" && tangent.type == PropertyType.DOUBLE)
			return CurveTangentMode.FREE;

		return CurveTangentMode.LINEAR;
	}

	public static double read_double(Database db, Guid id, PropertyDefinition def)
	{
		return db.get_double(id, db.property_index(id, StringId64(def.name)), (double)def.deffault);
	}

	public CurvePoint?[] read(Database db, Guid?[] children)
	{
		CurvePoint?[] points = new CurvePoint?[children.length];
		for (int i = 0; i < children.length; ++i) {
			Guid id = children[i];
			CurvePoint p = { id, read_double(db, id, x), read_double(db, id, y) };
			p.left_mode = read_mode(db, id, left_mode, left_tangent);
			p.right_mode = read_mode(db, id, right_mode, right_tangent);
			if (left_tangent.type == PropertyType.DOUBLE)
				p.left_tangent = read_double(db, id, left_tangent);

			if (right_tangent.type == PropertyType.DOUBLE)
				p.right_tangent = read_double(db, id, right_tangent);

			points[i] = p;
		}

		GLib.qsort_with_data<CurvePoint?>(points, sizeof(CurvePoint?), CurvePoint.compare_func);
		return points;
	}
}

public class CurveEditor : Gtk.DrawingArea
{
	public const double LEFT = 46.0;
	public const double TOP = 22.0;
	public const double RIGHT = 12.0;
	public const double BOTTOM = 34.0;
	public const double HIT = 8.0;

	// Data
	public CurveFields _fields;
	public CurvePoint?[] _points;
	public Guid _owner = GUID_ZERO;
	public int _selected = -1;
	public double _xmin;
	public double _ymin;
	public double _width;
	public double _height;
	public double _zoom;

	public enum Drag
	{
		NONE,
		PAN,
		POINT,
		LEFT,
		RIGHT,
	}

	public const Drag[] HANDLES = { Drag.LEFT, Drag.RIGHT };

	public Drag _drag;
	public CurvePoint _start;
	public double _start_x;
	public double _start_y;

	// Widgets
	public Gtk.GestureDrag _motion;
	public Gtk.GestureSingle _click;
	public Gtk.EventControllerScroll _scroll;
	public Gtk.EventControllerKey _key;

	public bool pan_zoom
	{
		get
		{
			return _scroll.get_propagation_phase() != Gtk.PropagationPhase.NONE;
		}
		set
		{
			_scroll.set_propagation_phase(value
				? Gtk.PropagationPhase.BUBBLE
				: Gtk.PropagationPhase.NONE);
		}
	}

	// Signals
	///
	public signal void selected(Guid id);

	///
	public signal void inserted(double x, double y);

	///
	public signal void moved(CurvePoint point);

	///
	public signal void removed();

	public CurveEditor(CurveFields fields)
	{
		_fields = fields;
		set_tooltip_text(_("Double-click to add a point. F to fit, Delete to remove."));
#if CROWN_GTK3
		get_style_context().add_class(Gtk.STYLE_CLASS_VIEW);
		can_focus = true;
		_motion = new Gtk.GestureDrag(this);
		_click = new Gtk.GestureMultiPress(this);
		((Gtk.GestureMultiPress)_click).pressed.connect(on_pressed);
		_scroll = new Gtk.EventControllerScroll(this, Gtk.EventControllerScrollFlags.VERTICAL);
		_key = new Gtk.EventControllerKey(this);
		draw.connect(on_draw);
#else
		add_css_class("view");
		focusable = true;
		_motion = new Gtk.GestureDrag();
		_click = new Gtk.GestureClick();
		((Gtk.GestureClick)_click).pressed.connect(on_pressed);
		_scroll = new Gtk.EventControllerScroll(Gtk.EventControllerScrollFlags.VERTICAL);
		_key = new Gtk.EventControllerKey();
		add_controller(_motion);
		add_controller(_click);
		add_controller(_scroll);
		add_controller(_key);
		set_draw_func(on_draw);
#endif /* if CROWN_GTK3 */
		_motion.group(_click);
		_motion.drag_begin.connect(on_drag_begin);
		_motion.drag_update.connect(on_drag_update);
		_motion.drag_end.connect(on_drag_end);
		_motion.cancel.connect(on_drag_cancel);
		_scroll.scroll.connect(on_scroll);
		this.pan_zoom = false;
		_key.key_pressed.connect(on_key_pressed);
		fit();
	}

	public static void fit_axis(out double origin
		, out double span
		, PropertyDefinition def
		, double low
		, double high
		)
	{
		double min = (double)def.min;
		double max = (double)def.max;
		if (min > -double.MAX && max < double.MAX) {
			low = double.min(low, min);
			high = double.max(high, max);
		}

		if (low == high) {
			double pad = double.max(1.0, GLib.Math.fabs(low)*0.1);
			low -= pad;
			high += pad;
		}

		origin = low - (high - low)*0.05;
		span = (high - low)*1.1;
	}

	public void fit()
	{
		_zoom = 1.0;
		double x = _points.length == 0 ? (double)_fields.x.deffault : _points[0].x;
		double y = _points.length == 0 ? (double)_fields.y.deffault : _points[0].y;
		double xmax = x;
		double ymax = y;
		for (int i = 0; i < _points.length; ++i) {
			unowned CurvePoint? p = _points[i];
			xmax = double.max(xmax, p.x);
			double a = p.y + handle_dx(i, Drag.LEFT)*p.left_tangent;
			double b = p.y + handle_dx(i, Drag.RIGHT)*p.right_tangent;
			y = double.min(y, double.min(p.y, double.min(a, b)));
			ymax = double.max(ymax, double.max(p.y, double.max(a, b)));
		}

		fit_axis(out _xmin, out _width, _fields.x, x, xmax);
		fit_axis(out _ymin, out _height, _fields.y, y, ymax);
		queue_draw();
	}

	public double width_px()
	{
		return double.max(1, get_allocated_width() - LEFT - RIGHT);
	}

	public double height_px()
	{
		return double.max(1, get_allocated_height() - TOP - BOTTOM);
	}

	public double px(double x)
	{
		return LEFT + (x - _xmin)/_width*width_px();
	}

	public double py(double y)
	{
		return TOP + (1.0 - (y - _ymin)/_height)*height_px();
	}

	public bool visible_point(CurvePoint p)
	{
		return p.x >= _xmin && p.x <= _xmin + _width && p.y >= _ymin && p.y <= _ymin + _height;
	}

	public static double clamp_value(double value, PropertyDefinition def)
	{
		return value.clamp((double)def.min, (double)def.max);
	}

	public void insert_point(double x, double y)
	{
		x = clamp_value(x, _fields.x);
		foreach (unowned CurvePoint? p in _points) {
			if (p.x == x)
				return;
		}

		inserted(x, clamp_value(y, _fields.y));
	}

	public int hit(double x, double y)
	{
		for (int i = 0; i < _points.length; ++i) {
			if (visible_point(_points[i])
				&& GLib.Math.fabs(px(_points[i].x) - x) <= HIT
				&& GLib.Math.fabs(py(_points[i].y) - y) <= HIT)
				return i;
		}

		return -1;
	}

	public void on_pressed(int count, double x, double y)
	{
		grab_focus();
		if (count == 2
			&& hit(x, y) < 0
			&& x >= LEFT
			&& x <= LEFT + width_px()
			&& y >= TOP
			&& y <= TOP + height_px()) {
			_drag = Drag.NONE;
			insert_point(_xmin + (x - LEFT)/width_px()*_width
				, _ymin + (1.0 - (y - TOP)/height_px())*_height
				);
		}
	}

	// A cubic segment's control points lie one third of the key interval from each end.
	public double handle_dx(int i, Drag side)
	{
		if (side == Drag.LEFT && i > 0 && _points[i].left_mode == CurveTangentMode.FREE
			&& !_points[i - 1].step_to(_points[i]))
			return (_points[i - 1].x - _points[i].x)/3.0;

		if (side == Drag.RIGHT
			&& i + 1 < _points.length
			&& _points[i].right_mode == CurveTangentMode.FREE
			&& !_points[i].step_to(_points[i + 1]))
			return (_points[i + 1].x - _points[i].x)/3.0;

		return 0.0;
	}

	public void on_drag_begin(double x, double y)
	{
		if (_selected >= 0) {
			_start = _points[_selected];
			foreach (Drag side in HANDLES) {
				double dx = handle_dx(_selected, side);
				double slope = side == Drag.LEFT ? _start.left_tangent : _start.right_tangent;
				if (dx != 0.0
					&& GLib.Math.fabs(x - px(_start.x + dx)) <= HIT
					&& GLib.Math.fabs(y - py(_start.y + slope*dx)) <= HIT) {
					_drag = side;
					return;
				}
			}
		}

		int i = hit(x, y);
		if (i < 0) {
			if (!pan_zoom) {
				_drag = Drag.NONE;
				return;
			}

			_drag = Drag.PAN;
			_start_x = _xmin;
			_start_y = _ymin;
			return;
		}

		_selected = i;
		_start = _points[i];
		_drag = Drag.POINT;
		selected(_start.id);
		queue_draw();
	}

	public void on_drag_update(double x, double y)
	{
		if (_drag == Drag.NONE)
			return;

		double dx = x/width_px()*_width;
		double dy = -y/height_px()*_height;
		if (_drag == Drag.PAN) {
			_xmin = _start_x - dx;
			_ymin = _start_y - dy;
		} else if (_drag == Drag.POINT) {
			double next = clamp_value(_start.x + dx, _fields.x);
			if (GLib.Math.fabs(x) < 4.0
				&& (_start.x == (double)_fields.x.min || _start.x == (double)_fields.x.max))
				next = _start.x;

			if ((_selected == 0 || next > _points[_selected - 1].x)
				&& (_selected + 1 == _points.length || next < _points[_selected + 1].x))
				_points[_selected].x = next;

			_points[_selected].y = clamp_value(_start.y + dy, _fields.y);
		} else if (_drag == Drag.LEFT) {
			double slope = _start.left_tangent + dy/handle_dx(_selected, _drag);
			_points[_selected].left_tangent = clamp_value(slope, _fields.left_tangent);
		} else if (_drag == Drag.RIGHT) {
			double slope = _start.right_tangent + dy/handle_dx(_selected, _drag);
			_points[_selected].right_tangent = clamp_value(slope, _fields.right_tangent);
		}

		queue_draw();
	}

	public void on_drag_end(double x, double y)
	{
		Drag drag = _drag;
		_drag = Drag.NONE;
		if (drag == Drag.NONE || drag == Drag.PAN)
			return;

		CurvePoint p = _points[_selected];
		if (p != _start)
			moved(p);
	}

	public void on_drag_cancel()
	{
		if (_drag == Drag.PAN) {
			_xmin = _start_x;
			_ymin = _start_y;
		} else if (_drag != Drag.NONE) {
			_points[_selected] = _start;
		}

		_drag = Drag.NONE;
		queue_draw();
	}

	public bool on_key_pressed(uint keyval, uint keycode, Gdk.ModifierType state)
	{
		if (keyval == Gdk.Key.Escape)
			on_drag_cancel();
		else if (keyval == Gdk.Key.Delete && _selected >= 0)
			removed();
		else if (keyval == Gdk.Key.f || keyval == Gdk.Key.F)
			fit();
		else
			return Gdk.EVENT_PROPAGATE;

		return Gdk.EVENT_STOP;
	}

#if CROWN_GTK3
	public void on_scroll(double dx, double dy)
#else
	public bool on_scroll(double dx, double dy)
#endif
	{
		double zoom = (_zoom*GLib.Math.pow(1.2, -dy.clamp(-2, 2))).clamp(0.01, 1000.0);
		double factor = _zoom/zoom;
		_zoom = zoom;
		_xmin += _width*(1.0 - factor)*0.5;
		_ymin += _height*(1.0 - factor)*0.5;
		_width *= factor;
		_height *= factor;
		queue_draw();
#if !CROWN_GTK3
		return Gdk.EVENT_STOP;
#endif
	}

	public static double tick_step(double span, double count)
	{
		double step = span/double.max(count, 1.0);
		double unit = GLib.Math.pow(10, GLib.Math.floor(GLib.Math.log10(step)));
		double ratio = step/unit;
		return unit*(ratio <= 1 ? 1 : ratio <= 2 ? 2 : ratio <= 5 ? 5 : 10);
	}

	public static void label(Cairo.Context cr, string text, double x, double y, double align)
	{
		Cairo.TextExtents extents;
		cr.text_extents(text, out extents);
		cr.move_to(x - align*extents.width, y);
		cr.show_text(text);
	}

	public static void draw_tick(Cairo.Context cr
		, Gdk.RGBA fg
		, double value
		, double x
		, double y
		, double align
		)
	{
		cr.set_source_rgba(fg.red, fg.green, fg.blue, fg.alpha*(value == 0 ? 0.35 : 0.12));
		cr.stroke();
		Gdk.cairo_set_source_rgba(cr, fg);
		label(cr, "%.4g".printf(value), x, y, align);
	}

#if CROWN_GTK3
	public bool on_draw(Cairo.Context cr)
#else
	public void on_draw(Gtk.DrawingArea area, Cairo.Context cr, int width, int height)
#endif
	{
		unowned Gtk.StyleContext style = get_style_context();
#if CROWN_GTK3
		style.render_background(cr, 0, 0, get_allocated_width(), get_allocated_height());
		Gdk.RGBA fg = style.get_color(get_state_flags());
#else
		Gdk.RGBA fg = style.get_color();
#endif
		Gdk.RGBA curve;
		Gdk.RGBA handle;
		if (!style.lookup_color("curve_line_color", out curve))
			curve = fg;

		if (!style.lookup_color("theme_selected_bg_color", out handle))
			handle = fg;

		double w = width_px();
		double h = height_px();
		double x_step = tick_step(_width, w/48.0);
		double y_step = tick_step(_height, h/26.0);
		cr.set_font_size(10);
		cr.set_line_width(1);
		for (int i = 0; i <= w/48.0 + 1; ++i) {
			double x = (GLib.Math.ceil(_xmin/x_step) + i)*x_step;
			if (x > _xmin + _width)
				break;

			double pos = GLib.Math.floor(px(x)) + 0.5;
			cr.move_to(pos, TOP);
			cr.line_to(pos, TOP + h);
			draw_tick(cr, fg, x, pos, TOP + h + 13, 0.5);
		}

		for (int i = 0; i <= h/26.0 + 1; ++i) {
			double y = (GLib.Math.ceil(_ymin/y_step) + i)*y_step;
			if (y > _ymin + _height)
				break;

			double pos = GLib.Math.floor(py(y)) + 0.5;
			cr.move_to(LEFT, pos);
			cr.line_to(LEFT + w, pos);
			draw_tick(cr, fg, y, LEFT - 7, pos + 3, 1.0);
		}

		Gdk.cairo_set_source_rgba(cr, fg);
		label(cr, _fields.y.label, LEFT, TOP - 8, 0);
		label(cr, _fields.x.label, LEFT + w*0.5, TOP + h + 28, 0.5);

		cr.rectangle(LEFT - 5, TOP - 5, w + 10, h + 10);
		cr.clip();
		cr.set_line_width(1.8);
		Gdk.cairo_set_source_rgba(cr, curve);
		for (int i = 1; i < _points.length; ++i) {
			unowned CurvePoint? a = _points[i - 1];
			unowned CurvePoint? b = _points[i];
			cr.move_to(px(a.x), py(a.y));
			if (a.step_to(b)) {
				cr.line_to(px(b.x), py(a.y));
				cr.line_to(px(b.x), py(b.y));
			} else if (a.right_mode == CurveTangentMode.LINEAR
				&& b.left_mode == CurveTangentMode.LINEAR) {
				cr.line_to(px(b.x), py(b.y));
			} else {
				double dx = (b.x - a.x)/3.0;
				double dy = (b.y - a.y)/3.0;
				double right = a.right_mode == CurveTangentMode.FREE ? a.right_tangent*dx : dy;
				double left = b.left_mode == CurveTangentMode.FREE ? b.left_tangent*dx : dy;
				cr.curve_to(px(a.x + dx), py(a.y + right)
					, px(b.x - dx), py(b.y - left)
					, px(b.x), py(b.y)
					);
			}
		}

		cr.stroke();

		for (int i = 0; i < _points.length; ++i) {
			unowned CurvePoint? p = _points[i];
			if (i == _selected) {
				Gdk.cairo_set_source_rgba(cr, handle);
				cr.set_line_width(1.0);
				foreach (Drag side in HANDLES) {
					double dx = handle_dx(i, side);
					if (dx == 0.0)
						continue;

					double x = px(p.x + dx);
					double y = py(p.y + dx*(side == Drag.LEFT ? p.left_tangent : p.right_tangent));
					cr.move_to(px(p.x), py(p.y));
					cr.line_to(x, y);
					cr.stroke();
					cr.rectangle(x - 3, y - 3, 6, 6);
					cr.fill();
				}
			} else {
				Gdk.cairo_set_source_rgba(cr, fg);
			}

			cr.arc(px(p.x), py(p.y), i == _selected ? 5 : 4, 0, 2*GLib.Math.PI);
			cr.fill();
		}

#if CROWN_GTK3
		return Gdk.EVENT_PROPAGATE;
#endif
	}
}

public class CurveSetEditor : SetEditor
{
	// Widgets
	public CurveEditor _curve;

	public CurveSetEditor(PropertyGrid grid, PropertyDefinition definition, CurveFields fields)
	{
		_curve = new CurveEditor(fields);
		_curve.selected.connect(select_object);
		_curve.inserted.connect(on_curve_inserted);
		_curve.moved.connect(on_curve_moved);
		_curve.removed.connect(on_remove_clicked);
		setup(grid, definition, _curve, 180);

		Gtk.Button fit = new Gtk.Button.from_icon_name("zoom-fit-best-symbolic");
		fit.set_tooltip_text(_("Fit curve"));
		fit.clicked.connect(_curve.fit);
		append_button(fit);
	}

	public override Guid read_items(Guid owner_id, Guid?[] children, Guid selection)
	{
		_curve._drag = CurveEditor.Drag.NONE;
		_curve._points = _curve._fields.read(_grid._db, children);
		_curve._selected = -1;
		for (int i = 0; i < _curve._points.length; ++i) {
			if (_curve._points[i].id == selection)
				_curve._selected = i;
		}

		if (_curve._owner != owner_id || _curve._points.length == 0
			|| (_curve._selected >= 0 && !_curve.visible_point(_curve._points[_curve._selected])))
			_curve.fit();

		_curve._owner = owner_id;
		_curve.queue_draw();
		return _curve._selected < 0 ? GUID_ZERO : selection;
	}

	public override void on_add_clicked()
	{
		if (!can_add())
			return;

		CurveFields fields = _curve._fields;
		unowned CurvePoint?[] points = _curve._points;
		// Prefer the widest visible gap.
		double left = CurveEditor.clamp_value(_curve._xmin, fields.x);
		double right = CurveEditor.clamp_value(_curve._xmin + _curve._width, fields.x);
		double x = (double)fields.x.deffault;
		double gap = 0.0;
		if (points.length > 0) {
			for (int i = 0; i <= points.length; ++i) {
				double next = i < points.length ? points[i].x.clamp(left, right) : right;
				if (next - left > gap) {
					gap = next - left;
					x = left + gap*0.5;
				}

				left = next;
			}
		}

		_curve.insert_point(x, (double)fields.y.deffault);
	}

	public override void select_object(Guid id)
	{
		base.select_object(id);
		if (_editor_grid == null)
			return;

		unowned CurvePoint? point = _curve._selected < 0 ? null : _curve._points[_curve._selected];
		CurveFields fields = _curve._fields;
		if (fields.left_mode.type == PropertyType.STRING
			&& fields.left_tangent.type == PropertyType.DOUBLE)
			_editor_grid._widgets[fields.left_tangent.name]?.set_sensitive(
				point.left_mode == CurveTangentMode.FREE
				);

		if (fields.right_mode.type == PropertyType.STRING
			&& fields.right_tangent.type == PropertyType.DOUBLE)
			_editor_grid._widgets[fields.right_tangent.name]?.set_sensitive(
				point.right_mode == CurveTangentMode.FREE
				);
	}

	public void on_curve_inserted(double x, double y)
	{
		if (!can_add())
			return;

		Database db = _grid._db;
		Guid id = Guid.new_guid();
		db.create(id, _definition.object_type);
		db.set_double(id, db.property_index(id, StringId64(_curve._fields.x.name)), x);
		db.set_double(id, db.property_index(id, StringId64(_curve._fields.y.name)), y);
		add_to_set(id);
	}

	public void on_curve_moved(CurvePoint point)
	{
		if (_editor_grid == null || _object_id != point.id)
			return;

		CurveFields fields = _curve._fields;
		_editor_grid.ensure_local_object();
		_editor_grid.write_property_if_changed(fields.x, point.x);
		_editor_grid.write_property_if_changed(fields.y, point.y);
		if (point.left_mode == CurveTangentMode.FREE)
			_editor_grid.write_property_if_changed(fields.left_tangent, point.left_tangent);

		if (point.right_mode == CurveTangentMode.FREE)
			_editor_grid.write_property_if_changed(fields.right_tangent, point.right_tangent);

		_editor_grid.commit_changes();
	}
}

} /* namespace Crown */
