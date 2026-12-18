/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public class PropertyGrid : Gtk.Grid
{
	GLib.ActionEntry[] actions =
	{
		{ "remove",         on_remove,         null, null },
		{ "reset_property", on_reset_property, "s",  null },
	};

	public Expander? _expander;
	public Gtk.GestureSingle _controller_click;
	public GLib.SimpleActionGroup _action_group;
	public Database? _db;
	public StringId64 _type;
	public Guid _id;
	public Guid _component_id;
	public int _rows;
	public double _order;
	public bool _visible;
	public Gtk.SizeGroup? _label_size_group;
	public InputBool? _expander_input_bool;
	public Gtk.Widget? _expander_input_label;
	public int _expander_input_row;
	public DatabaseEditor? _database_editor;
	public int _max_subobject_depth;
	public Guid _selection_anchor_id;
	public Guid _instance_owner_id;
	public string? _instance_set_key;
	public bool _instance_pending_restore;
	public signal void instance_created(Guid id);

	public GLib.HashTable<string, Gtk.GestureSingle> _gestures;
	public GLib.HashTable<string, InputField> _widgets;
	public GLib.HashTable<InputField, PropertyDefinition?> _definitions;
	public GLib.GenericArray<SetEditor> _object_sets;

	public void on_remove(GLib.SimpleAction action, GLib.Variant? param)
	{
		StringId64 component_type = _type;
		Guid unit_id = _id;
		Unit unit = Unit(_db, unit_id);

		Guid component_id;
		if (!unit.has_component(out component_id, component_type))
			return;

		GLib.GenericArray<StringId64?> dependents = new GLib.GenericArray<StringId64?>();
		// Do not remove if any other component needs us.
		Unit._component_registry.foreach((registered_type, dependencies_value) => {
				Guid dummy;
				if (!unit.has_component(out dummy, registered_type))
					return;

				foreach (unowned StringId64? dependency in dependencies_value) {
					if (component_type == dependency) {
						dependents.add(registered_type);
						break;
					}
				}
			});

		if (dependents.length > 0) {
			StringBuilder sb = new StringBuilder();
			sb.append(_("Cannot remove %s due to the following dependencies:\n\n").printf(_db.type_name(component_type)));
			for (int i = 0; i < dependents.length; ++i)
				sb.append("• %s\n".printf(_db.type_name(dependents[i])));

			Gtk.MessageDialog md = new Gtk.MessageDialog(null
				, Gtk.DialogFlags.MODAL
				, Gtk.MessageType.WARNING
				, Gtk.ButtonsType.OK
				, sb.str
				);
			md.set_default_response(Gtk.ResponseType.OK);

			md.response.connect(() => { md.destroy(); });
#if CROWN_GTK3
			md.show_all();
#else
			md.show();
#endif
			return;
		} else {
			unit.remove_component_type(component_type);
		}
	}

	public void on_reset_property(GLib.SimpleAction action, GLib.Variant? param)
	{
		string property_name = param.get_string();

		InputField field = _widgets[property_name];
		PropertyDefinition? def = _definitions[field];
		if (def.type == PropertyType.VECTOR3 && def.editor == PropertyEditorType.COLOR)
			field.set_union_value(Vector4.from_vector3((Vector3)def.deffault));
		else if (def.type == PropertyType.QUATERNION && (def.editor == PropertyEditorType.COLOR || def.editor == PropertyEditorType.VECTOR)) {
			Quaternion value = (Quaternion)def.deffault;
			field.set_union_value(Vector4(value.x, value.y, value.z, value.w));
		} else
			field.set_union_value(def.deffault);
	}

	public void on_project_files_changed()
	{
		if (_db == null
			|| _id == GUID_ZERO
			|| !_db.is_alive(_id)
			|| (_component_id != GUID_ZERO && !_db.is_alive(_component_id))
			)
			return;

		read_properties();
	}

	public override void dispose()
	{
		if (_db != null) {
			_db._project.file_added.disconnect(on_project_files_changed);
			_db._project.file_changed.disconnect(on_project_files_changed);
			_db._project.file_removed.disconnect(on_project_files_changed);
		}

		base.dispose();
	}

	public void on_expander_button_released(int n_press, double x, double y)
	{
		if (_controller_click.get_current_button() == Gdk.BUTTON_SECONDARY) {
			GLib.Menu menu = new GLib.Menu();
			GLib.MenuItem mi;

			if (_db != null && _db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f) && _component_id != GUID_ZERO) {
				mi = new GLib.MenuItem(_("Remove Component"), null);
				mi.set_action_and_target_value("object.remove", null);
				menu.append_item(mi);
			}

			if (menu.get_n_items() > 0) {
#if CROWN_GTK3
				Gtk.Popover popover = new Gtk.Popover.from_model(null, menu);
				popover.set_relative_to(this);
#else
				Gtk.PopoverMenu popover = new Gtk.PopoverMenu.from_model(menu);
				popover.set_parent(_expander);
#endif
				popover.set_pointing_to({ (int)x, (int)y, 1, 1 });
				popover.set_position(Gtk.PositionType.BOTTOM);
				popover.popup();
			}
		}
	}

	public PropertyGrid(Database? db = null
		, DatabaseEditor? database_editor = null
		, Guid selection_anchor_id = GUID_ZERO
		, int max_subobject_depth = -1
		)
	{
		assert(max_subobject_depth >= -1);

		this.row_spacing = 4;
		this.row_homogeneous = true;
		this.column_spacing = 12;

		// Data
		_expander = null;
		_db = db;
		_database_editor = database_editor;
		_max_subobject_depth = max_subobject_depth;
		_id = GUID_ZERO;
		_component_id = GUID_ZERO;
		_rows = 0;
		_order = 0.0;
		_visible = true;
		_label_size_group = null;
		_expander_input_bool = null;
		_expander_input_label = null;
		_expander_input_row = -1;
		_selection_anchor_id = selection_anchor_id;
		_instance_owner_id = GUID_ZERO;
		_instance_set_key = null;
		_instance_pending_restore = false;

		_gestures = new GLib.HashTable<string, Gtk.GestureSingle>(GLib.str_hash, GLib.str_equal);
		_widgets = new GLib.HashTable<string, InputField>(GLib.str_hash, GLib.str_equal);
		_definitions = new GLib.HashTable<InputField, PropertyDefinition?>(GLib.direct_hash, GLib.direct_equal);
		_object_sets = new GLib.GenericArray<SetEditor>();

		_action_group = new GLib.SimpleActionGroup();
		_action_group.add_action_entries(actions, this);
		this.insert_action_group("object", _action_group);

		if (_db != null) {
			_db._project.file_added.connect(on_project_files_changed);
			_db._project.file_changed.connect(on_project_files_changed);
			_db._project.file_removed.connect(on_project_files_changed);
		}
	}

	public PropertyGrid.from_object_type(StringId64 type
		, Database db
		, DatabaseEditor? database_editor = null
		, Guid selection_anchor_id = GUID_ZERO
		, int max_subobject_depth = -1
		)
	{
		this(db, database_editor, selection_anchor_id, max_subobject_depth);
		if ((db.type_flags(type) & ObjectTypeFlags.LEAF) != 0)
			_max_subobject_depth = -1;

		_order = db.type_info(type).ui_order;
		_type = type;
		add_object_type(db.object_definition(type));
	}

	public PropertyGrid.from_object(Guid id
		, Database db
		, DatabaseEditor? database_editor = null
		, Guid selection_anchor_id = GUID_ZERO
		, int max_subobject_depth = -1
		)
	{
		this.from_object_type(db.object_type(id), db, database_editor, selection_anchor_id, max_subobject_depth);
		_id = id;
	}

	public void set_expander(Expander e)
	{
		assert(_expander == null);

		_expander = e;

#if CROWN_GTK3
		_controller_click = new Gtk.GestureMultiPress(e);
		((Gtk.GestureMultiPress)_controller_click).released.connect(on_expander_button_released);
#else
		_controller_click = new Gtk.GestureClick();
		((Gtk.GestureClick)_controller_click).released.connect(on_expander_button_released);
		e.add_controller(_controller_click);
#endif
		_controller_click.set_button(0);
	}

	public void set_label_size_group(Gtk.SizeGroup size_group)
	{
		assert(_label_size_group == null);

		_label_size_group = size_group;
		if (_visible)
			add_labels_to_size_group();
	}

	private void add_labels_to_size_group()
	{
		if (_label_size_group == null)
			return;

		for (int row = 0; row < _rows; ++row) {
			Gtk.Widget? child = this.get_child_at(0, row);
			if (child != null)
				_label_size_group.add_widget(child);
		}
	}

	private void remove_labels_from_size_group()
	{
		if (_label_size_group == null)
			return;

		for (int row = 0; row < _rows; ++row) {
			Gtk.Widget? child = this.get_child_at(0, row);
			if (child != null)
				_label_size_group.remove_widget(child);
		}
	}

	public void show_grid()
	{
		if (_visible)
			return;

		_visible = true;
		add_labels_to_size_group();
	}

	public void hide_grid()
	{
		if (!_visible)
			return;

		remove_labels_from_size_group();
		_visible = false;
	}

	public Gtk.Widget add_row(string label, Gtk.Widget w, string? tooltip = null)
	{
		Gtk.Label l = new Gtk.Label(label);
		l.ellipsize = Pango.EllipsizeMode.END;
		l.xalign = 1.0f;
		l.yalign = 0.5f;
		l.set_tooltip_text(tooltip);
		if (_visible && _label_size_group != null)
			_label_size_group.add_widget(l);

		w.hexpand = true;

		this.attach(l, 0, (int)_rows);
		this.attach(w, 1, (int)_rows);
		++_rows;

		return l;
	}

	public InputBool? steal_enabled_input_bool()
	{
		if (_expander_input_bool == null)
			return null;

		assert(_expander_input_label != null);
		assert(_expander_input_row >= 0);

		InputBool input_bool = (InputBool)_expander_input_bool;
		Gtk.Widget input_label = (Gtk.Widget)_expander_input_label;
		if (_visible && _label_size_group != null)
			_label_size_group.remove_widget(input_label);

		this.remove(input_bool);
		this.remove(input_label);
		this.remove_row(_expander_input_row);
		--_rows;

		_expander_input_bool = null;
		_expander_input_label = null;
		_expander_input_row = -1;

		return input_bool;
	}

	public void add_object_type(PropertyDefinition[] properties)
	{
		int[] property_groups = new int[properties.length];
		uint[] group_sizes = new uint[properties.length];
		Gtk.Box?[] group_boxes = new Gtk.Box?[properties.length];
		Gtk.SizeGroup?[] group_input_size_groups = new Gtk.SizeGroup?[properties.length];
		int pi;

		// Assign matching properties to a group led by its first property.
		for (pi = 0; pi < properties.length; ++pi) {
			property_groups[pi] = -1;
			PropertyDefinition def = properties[pi];
			if (def.hidden || def.type == PropertyType.OBJECTS_SET)
				continue;

			int dot = def.name.last_index_of_char('.');
			int underscore = def.name.last_index_of_char('_');
			if (underscore <= dot + 1 || underscore == def.name.length - 1)
				continue;

			int group_index = pi;
			string group = def.name.substring(0, underscore);
			for (int ii = 0; ii < pi; ++ii) {
				PropertyDefinition other = properties[ii];
				if (property_groups[ii] == -1 || other.type != def.type)
					continue;

				int other_underscore = other.name.last_index_of_char('_');
				if (group == other.name
					|| group == other.name.substring(0, other_underscore)
					) {
					group_index = property_groups[ii];
					break;
				}
			}

			property_groups[pi] = group_index;
			group_sizes[group_index]++;
		}

		pi = 0;
		foreach (PropertyDefinition def in properties) {
			int group_index = property_groups[pi++];
			bool expression = def.type == PropertyType.STRING
				&& (def.editor == PropertyEditorType.EXPRESSION || def.editor == PropertyEditorType.ANGLE);

			// Create input field.
			InputField? p = null;

			switch (def.type) {
			case PropertyType.BOOL:
				p = new InputBool();
				break;
			case PropertyType.UINT32:
				p = new InputUint32((uint32)def.deffault, (uint32)def.min, (uint32)def.max);
				break;
			case PropertyType.UINT64:
				p = new InputUint64((uint64)def.deffault, (uint64)def.min, (uint64)def.max);
				break;
			case PropertyType.DOUBLE:
				if (def.editor == PropertyEditorType.ANGLE)
					p = new InputAngle((double)def.deffault, (double)def.min, (double)def.max);
				else
					p = new InputDouble((double)def.deffault
						, (double)def.min
						, (double)def.max
						, InputDouble.DEFAULT_PREVIEW_DECIMALS
						, InputDouble.DEFAULT_EDIT_DECIMALS
						, def.input_double_flags
						);
				break;
			case PropertyType.STRING:
				if (expression)
					p = new InputExpression((string)def.deffault
						, def.min == null ? -double.MAX : (double)def.min
						, def.max == null ? double.MAX : (double)def.max
						, def.editor == PropertyEditorType.ANGLE ? InputExpression.Mode.ANGLE : InputExpression.Mode.NUMBER
						);
				else if (def.editor == PropertyEditorType.ENUM)
					p = new InputEnum((string)def.deffault, def.enum_labels, def.enum_values);
				else
					p = new InputString();
				break;
			case PropertyType.VECTOR3:
				if (def.editor == PropertyEditorType.COLOR)
					p = new InputColor4(InputColorChannels.RGB);
				else if (def.editor == PropertyEditorType.ANGLE)
					p = new InputAngle3((Vector3)def.deffault, (Vector3)def.min, (Vector3)def.max);
				else
					p = new InputVector3((Vector3)def.deffault, (Vector3)def.min, (Vector3)def.max);
				break;
			case PropertyType.QUATERNION:
				if (def.editor == PropertyEditorType.COLOR)
					p = new InputColor4(InputColorChannels.RGBA);
				else if (def.editor == PropertyEditorType.VECTOR) {
					Quaternion value = (Quaternion)def.deffault;
					Quaternion min = (Quaternion)def.min;
					Quaternion max = (Quaternion)def.max;
					p = new InputVector4(Vector4(value.x, value.y, value.z, value.w)
						, Vector4(min.x, min.y, min.z, min.w)
						, Vector4(max.x, max.y, max.z, max.w)
						, InputDouble.DEFAULT_PREVIEW_DECIMALS
						);
				} else
					p = new InputQuaternion();
				break;
			case PropertyType.RESOURCE:
				p = new InputResource(def.resource_type);
				((InputResource)p)._nullable = (string?)def.deffault == null;
				break;
			case PropertyType.REFERENCE:
				p = new InputObject(def.object_type, _db);
				break;
			case PropertyType.OBJECTS_SET:
				SetEditor? set_editor = create_set_editor(this, def);
				if (set_editor == null)
					continue;

				this.row_homogeneous = false;
				_object_sets.add(set_editor);

				if (!def.hidden) {
					Gtk.Widget label = add_row(def.label, set_editor, def.tooltip);
					label.valign = Gtk.Align.START;
				}

				continue;
			default:
				assert(false);
				break;
			}

			p.value_changed.connect(on_property_value_changed);

			Gtk.GestureSingle click;
#if CROWN_GTK3
			click = new Gtk.GestureMultiPress(p);
#else
			click = new Gtk.GestureClick();
#endif
			click.set_propagation_phase(Gtk.PropagationPhase.CAPTURE);
			click.set_button(Gdk.BUTTON_SECONDARY);
#if CROWN_GTK3
			((Gtk.GestureMultiPress)click).pressed.connect((n_press, x, y) => {
#else
			((Gtk.GestureClick)click).pressed.connect((n_press, x, y) => {
#endif
					if (click.get_current_button() != Gdk.BUTTON_SECONDARY)
						return;
#if !CROWN_GTK3
					// Do not open a modal popover for the drag-cancel press.
					if ((click.get_current_event_state() & Gdk.ModifierType.BUTTON1_MASK) != 0)
						return;
#endif

					GLib.Menu menu = new GLib.Menu();
					GLib.MenuItem mi;

					if (_db != null) {
						mi = new GLib.MenuItem(_("Reset to default"), null);
						mi.set_action_and_target_value("object.reset_property", new GLib.Variant.string(def.name));
						menu.append_item(mi);
					}

					if (menu.get_n_items() > 0) {
#if CROWN_GTK3
						Gtk.Popover popover = new Gtk.Popover.from_model(null, menu);
						popover.set_relative_to(p);
#else
						Gtk.PopoverMenu popover = new Gtk.PopoverMenu.from_model(menu);
						popover.set_parent(p);
#endif
						popover.set_position(Gtk.PositionType.BOTTOM);
						popover.popup();
					}
				});
#if !CROWN_GTK3
			p.add_controller(click);
#endif

			_gestures[def.name] = click;
			_widgets[def.name] = p;
			_definitions[p] = def;

			if (!def.hidden) {
				bool grouped = group_index != -1 && group_sizes[group_index] > 1;

				if (grouped) {
					// Create or retrieve the group's row and input size group.
					int underscore = def.name.last_index_of_char('_');
					string group = def.name.substring(0, underscore);
					string suffix = def.name.substring(underscore + 1);
					bool first = group_boxes[group_index] == null;
					Gtk.Box box;
					Gtk.SizeGroup input_size_group;
					if (first) {
						box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
						group_boxes[group_index] = box;
						input_size_group = new Gtk.SizeGroup(Gtk.SizeGroupMode.HORIZONTAL);
						group_input_size_groups[group_index] = input_size_group;
					} else {
						box = (Gtk.Box)group_boxes[group_index];
						input_size_group = (Gtk.SizeGroup)group_input_size_groups[group_index];
					}

					bool axis = (def.type == PropertyType.DOUBLE || expression)
						&& (suffix == "x" || suffix == "y" || suffix == "z" || suffix == "w")
						;

					// Merge the first suffix into the row label; label later fields inline.
					Gtk.Widget member = p;
					if (first && (expression || suffix == "min")) {
						add_row(def.label, box, def.tooltip);
					} else if (first) {
						string label = camel_case(group.substring(group.last_index_of_char('.') + 1));
						if (!axis)
							label += " " + camel_case(suffix);
						add_row(label, box, def.tooltip);
					} else if (!axis || suffix == "x") {
						Gtk.Box labeled_field = new Gtk.Box(Gtk.Orientation.HORIZONTAL, (int)this.column_spacing);
						Gtk.Label label = new Gtk.Label(axis || suffix == "max"
							? def.label
							: camel_case(suffix));
						label.xalign = 1.0f;
						label.yalign = 0.5f;
						label.set_tooltip_text(def.tooltip);
#if CROWN_GTK3
						labeled_field.pack_start(label, false, false);
						labeled_field.pack_start(p, true, true);
#else
						labeled_field.append(label);
						labeled_field.append(p);
#endif
						member = labeled_field;
					}

					if (axis) {
#if CROWN_GTK3
						p.get_style_context().add_class("axis");
						p.get_style_context().add_class(suffix);
#else
						p.add_css_class("axis");
						p.add_css_class(suffix);
#endif
					}

					input_size_group.add_widget(p);
					p.set_tooltip_text(def.tooltip);
					p.hexpand = true;
					member.hexpand = true;
#if CROWN_GTK3
					box.pack_start(member, true, true);
#else
					box.append(member);
#endif
				} else {
					Gtk.Widget label = add_row(def.label, p, def.tooltip);

					if (def.type == PropertyType.BOOL
						&& (def.name == "enabled" || def.name.has_suffix(".enabled"))
						) {
						assert(_expander_input_bool == null);
						_expander_input_bool = (InputBool)p;
						_expander_input_label = label;
						_expander_input_row = _rows - 1;
						p.set_tooltip_text(def.tooltip);
					}
				}
			}
		}
	}

	// Returns true if the property was written.
	// The property is written to database only if its value
	// differs than the value stored in the database.
	public bool write_property_if_changed(PropertyDefinition def, GLib.Value? new_value)
	{
		bool changed = false;

		if (def.type == PropertyType.BOOL) {
			if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit u = Unit(_db, _id);
				if (u.get_component_bool(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (bool)def.deffault) != new_value) {
					u.set_component_bool(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (bool)new_value);
					changed = true;
				}
			} else {
				if (_db.get_bool(_id, _db.property_index(_id, StringId64(def.name)), (bool)def.deffault) != new_value) {
					_db.set_bool(_id, _db.property_index(_id, StringId64(def.name)), (bool)new_value);
					changed = true;
				}
			}
		} else if (def.type == PropertyType.UINT32) {
			bool component = _db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f);
			uint32 property = _db.property_index(component ? _component_id : _id, StringId64(def.name));
			uint32 value = (uint32)new_value;
			uint32 old = component
				? Unit(_db, _id).get_component_uint32(_component_id, property, (uint32)def.deffault)
				: _db.get_uint32(_id, property, (uint32)def.deffault);
			if (old != value) {
				if (component)
					Unit(_db, _id).set_component_uint32(_component_id, property, value);
				else
					_db.set_uint32(_id, property, value);
				changed = true;
			}
		} else if (def.type == PropertyType.UINT64) {
			bool component = _db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f);
			uint32 property = _db.property_index(component ? _component_id : _id, StringId64(def.name));
			uint64 value = (uint64)new_value;
			uint64 old = component
				? Unit(_db, _id).get_component_uint64(_component_id, property, (uint64)def.deffault)
				: _db.get_uint64(_id, property, (uint64)def.deffault);
			if (old != value) {
				if (component)
					Unit(_db, _id).set_component_uint64(_component_id, property, value);
				else
					_db.set_uint64(_id, property, value);
				changed = true;
			}
		} else if (def.type == PropertyType.DOUBLE) {
			if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit u = Unit(_db, _id);
				if (u.get_component_double(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (double)def.deffault) != new_value) {
					u.set_component_double(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (double)new_value);
					changed = true;
				}
			} else {
				if (_db.get_double(_id, _db.property_index(_id, StringId64(def.name)), (double)def.deffault) != new_value) {
					_db.set_double(_id, _db.property_index(_id, StringId64(def.name)), (double)new_value);
					changed = true;
				}
			}
		} else if (def.type == PropertyType.STRING) {
			if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit u = Unit(_db, _id);
				if (u.get_component_string(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (string)def.deffault) != (string)new_value) {
					u.set_component_string(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (string)new_value);
					changed = true;
				}
			} else {
				if (_db.get_string(_id, _db.property_index(_id, StringId64(def.name)), (string)def.deffault) != (string)new_value) {
					_db.set_string(_id, _db.property_index(_id, StringId64(def.name)), (string)new_value);
					changed = true;
				}
			}
		} else if (def.type == PropertyType.VECTOR3) {
			// Reassigning new_value to a temporary Vector3 leaves a dangling GValue.
			Vector3 value = def.editor == PropertyEditorType.COLOR
				? ((Vector4)new_value).to_vector3()
				: (Vector3)new_value
				;
			if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit u = Unit(_db, _id);
				if (Vector3.equal_func(u.get_component_vector3(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (Vector3)def.deffault), value) == false) {
					u.set_component_vector3(_component_id, u._db.property_index(_component_id, StringId64(def.name)), value);
					changed = true;
				}
			} else {
				if (Vector3.equal_func(_db.get_vector3(_id, _db.property_index(_id, StringId64(def.name)), (Vector3)def.deffault), value) == false) {
					_db.set_vector3(_id, _db.property_index(_id, StringId64(def.name)), value);
					changed = true;
				}
			}
		} else if (def.type == PropertyType.QUATERNION) {
			bool component = _db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f);
			uint32 property = _db.property_index(component ? _component_id : _id, StringId64(def.name));
			Quaternion value;
			if (def.editor == PropertyEditorType.COLOR || def.editor == PropertyEditorType.VECTOR) {
				Vector4 input = (Vector4)new_value;
				value = Quaternion(input.x, input.y, input.z, input.w);
			} else {
				value = (Quaternion)new_value;
			}
			Quaternion old = component
				? Unit(_db, _id).get_component_quaternion(_component_id, property, (Quaternion)def.deffault)
				: _db.get_quaternion(_id, property, (Quaternion)def.deffault);
			if (!Quaternion.equal_func(old, value)) {
				if (component)
					Unit(_db, _id).set_component_quaternion(_component_id, property, value);
				else
					_db.set_quaternion(_id, property, value);
				changed = true;
			}
		} else if (def.type == PropertyType.RESOURCE) {
			if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit u = Unit(_db, _id);
				if (u.get_component_resource(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (string?)def.deffault) != (string?)new_value) {
					u.set_component_resource(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (string?)new_value);
					changed = true;
				}
			} else {
				if (_db.get_resource(_id, _db.property_index(_id, StringId64(def.name)), (string?)def.deffault) != (string?)new_value) {
					_db.set_resource(_id, _db.property_index(_id, StringId64(def.name)), (string?)new_value);
					changed = true;
				}
			}
		} else if (def.type == PropertyType.REFERENCE) {
			if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit u = Unit(_db, _id);
				if (Guid.equal_func(u.get_component_reference(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (Guid)def.deffault), (Guid)new_value) == false) {
					u.set_component_reference(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (Guid)new_value);
					changed = true;
				}
			} else {
				if (Guid.equal_func(_db.get_reference(_id, _db.property_index(_id, StringId64(def.name)), (Guid)def.deffault), (Guid)new_value) == false) {
					_db.set_reference(_id, _db.property_index(_id, StringId64(def.name)), (Guid)new_value);
					changed = true;
				}
			}
		} else {
			loge("Unknown property type");
		}

		return changed;
	}

	public void ensure_local_object()
	{
		if (_instance_owner_id == GUID_ZERO || _db.owner(_id) == _instance_owner_id)
			return;
		assert(_instance_set_key != null);

		Guid prefab_id = _id;
		Guid id = Guid.new_guid();
		_db.create_from_prefab(id, prefab_id);
		uint32 property = _instance_set_key.has_prefix("modified_components.#")
			? Unit(_db, _instance_owner_id).override_property_index(_instance_set_key)
			: _db.property_index(_instance_owner_id, StringId64(_instance_set_key));
		_db.add_to_set(_instance_owner_id, property, id);
		_id = id;
		_instance_pending_restore = true;
		instance_created(id);
	}

	public void on_property_value_changed(InputField p, int undo_redo)
	{
		if (p.is_inconsistent())
			return;
		if (_id == GUID_ZERO || !_db.is_alive(_id))
			return;
		if (undo_redo == -1 && _instance_owner_id != GUID_ZERO && _db.owner(_id) != _instance_owner_id)
			return;

		PropertyDefinition def = _definitions[p];
		GLib.GenericArray<PropertyDefinition?> dynamic_properties = new GLib.GenericArray<PropertyDefinition?>();
		GLib.GenericArray<GLib.Value?> dynamic_values = new GLib.GenericArray<GLib.Value?>();
		bool changed = false;

		save_dynamic_properties_values(ref dynamic_properties, ref dynamic_values);
		read_dynamic_properties_ranges_except({ def });
		ensure_local_object();

		UndoRedo? ur = null;
		if (undo_redo == 0 || undo_redo == -1)
			ur = _db.disable_undo();

		changed = restore_dynamic_properties_values_except(dynamic_properties, dynamic_values, { def }) || changed;
		changed = write_property_if_changed(def, p.union_value()) || changed;

		if ((changed || _instance_pending_restore) && undo_redo != -1)
			commit_changes(undo_redo);

		if (undo_redo == 0 || undo_redo == -1)
			_db.restore_undo(ur);

		if (_database_editor != null && _selection_anchor_id != GUID_ZERO)
			_database_editor.selection_set({ _selection_anchor_id });
	}

	public void commit_changes(int undo_redo = 1)
	{
		StringId64 unit = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f);
		Guid changed_id = _instance_owner_id != GUID_ZERO
			&& _db.object_type(_instance_owner_id) == unit
			? _instance_owner_id
			: _id;
		_db.add_restore_point(ActionType.CHANGE_OBJECTS, new Guid?[] { changed_id });
		if (undo_redo != 0)
			_instance_pending_restore = false;
	}

	public void read_all_properties()
	{
		GLib.HashTableIter<InputField, PropertyDefinition?> iter = GLib.HashTableIter<InputField, PropertyDefinition?>(_definitions);
		unowned InputField p;
		unowned PropertyDefinition? def;
		while (iter.next(out p, out def)) {
				p.value_changed.disconnect(on_property_value_changed);

				if (def.type == PropertyType.BOOL) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_bool(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (bool)def.deffault));
					} else {
						p.set_union_value(_db.get_bool(_id, _db.property_index(_id, StringId64(def.name)), (bool)def.deffault));
					}
				} else if (def.type == PropertyType.UINT32) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_uint32(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (uint32)def.deffault));
					} else {
						p.set_union_value(_db.get_uint32(_id, _db.property_index(_id, StringId64(def.name)), (uint32)def.deffault));
					}
				} else if (def.type == PropertyType.UINT64) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_uint64(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (uint64)def.deffault));
					} else {
						p.set_union_value(_db.get_uint64(_id, _db.property_index(_id, StringId64(def.name)), (uint64)def.deffault));
					}
				} else if (def.type == PropertyType.DOUBLE) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_double(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (double)def.deffault));
					} else {
						p.set_union_value(_db.get_double(_id, _db.property_index(_id, StringId64(def.name)), (double)def.deffault));
					}
				} else if (def.type == PropertyType.STRING) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_string(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (string)def.deffault));
					} else {
						p.set_union_value(_db.get_string(_id, _db.property_index(_id, StringId64(def.name)), (string)def.deffault));
					}
				} else if (def.type == PropertyType.VECTOR3) {
					Vector3 value;
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						value = u.get_component_vector3(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (Vector3)def.deffault);
					} else {
						value = _db.get_vector3(_id, _db.property_index(_id, StringId64(def.name)), (Vector3)def.deffault);
					}
					if (def.editor == PropertyEditorType.COLOR)
						p.set_union_value(Vector4.from_vector3(value));
					else
						p.set_union_value(value);
				} else if (def.type == PropertyType.QUATERNION) {
					Quaternion value;
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f))
						value = Unit(_db, _id).get_component_quaternion(_component_id, _db.property_index(_component_id, StringId64(def.name)), (Quaternion)def.deffault);
					else
						value = _db.get_quaternion(_id, _db.property_index(_id, StringId64(def.name)), (Quaternion)def.deffault);
					if (def.editor == PropertyEditorType.COLOR || def.editor == PropertyEditorType.VECTOR)
						p.set_union_value(Vector4(value.x, value.y, value.z, value.w));
					else
						p.set_union_value(value);
				} else if (def.type == PropertyType.RESOURCE) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_resource(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (string?)def.deffault));
					} else {
						p.set_union_value(_db.get_resource(_id, _db.property_index(_id, StringId64(def.name)), (string?)def.deffault));
					}
				} else if (def.type == PropertyType.REFERENCE) {
					if (_db.object_type(_id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
						Unit u = Unit(_db, _id);
						p.set_union_value(u.get_component_reference(_component_id, u._db.property_index(_component_id, StringId64(def.name)), (Guid)def.deffault));
					} else {
						p.set_union_value(_db.get_reference(_id, _db.property_index(_id, StringId64(def.name)), (Guid)def.deffault));
					}
				} else {
					loge("Unknown property value type");
				}

			p.value_changed.connect(on_property_value_changed);
		}
	}

	public virtual void read_properties()
	{
		read_all_properties();
		read_dynamic_properties_ranges();
		read_all_properties();
		for (int i = 0; i < _object_sets.length; ++i)
			_object_sets[i].read();
	}

	public void read_dynamic_properties_ranges_except(PropertyDefinition[] excluded)
	{
		GLib.HashTableIter<InputField, PropertyDefinition?> iter = GLib.HashTableIter<InputField, PropertyDefinition?>(_definitions);
		unowned InputField p;
		unowned PropertyDefinition? def;
		while (iter.next(out p, out def)) {
				int i;

				// Skip if excluded.
				for (i = 0; i < excluded.length; ++i) {
					if (excluded[i].name == def.name)
						break;
				}
				if (i != excluded.length)
					continue;

				// Read range.
				if (def.enum_callback != null) {
					InputField field = _widgets[def.name];
					InputField parent_p = _widgets[def.enum_property];

					field.value_changed.disconnect(on_property_value_changed);
					def.enum_callback(parent_p, (InputEnum)field, _db._project);
					field.value_changed.connect(on_property_value_changed);
				} else if (def.resource_callback != null) {
					InputField field = _widgets[def.name];
					InputField parent_p = _widgets[def.enum_property];

					field.value_changed.disconnect(on_property_value_changed);
					def.resource_callback(parent_p, (InputResource)field, _db._project);
					field.value_changed.connect(on_property_value_changed);
			}
		}
	}

	public void read_dynamic_properties_ranges()
	{
		read_dynamic_properties_ranges_except({});
	}

	public void save_dynamic_properties_values(ref GLib.GenericArray<PropertyDefinition?> properties, ref GLib.GenericArray<GLib.Value?> values)
	{
		GLib.GenericArray<PropertyDefinition?> properties_local = properties;
		GLib.GenericArray<GLib.Value?> values_local = values;

		GLib.HashTableIter<InputField, PropertyDefinition?> iter = GLib.HashTableIter<InputField, PropertyDefinition?>(_definitions);
		unowned InputField p;
		unowned PropertyDefinition? def;
		while (iter.next(out p, out def)) {
				if (def.enum_callback != null) {
					InputField field = _widgets[def.name];

					properties_local.add(def);
					values_local.add(field.union_value());
				} else if (def.resource_callback != null) {
					InputField field = _widgets[def.name];

					properties_local.add(def);
					values_local.add(field.union_value());
			}
		}
	}

	public bool restore_dynamic_properties_values_except(GLib.GenericArray<PropertyDefinition?> properties, GLib.GenericArray<GLib.Value?> values, PropertyDefinition[] excluded)
	{
		bool changed = false;

		for (int i = 0; i < properties.length; ++i) {
			PropertyDefinition def = properties[i];
			GLib.Value val = values[i];
			InputField p = _widgets[def.name];
			int j;

			// Skip if excluded.
			for (j = 0; j < excluded.length; ++j) {
				if (excluded[j].name == def.name)
					break;
			}
			if (j != excluded.length)
				continue;

			// Restore value.
			p.value_changed.disconnect(on_property_value_changed);

			if (def.enum_callback != null) {
				p.set_union_value(val);

				if (p.is_inconsistent() || !p.is_inconsistent() && (string)p.union_value() != (string)val)
					p.set_union_value(((InputEnum)p).any_valid_id());
			} else if (def.resource_callback != null) {
				p.set_union_value(val);
			}

			p.value_changed.connect(on_property_value_changed);

			changed = write_property_if_changed(def, p.union_value()) || changed;
		}

		return changed;
	}

	public bool restore_dynamic_properties_values(GLib.GenericArray<PropertyDefinition?> properties, GLib.GenericArray<GLib.Value?> values)
	{
		return restore_dynamic_properties_values_except(properties, values, {});
	}
}

public class PropertyGridSet : Gtk.Box
{
	public Gtk.ListBox _list_box;
	public Gtk.SizeGroup _label_size_group;
	public Expander? _sole_visible_expander;

	public PropertyGridSet()
	{
		Object(orientation: Gtk.Orientation.VERTICAL, spacing: 0);

		_label_size_group = new Gtk.SizeGroup(Gtk.SizeGroupMode.HORIZONTAL);
		_sole_visible_expander = null;

		_list_box = new Gtk.ListBox();
		_list_box.selection_mode = Gtk.SelectionMode.NONE;
		_list_box.margin_bottom
			= this.margin_end
			= this.margin_start
			= this.margin_top
			= 12
			;
		_list_box.set_sort_func(sort_function);
		_list_box.set_filter_func(filter_function);

#if CROWN_GTK3
		this.pack_start(_list_box);
#else
		this.append(_list_box);
#endif
	}

	public static int sort_function(Gtk.ListBoxRow row1, Gtk.ListBoxRow row2)
	{
		Expander e1 = (Expander)row1.get_child();
		Expander e2 = (Expander)row2.get_child();
		double order = ((PropertyGrid)e1._child)._order - ((PropertyGrid)e2._child)._order;
		return (int)order;
	}

	public static bool filter_function(Gtk.ListBoxRow row)
	{
		Expander e = (Expander)row.get_child();
		return ((PropertyGrid)e._child)._visible;
	}

	public void update_collapsible()
	{
		Expander? sole_visible = null;
		for (int i = 0; ; ++i) {
			Gtk.ListBoxRow? row = _list_box.get_row_at_index(i);
			if (row == null)
				break;
			Expander e = (Expander)row.get_child();
			if (!((PropertyGrid)e._child)._visible)
				continue;

			if (sole_visible != null) {
				sole_visible = null;
				break;
			}
			sole_visible = e;
		}

		if (_sole_visible_expander == sole_visible)
			return;

		if (_sole_visible_expander != null)
			_sole_visible_expander.collapsible = true;
		if (sole_visible != null)
			sole_visible.collapsible = false;
		_sole_visible_expander = sole_visible;
	}

	private void set_header(Expander expander, Gtk.Label label, InputBool? input_bool)
	{
		expander.custom_header = label;
		if (input_bool == null)
			return;

		InputBool field = (InputBool)input_bool;
		field.hexpand = false;
#if CROWN_GTK3
		expander._header_box.pack_start(field, false, false);
		expander._header_box.reorder_child(field, 1);
#else
		expander._header_box.insert_child_after(field, expander._arrow_image);
#endif
	}

	public Expander add_property_grid(PropertyGrid cv, string label, string? tooltip = null)
	{
		InputBool? input_bool = cv.steal_enabled_input_bool();
		Gtk.Label l = new Gtk.Label(null);
		l.set_markup("<b>%s</b>".printf(label));
		l.xalign = 0.0f;
		l.yalign = 0.5f;
		l.set_tooltip_text(label);

		Expander e = new Expander();
		set_header(e, l, input_bool);
		e.expanded = true;
		e.add(cv);
		cv.set_expander(e);
		cv.set_label_size_group(_label_size_group);

		Gtk.ListBoxRow row = new Gtk.ListBoxRow();
#if CROWN_GTK3
		row.can_focus = false;
		row.add(e);

		_list_box.add(row);
#else
		row.focusable = false;
		row.set_child(e);

		_list_box.append(row);
#endif

		update_collapsible();
		return e;
	}

	public Expander add_property_grid_optional(PropertyGrid cv, string label, InputBool InputBool, string? tooltip = null)
	{
		Gtk.Label l = new Gtk.Label(null);
		l.set_markup("<b>%s</b>".printf(label));
		l.xalign = 0.0f;
		l.yalign = 0.5f;
		l.set_tooltip_text(tooltip);

		Expander e = new Expander();
		set_header(e, l, InputBool);
		e.expanded = true;
		e.add(cv);
		cv.set_expander(e);
		cv.set_label_size_group(_label_size_group);

		Gtk.ListBoxRow row = new Gtk.ListBoxRow();
#if CROWN_GTK3
		row.can_focus = false;
		row.add(e);

		_list_box.add(row);
#else
		row.focusable = false;
		row.set_child(e);

		_list_box.append(row);
#endif

		update_collapsible();
		return e;
	}
}

public class UnitComponentRow : Gtk.ListBoxRow
{
	public StringId64 _component_type;
	public string _component_name;
	public string _ui_name;
	public string _ui_category;
	public double _ui_category_order;
	public double _ui_order;

	public UnitComponentRow(StringId64 type, ObjectTypeInfo info, string ui_category, double ui_category_order)
	{
		_component_type = type;
		_component_name = info.name;
		_ui_name = info.ui_name;
		_ui_category = ui_category;
		_ui_category_order = ui_category_order;
		_ui_order = info.ui_order;

		Gtk.Label label = new Gtk.Label(_ui_name);
		label.xalign = 0.0f;
		label.margin_start = 12;
		label.margin_end = 6;
		label.margin_top = 3;
		label.margin_bottom = 3;
#if CROWN_GTK3
		this.add(label);
#else
		this.set_child(label);
#endif
	}
}

public class UnitView : PropertyGrid
{
	public InputResource _prefab;
	public Gtk.Button _open_prefab;
	public Gtk.MenuButton _component_add;
	public Gtk.Box _components;
	public Gtk.Popover _add_popover;
	public Gtk.EventControllerKey _component_search_controller_key;

	public const GLib.ActionEntry[] actions =
	{
		{ "add-component", on_add_component, "t", null },
	};

	public void on_add_component(GLib.SimpleAction action, GLib.Variant? param)
	{
		StringId64 component_type = StringId64.from_uint64(param.get_uint64());

		Guid unit_id = _id;
		Unit unit = Unit(_db, unit_id);

		if (unit.add_component_type_dependencies(component_type))
			_db.add_restore_point((int)ActionType.CHANGE_OBJECTS, { unit_id });
	}

	public bool select_component_if_visible(Gtk.ListBox component_list, Gtk.Widget child)
	{
		if (!child.get_child_visible())
			return false;

		component_list.select_row((Gtk.ListBoxRow)child);
		return true;
	}

	public void select_first_visible_component(Gtk.ListBox component_list)
	{
#if CROWN_GTK3
		foreach (Gtk.Widget child in component_list.get_children()) {
			if (select_component_if_visible(component_list, child))
				break;
		}
#else
		for (Gtk.Widget? child = component_list.get_first_child(); child != null; child = child.get_next_sibling()) {
			if (select_component_if_visible(component_list, child))
				break;
		}
#endif
	}

	public UnitView(Database db)
	{
		base(db);

		_action_group.add_action_entries(actions, this);

		_order = -1.0;

		// Widgets
		_prefab = new InputResource(OBJECT_TYPE_UNIT);
		_prefab._nullable = true;
		_prefab.value_changed.connect(on_prefab_value_changed);

		_open_prefab = new Gtk.Button.with_label(_("Open Prefab"));
		Gtk.Label open_prefab_label = (Gtk.Label)_open_prefab.get_child();
		open_prefab_label.ellipsize = Pango.EllipsizeMode.END;
		_open_prefab.sensitive = false;
		_open_prefab.clicked.connect(on_open_prefab_clicked);

		// Construct 'add components' button.
		EntrySearch search_entry = new EntrySearch();
		search_entry.set_placeholder_text(_("Search..."));

		Gtk.ListBox component_list = new Gtk.ListBox();
		component_list.selection_mode = Gtk.SelectionMode.SINGLE;

		GLib.HashTable<string, double?> category_orders = new GLib.HashTable<string, double?>(GLib.str_hash, GLib.str_equal);
		Unit._component_registry.foreach((component_type, _value) => {
				unowned ObjectTypeInfo? info = db.type_info(component_type);
				string? category = info.ui_category;
				if (category != null
				&& (!category_orders.contains(category) || info.ui_order < category_orders[category])
				)
					category_orders[category] = info.ui_order;
			});

		Unit._component_registry.foreach((component_type, _value) => {
				unowned ObjectTypeInfo? info = db.type_info(component_type);
				string category = info.ui_category != null ? info.ui_category : _("Other");
				double category_order = info.ui_category != null
				? category_orders[info.ui_category]
				: double.MAX;

#if CROWN_GTK3
				component_list.add(new UnitComponentRow(component_type, info, category, category_order));
#else
				component_list.append(new UnitComponentRow(component_type, info, category, category_order));
#endif
			});

		component_list.set_sort_func((row_a, row_b) => {
				UnitComponentRow a = (UnitComponentRow)row_a;
				UnitComponentRow b = (UnitComponentRow)row_b;

				if (a._ui_category_order != b._ui_category_order)
					return a._ui_category_order < b._ui_category_order ? -1 : 1;

				int result = a._ui_category.collate(b._ui_category);
				if (result != 0)
					return result;

				if (a._ui_order != b._ui_order)
					return a._ui_order < b._ui_order ? -1 : 1;

				result = a._ui_name.collate(b._ui_name);
			return result != 0 ? result : a._component_name.collate(b._component_name);
			});

		component_list.set_filter_func((row) => {
				UnitComponentRow component_row = (UnitComponentRow)row;
				string query = search_entry.text.casefold();
				return query == ""
				|| component_row._ui_name.casefold().contains(query)
				|| component_row._ui_category.casefold().contains(query);
			});

		component_list.set_header_func((row, before) => {
				UnitComponentRow component_row = (UnitComponentRow)row;
				UnitComponentRow? before_row = before != null ? (UnitComponentRow)before : null;

				if (before_row == null || component_row._ui_category != before_row._ui_category) {
					Gtk.Box header = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
					if (before != null)
#if CROWN_GTK3
						header.pack_start(new Gtk.Separator(Gtk.Orientation.HORIZONTAL), false, false, 0);
#else
						header.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
#endif

					Gtk.Label label = new Gtk.Label(component_row._ui_category);
					label.xalign = 0.0f;
					label.margin_start = 6;
					label.margin_top = 3;
					label.margin_bottom = 3;
#if CROWN_GTK3
					label.get_style_context().add_class(Gtk.STYLE_CLASS_DIM_LABEL);
					header.pack_start(label, false, false, 0);
#else
					label.add_css_class("dim-label");
					header.append(label);
#endif

					row.set_header(header);
#if CROWN_GTK3
					header.show_all();
#endif
				} else {
					row.set_header(null);
				}
			});

		component_list.row_activated.connect((row) => {
				UnitComponentRow component_row = (UnitComponentRow)row;
				_action_group.activate_action("add-component", new GLib.Variant.uint64(component_row._component_type._id));
				_add_popover.popdown();
			});

#if CROWN_GTK3
		Gtk.ScrolledWindow component_scroller = new Gtk.ScrolledWindow(null, null);
#else
		Gtk.ScrolledWindow component_scroller = new Gtk.ScrolledWindow();
#endif
		component_scroller.hscrollbar_policy = Gtk.PolicyType.NEVER;
		component_scroller.vscrollbar_policy = Gtk.PolicyType.AUTOMATIC;
		component_scroller.set_min_content_width(300);
		component_scroller.set_max_content_height(400);
		component_scroller.set_propagate_natural_height(true);
#if CROWN_GTK3
		component_scroller.add(component_list);
#else
		component_scroller.set_child(component_list);
#endif
		component_list.set_adjustment(component_scroller.get_vadjustment());

		search_entry.search_changed.connect(() => {
				component_list.invalidate_filter();
				component_list.invalidate_headers();
				component_list.unselect_all();
				select_first_visible_component(component_list);
			});
		search_entry._entry.activate.connect(() => {
				Gtk.ListBoxRow? row = component_list.get_selected_row();
				if (row != null)
					component_list.row_activated(row);
			});

#if CROWN_GTK3
		_component_search_controller_key = new Gtk.EventControllerKey(search_entry._entry);
#else
		_component_search_controller_key = new Gtk.EventControllerKey();
#endif
		_component_search_controller_key.key_pressed.connect((keyval, keycode, state) => {
				if (keyval == Gdk.Key.Down || keyval == Gdk.Key.Up) {
					int delta = keyval == Gdk.Key.Down ? 1 : -1;
					Gtk.ListBoxRow? row = component_list.get_selected_row();
					if (row == null)
						return Gdk.EVENT_STOP;

					int index = row.get_index();
					do {
						row = component_list.get_row_at_index(index += delta);
					} while (row != null && !row.get_child_visible());

					if (row != null) {
						component_list.select_row(row);
						row.grab_focus();
#if CROWN_GTK3
						search_entry._entry.grab_focus_without_selecting();
#else
						search_entry._entry.grab_focus();
#endif
					}
					return Gdk.EVENT_STOP;
				}

				if (keyval == Gdk.Key.Escape) {
					_add_popover.popdown();
					return Gdk.EVENT_STOP;
				}

				return Gdk.EVENT_PROPAGATE;
			});
#if !CROWN_GTK3
		search_entry._entry.add_controller(_component_search_controller_key);
#endif

		Gtk.Box popover_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
#if CROWN_GTK3
		popover_box.margin = 6;
		popover_box.pack_start(search_entry, false, false);
		popover_box.pack_start(component_scroller);

		_add_popover = new Gtk.Popover(null);
		_add_popover.add(popover_box);
#else
		popover_box.margin_bottom = 6;
		popover_box.margin_end = 6;
		popover_box.margin_start = 6;
		popover_box.margin_top = 6;
		popover_box.append(search_entry);
		popover_box.append(component_scroller);

		_add_popover = new Gtk.Popover();
		_add_popover.set_child(popover_box);
#endif /* if CROWN_GTK3 */
		_add_popover.map.connect(() => {
#if CROWN_GTK3
				search_entry._entry.grab_focus_without_selecting();
				search_entry.search_changed();
#else
				search_entry._entry.grab_focus();
				search_entry.search_changed(search_entry);
#endif
			});
		_add_popover.closed.connect(() => {
				search_entry.text = "";
				component_list.unselect_all();
			});
#if CROWN_GTK3
		popover_box.show_all();
#endif

		_component_add = new Gtk.MenuButton();
		_component_add.label = _("Add Component");
		Gtk.Label component_add_label = (Gtk.Label)_component_add.get_child();
		component_add_label.ellipsize = Pango.EllipsizeMode.END;
		_component_add.set_popover(_add_popover);

		_components = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
		_components.homogeneous = true;
#if CROWN_GTK3
		_components.pack_start(_component_add);
#else
		_components.append(_component_add);
#endif

		add_row(_("Prefab"), _prefab);
		add_row(_("Prefab"), _open_prefab);
		add_row(_("Components"), _components);
	}

	public override void read_properties()
	{
		string? prefab = _db.get_resource(_id, _db.property_index(_id, STRING_ID_64("prefab", 0xab2f78e885f513c6)));
		_prefab.value_changed.disconnect(on_prefab_value_changed);
		_prefab.value = prefab;
		_prefab.value_changed.connect(on_prefab_value_changed);
		_open_prefab.sensitive = prefab != null;
	}

	public void on_prefab_value_changed(InputField p, int undo_redo)
	{
		if (_id == GUID_ZERO)
			return;

		Unit unit = Unit(_db, _id);
		if (unit.set_prefab(_prefab.value) != 0) {
			read_properties();
			return;
		}

		_db.add_restore_point((int)ActionType.CHANGE_OBJECTS
			, new Guid?[] { _id }
			, ActionTypeFlags.RESPAWN_OBJECTS
			);
	}

	public void on_open_prefab_clicked()
	{
		GLib.Application.get_default().activate_action("open-unit", new GLib.Variant.string(_prefab.value));
	}
}

} /* namespace Crown */
