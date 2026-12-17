/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public static SetEditor? create_set_editor(PropertyGrid grid, PropertyDefinition definition)
{
	if (grid._database_editor == null)
		return null;

	if (definition.editor == PropertyEditorType.CURVE) {
		var fields = new CurveFields(grid._db.object_definition(definition.object_type));
		if (fields.is_valid())
			return new CurveSetEditor(grid, definition, fields);
	} else if (definition.editor == PropertyEditorType.GRADIENT) {
		var fields = new GradientFields(grid._db.object_definition(definition.object_type));
		if (fields.is_valid())
			return new GradientSetEditor(grid, definition, fields);
	} else if (grid._max_subobject_depth == 0) {
		return null;
	}

	return new ObjectsSetEditor(grid, definition);
}

public abstract class SetEditor : Gtk.Box
{
#if CROWN_GTK3
	public const bool NO_EXPAND = false;
	public const bool NO_FILL = false;
#endif

	// Data
	public PropertyGrid _grid;
	public PropertyDefinition _definition;
	public Guid _object_id;
	public int _resize_start_height;
	public double _resize_start_y;
	public bool _resizing;
#if CROWN_GTK3
	public bool _resize_pointer_inside;
#endif

	// Widgets
	public PropertyGrid? _editor_grid;
	public Gtk.Button _add;
	public Gtk.Button _remove;
	public Gtk.Box _buttons;
	public Gtk.Widget _view;
	public Gtk.Widget _resize_handle;
	public Gtk.GestureDrag _resize_drag;
#if CROWN_GTK3
	public Gtk.EventControllerMotion _resize_motion;
#endif
	public Gtk.Box _editor;

	///
	public abstract void on_add_clicked();

	///
	public abstract Guid read_items(Guid owner_id, Guid?[] children, Guid selection);

	public void setup(PropertyGrid grid
		, PropertyDefinition definition
		, Gtk.Widget view
		, int resizable_height = 0
		)
	{
		this.orientation = Gtk.Orientation.VERTICAL;
		_grid = grid;
		_definition = definition;
		_object_id = GUID_ZERO;
		_view = view;
		_view.hexpand = true;

		_add = new Gtk.Button.from_icon_name("list-add-symbolic");
		_add.sensitive = !_definition.fixed_set;
		_add.set_tooltip_text(_("Add"));
		_add.clicked.connect(on_add_clicked);
		_remove = new Gtk.Button.from_icon_name("list-remove-symbolic");
		_remove.sensitive = false;
		_remove.set_tooltip_text(_("Remove"));
		_remove.clicked.connect(on_remove_clicked);

		_buttons = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		_buttons.get_style_context().add_class(Gtk.STYLE_CLASS_LINKED);
#else
		_buttons.add_css_class("linked");
#endif
		append_button(_add);
		append_button(_remove);

		Gtk.Box row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
		_editor = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		row.pack_start(_view);
		row.pack_start(_buttons, NO_EXPAND, NO_FILL);
		this.pack_start(row, NO_EXPAND);
#else
		row.append(_view);
		row.append(_buttons);
		this.append(row);
#endif
		if (resizable_height > 0) {
			_view.set_size_request(-1, resizable_height);
			Gtk.Separator resize_separator = new Gtk.Separator(Gtk.Orientation.HORIZONTAL);
#if CROWN_GTK3
			Gtk.EventBox resize_handle = new Gtk.EventBox();
			resize_handle.above_child = true;
			resize_handle.visible_window = false;
			resize_handle.add(resize_separator);
			_resize_handle = resize_handle;
			_resize_motion = new Gtk.EventControllerMotion(_resize_handle);
			_resize_motion.enter.connect(on_resize_handle_enter);
			_resize_motion.leave.connect(on_resize_handle_leave);
#else
			Gtk.Box resize_handle = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
			resize_handle.append(resize_separator);
			resize_handle.can_target = true;
			resize_handle.set_cursor_from_name("row-resize");
			_resize_handle = resize_handle;
#endif
			_resize_handle.set_size_request(-1, 8);

#if CROWN_GTK3
			_resize_drag = new Gtk.GestureDrag(_resize_handle);
#else
			_resize_drag = new Gtk.GestureDrag();
			_resize_handle.add_controller(_resize_drag);
#endif
			_resize_drag.set_button(Gdk.BUTTON_PRIMARY);
			_resize_drag.drag_begin.connect(on_resize_drag_begin);
			_resize_drag.drag_update.connect(on_resize_drag_update);
			_resize_drag.drag_end.connect(on_resize_drag_end);
#if CROWN_GTK3
			this.pack_start(_resize_handle, NO_EXPAND);
#else
			this.append(_resize_handle);
#endif
		}

#if CROWN_GTK3
		this.pack_start(_editor, NO_EXPAND);
#else
		this.append(_editor);
#endif

		_grid._db.objects_created.connect(on_objects_created);
		_grid._db.objects_destroyed.connect(read);
		_grid._db.objects_changed.connect(read);
	}

	public void append_button(Gtk.Button button)
	{
#if CROWN_GTK3
		_buttons.pack_start(button, NO_EXPAND, NO_FILL);
#else
		_buttons.append(button);
#endif
	}

	public void on_resize_drag_begin(double start_x, double start_y)
	{
		_resize_start_height = _view.get_allocated_height();
		if (!resize_pointer_y(out _resize_start_y)) {
			_resize_drag.set_state(Gtk.EventSequenceState.DENIED);
			return;
		}

		_resizing = true;
		_resize_drag.set_state(Gtk.EventSequenceState.CLAIMED);
	}

	public void on_resize_drag_update(double offset_x, double offset_y)
	{
		if (!_resizing)
			return;

		double pointer_y;
		if (!resize_pointer_y(out pointer_y))
			return;

		int height = _resize_start_height + (int)(pointer_y - _resize_start_y);
		if (height < 80)
			height = 80;

		_view.set_size_request(-1, height);
	}

	public void on_resize_drag_end(double offset_x, double offset_y)
	{
		if (!_resizing)
			_resize_drag.set_state(Gtk.EventSequenceState.DENIED);

		_resizing = false;
#if CROWN_GTK3
		Gdk.Cursor? cursor = _resize_pointer_inside
			? new Gdk.Cursor.from_name(Gdk.Display.get_default(), "row-resize")
			: null;
		_resize_handle.get_window().set_cursor(cursor);
#endif
	}

	public bool resize_pointer_y(out double y)
	{
		double x;
#if CROWN_GTK3
		Gdk.Event? event = Gtk.get_current_event();
#else
		unowned Gdk.Event? event = _resize_drag.get_current_event();
#endif
		if (event == null) {
			y = 0.0;
			return false;
		}

#if CROWN_GTK3
		return event.get_root_coords(out x, out y);
#else
		return event.get_position(out x, out y);
#endif
	}

#if CROWN_GTK3
	public void on_resize_handle_enter()
	{
		_resize_pointer_inside = true;
		if (_resizing)
			return;

		_resize_handle.get_window().set_cursor(new Gdk.Cursor.from_name(Gdk.Display.get_default()
			, "row-resize"
			));
	}

	public void on_resize_handle_leave()
	{
		_resize_pointer_inside = false;
		if (_resizing)
			return;

		_resize_handle.get_window().set_cursor(null);
	}
#endif /* if CROWN_GTK3 */

	public bool is_read_only()
	{
		StringId64 unit = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f);
		return _grid._component_id != GUID_ZERO
			&& _grid._db.object_type(_grid._id) == unit
			&& _grid._id != _grid._db.owner(_grid._component_id);
	}

	public Guid owner()
	{
		return _grid._component_id != GUID_ZERO ? _grid._component_id : _grid._id;
	}

	public Guid selection_anchor()
	{
		return _grid._selection_anchor_id != GUID_ZERO ? _grid._selection_anchor_id : _grid._id;
	}

	public bool can_add()
	{
		return !_definition.fixed_set && !is_read_only();
	}

	public virtual bool can_remove()
	{
		return _object_id != GUID_ZERO && can_add() && _grid._db.owner(_object_id) == owner();
	}

	public void add_to_set(Guid id)
	{
		Database db = _grid._db;
		Guid owner_id = owner();
		db.add_to_set(owner_id, db.property_index(owner_id, StringId64(_definition.name)), id);
		db.add_restore_point(ActionType.CREATE_OBJECTS
			, { id }
			, ActionTypeFlags.FROM_OBJECTS_SET_EDITOR
			);
	}

	public bool remove_selected()
	{
		if (!can_remove())
			return false;

		Guid object_id = _object_id;
		_object_id = GUID_ZERO;
		_grid._db.destroy(object_id);
		_grid._db.add_restore_point((int)ActionType.DESTROY_OBJECTS
			, { object_id }
			, ActionTypeFlags.FROM_OBJECTS_SET_EDITOR
			);
		return true;
	}

	public virtual void on_remove_clicked()
	{
		Guid anchor = selection_anchor();
		if (remove_selected())
			_grid._database_editor.selection_set({ anchor });
	}

	public virtual void focus_selected()
	{
		_view.grab_focus();
	}

	public void on_objects_created(Guid?[] object_ids, uint32 flags)
	{
		if ((flags& ActionTypeFlags.FROM_OBJECTS_SET_EDITOR) != 0) {
			Guid owner_id = owner();
			GLib.GenericSet<Guid?> children = guid_set_new();
			foreach (Guid? child_id in _grid._db.get_set(owner_id
				, _grid._db.property_index(owner_id, StringId64(_definition.name))
				))
				children.add(child_id);

			for (int ii = object_ids.length - 1; ii >= 0; --ii) {
				if (!children.contains(object_ids[ii]))
					continue;

				_object_id = object_ids[ii];
				read();
				focus_selected();
				return;
			}
		}

		read();
	}

	public virtual void select_object(Guid id)
	{
		_object_id = id;
		_remove.sensitive = can_remove();
		if (id == GUID_ZERO) {
			_editor_grid = null;
			clear_editor();
			return;
		}

		if (_editor_grid == null || !Guid.equal_func(_editor_grid._id, _object_id)) {
			clear_editor();
			int child_depth = _grid._max_subobject_depth > 0
				? _grid._max_subobject_depth - 1
				: _grid._max_subobject_depth
				;
			_editor_grid = new PropertyGrid.from_object(_object_id
				, _grid._db
				, _grid._database_editor
				, selection_anchor()
				, child_depth
				);
			bool read_only = is_read_only();
			Guid instance_owner_id = read_only ? _grid._id : owner();
			if (read_only || _grid._db.owner(_object_id) != instance_owner_id) {
				_editor_grid._instance_owner_id = instance_owner_id;
				_editor_grid._instance_set_key = read_only
					? "modified_components.#" + _grid._component_id.to_string()
					+ "." + _definition.name
					: _definition.name;
				_editor_grid.instance_created.connect(on_instance_created);
			}
#if CROWN_GTK3
			_editor.pack_start(_editor_grid, NO_EXPAND);
#else
			_editor.append(_editor_grid);
#endif
		}

		_editor_grid.sensitive = true;
		_editor_grid.read_properties();

#if CROWN_GTK3
		_editor.show_all();
#endif
	}

	public void on_instance_created(Guid id)
	{
		_object_id = id;
	}

#if CROWN_GTK3
	public static void destroy_widget(Gtk.Widget widget)
	{
		widget.destroy();
	}
#endif

	public void clear_editor()
	{
#if CROWN_GTK3
		_editor.foreach(destroy_widget);
#else
		Gtk.Widget? child = _editor.get_first_child();
		while (child != null) {
			Gtk.Widget? next = child.get_next_sibling();
			_editor.remove(child);
			child = next;
		}
#endif
	}

	public void read()
	{
		if (_grid._id == GUID_ZERO || !_grid._db.is_alive(_grid._id)) {
			read_items(GUID_ZERO, {}, GUID_ZERO);
			select_object(GUID_ZERO);
			return;
		}

		_add.sensitive = can_add();

		Guid owner_id = owner();
		Guid?[] children;
		StringId64 unit_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f);
		if (_grid._component_id != GUID_ZERO && _grid._db.object_type(_grid._id) == unit_type) {
			Unit unit = Unit(_grid._db, _grid._id);
			Guid component = _grid._component_id;
			uint32 key = unit._db.property_index(component, StringId64(_definition.name));
			var component_children = (GLib.GenericSet<Guid?>)unit.get_component_property(component
				, key
				, guid_set_new()
				);
			GLib.GenericArray<Guid?> live_children = new GLib.GenericArray<Guid?>();
			foreach (unowned Guid? child_id in component_children) {
				if (_grid._db.is_alive(child_id))
					live_children.add(child_id);
			}

			children = live_children.steal();
		} else {
			children = _grid._db.get_set(owner_id
				, _grid._db.property_index(owner_id, StringId64(_definition.name))
				);
		}

		select_object(read_items(owner_id, children, _object_id));
	}
}

} /* namespace Crown */
