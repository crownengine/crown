/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public class ObjectsSetEditor : SetEditor
{
	// Data
	public bool _refreshing;

	// Widgets
	public Gtk.ListBox _list;

	public ObjectsSetEditor(PropertyGrid grid, PropertyDefinition definition)
	{
		_list = new Gtk.ListBox();
		_list.selection_mode = Gtk.SelectionMode.SINGLE;
		_list.row_selected.connect(on_row_selected);
#if CROWN_GTK3
		Gtk.ScrolledWindow scrolled = new Gtk.ScrolledWindow(null, null);
		scrolled.add(_list);
#else
		Gtk.ScrolledWindow scrolled = new Gtk.ScrolledWindow();
		scrolled.set_child(_list);
#endif
		scrolled.hscrollbar_policy = Gtk.PolicyType.NEVER;
		scrolled.vscrollbar_policy = Gtk.PolicyType.AUTOMATIC;
		setup(grid, definition, scrolled, 80);
	}

	public string object_name(Guid id)
	{
		StringId64 object_type = _grid._db.object_type(id);
		Aspect? name_aspect = _grid._db.get_aspect(object_type
			, STRING_ID_64("name", 0xd4c943cba60c270b)
			);
		if (name_aspect == null)
			name_aspect = default_name_aspect;

		string name;
		name_aspect(out name, _grid._db, id);
		return name;
	}

	public int compare_names(Guid? a, Guid? b)
	{
		return GLib.strcmp(object_name(a), object_name(b));
	}

	public override void on_add_clicked()
	{
		if (!can_add())
			return;

		_object_id = Guid.new_guid();
		_grid._database_editor.create_set_item(owner()
			, _definition
			, _object_id
			, ActionTypeFlags.FROM_OBJECTS_SET_EDITOR
			);
	}

	public override void on_remove_clicked()
	{
		remove_selected();
	}

	public override void focus_selected()
	{
		Gtk.ListBoxRow? row = _list.get_selected_row();
		if (row != null)
			row.grab_focus();
	}

	public void on_row_selected(Gtk.ListBoxRow? row)
	{
		if (_refreshing)
			return;

		select_object(row == null ? GUID_ZERO : Guid.parse(row.get_data<string>("id")));
	}

	public override Guid read_items(Guid owner_id, Guid?[] children, Guid selection)
	{
		_refreshing = true;
		_list.set_tooltip_text(null);
#if CROWN_GTK3
		_list.foreach(destroy_widget);
#else
		Gtk.Widget? child = _list.get_first_child();
		while (child != null) {
			Gtk.Widget? next = child.get_next_sibling();
			_list.remove(child);
			child = next;
		}
#endif

		GLib.qsort_with_data<Guid?>(children, sizeof(Guid?), compare_names);

		Gtk.ListBoxRow? row_to_select = null;
		foreach (unowned Guid? item_id in children) {
			Guid child_id = item_id;
			Gtk.ListBoxRow row = new Gtk.ListBoxRow();
			row.set_data("id", child_id.to_string());

			Gtk.Label label = new Gtk.Label(object_name(child_id));
			label.hexpand = true;
			label.xalign = 0.0f;
#if CROWN_GTK3
			row.add(label);
			_list.add(row);
#else
			row.set_child(label);
			_list.append(row);
#endif

			if (Guid.equal_func(selection, child_id))
				row_to_select = row;
		}

#if CROWN_GTK3
		_list.show_all();
#endif
		if (row_to_select != null)
			_list.select_row(row_to_select);

		_refreshing = false;
		return row_to_select != null ? selection : GUID_ZERO;
	}
}

} /* namespace Crown */
