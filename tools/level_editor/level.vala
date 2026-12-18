/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
/// Manages objects in a level.
public class Level
{
	public const string OBJECT_HIDDEN_KEY = "editor.hidden";
	public const string OBJECT_LOCKED_KEY = "editor.locked";

	public Project _project;

	// Engine connections
	public RuntimeInstance _runtime;

	// Data
	public Database _db;

	public GLib.HashTable<string, uint> _unit_names;
	public GLib.HashTable<string, uint> _sound_names;

	public string _name;
	public string _path;
	public Guid _id;

	public Level(Database db, RuntimeInstance runtime)
	{
		_project = db._project;

		// Engine connections
		_runtime = runtime;

		// Data
		_db = db;

		_unit_names = new GLib.HashTable<string, uint>(GLib.str_hash, GLib.str_equal);
		_sound_names = new GLib.HashTable<string, uint>(GLib.str_hash, GLib.str_equal);

		reset();
	}

	/// Resets the level
	public void reset()
	{
		_db.reset();

		_unit_names.remove_all();
		_sound_names.remove_all();

		_name = null;
		_path = null;
		_id = GUID_ZERO;
	}

	/// Loads the level @a level_name.
	public int load(string level_name)
	{
		string resource_path = level_name + ".level";
		string path = _project.absolute_path(resource_path);

		reset();

		int ret = _db.load_from_path(out _id, path, resource_path);
		if (ret != 0)
			return ret;

		// Level files loaded from outside the source directory can be visualized and
		// modified in-memory, but never overwritten on disk, because they might be
		// shared with other projects (e.g. toolchain). Ensure that _path is null to
		// force save functions to choose a different path (inside the source
		// directory).
		if (!_project.path_is_within_source_dir(path))
			_path = null;
		else
			_path = path;

		_name = level_name;
		return 0;
	}

	// Creates a new level based on a @a template_level_name.
	public int create(string template_level_name)
	{
		string resource_path = template_level_name + ".level";
		string path = _project.absolute_path(resource_path);

		reset();

		Guid template_id;
		int ret = _db.load_from_path(out template_id, path, resource_path);
		if (ret != 0)
			return ret;

		_id = Guid.new_guid();
		UndoRedo? undo_redo = _db.disable_undo();
		_db.duplicate_one(template_id, _id);
		_db.restore_undo(undo_redo);

		_path = null;
		_name = template_level_name;
		return 0;
	}

	public int save(string name)
	{
		string path = Path.build_filename(_project.source_dir(), name + ".level");

		int err = _db.save(path, _id);
		_path = path;
		_name = name;
		return err;
	}

	public void spawn_unit(string? name)
	{
		Guid id = Guid.new_guid();
		if (on_unit_spawned(id, name, VECTOR3_ZERO, QUATERNION_IDENTITY, VECTOR3_ONE) == 0)
			_db.add_restore_point((int)ActionType.CREATE_OBJECTS, new Guid?[] { id });
	}

	public void replace_unit(Guid unit_id, string prefab_name)
	{
		Guid new_id = Guid.new_guid();
		Unit new_unit = Unit(_db, new_id);
		if (new_unit.can_set_prefab(prefab_name) != 0)
			return;

		string unit_editor_name = _db.name(unit_id);
		Unit unit = Unit(_db, unit_id);
		Vector3 unit_pos = unit.local_position();
		Quaternion unit_rot = unit.local_rotation();
		Vector3 unit_scl = unit.local_scale();

		_db.destroy(unit_id);
		_db.add_restore_point((int)ActionType.DESTROY_OBJECTS, { unit_id });

		new_unit.create(prefab_name);
		new_unit.set_local_position(unit_pos);
		new_unit.set_local_rotation(unit_rot);
		new_unit.set_local_scale(unit_scl);

		_db.set_name(new_id, unit_editor_name);
		_db.add_to_set(_id, _db.property_index(_id, STRING_ID_64("units", 0x11d87c01b90297db)), new_id);
		_db.add_restore_point((int)ActionType.CREATE_OBJECTS, { new_id });
	}

	public string add_object_name(GLib.HashTable<string, uint> names, string resource_name)
	{
		string basename = GLib.Path.get_basename(resource_name);
		uint num = 0;

		if (!names.contains(basename)) {
			names[basename] = 1;
		} else {
			num = names[basename];
			names.set(basename, num + 1);
		}

		return num > 0 ? "%s%u".printf(basename, num + 1) : basename;
	}

	public int on_unit_spawned(Guid id, string? name, Vector3 pos, Quaternion rot, Vector3 scl)
	{
		Unit unit = Unit(_db, id);
		if (unit.create(name) != 0)
			return -1;
		unit.set_local_position(pos);
		unit.set_local_rotation(rot);
		unit.set_local_scale(scl);

		_db.set_name(id, add_object_name(_unit_names, name != null ? name : "unit"));
		_db.add_to_set(_id, _db.property_index(_id, STRING_ID_64("units", 0x11d87c01b90297db)), id);

		return 0;
	}

	public void on_sound_spawned(Guid id, Vector3 pos, Quaternion rot, Vector3 scl, double range, double volume, bool loop)
	{
		Sound sound = Sound(_db, id);
		sound.create(pos, rot, scl, range, volume, loop);

		_db.set_name(id, add_object_name(_sound_names, "sound"));
		_db.add_to_set(_id, _db.property_index(_id, STRING_ID_64("sounds", 0x78e18d73fedbb256)), id);
	}

	public void on_move_objects(Guid?[] ids, Vector3[] positions, Quaternion[] rotations, Vector3[] scales)
	{
		for (int i = 0; i < ids.length; ++i) {
			if (_db.object_type(ids[i]) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f)) {
				Unit unit = Unit(_db, ids[i]);
				unit.set_local_position(positions[i]);
				unit.set_local_rotation(rotations[i]);
				unit.set_local_scale(scales[i]);
			} else if (_db.object_type(ids[i]) == STRING_ID_64(OBJECT_TYPE_SOUND_SOURCE, 0xbe0fa879e7a28684)) {
				Sound sound = Sound(_db, ids[i]);
				sound.set_local_position(positions[i]);
				sound.set_local_rotation(rotations[i]);
				sound.set_local_scale(scales[i]);
			}
		}
	}

	public bool object_hidden(Guid id)
	{
		return _db.get_bool(id, _db.property_index(id, STRING_ID_64(OBJECT_HIDDEN_KEY, 0xd378c492cdcff388)), false);
	}

	public bool object_locked(Guid id)
	{
		return _db.get_bool(id, _db.property_index(id, STRING_ID_64(OBJECT_LOCKED_KEY, 0x3b9b1b9d1ccaf2e8)), false);
	}

	public void set_object_hidden(Guid id, bool hidden)
	{
		_db.set_bool(id, _db.property_index(id, STRING_ID_64(OBJECT_HIDDEN_KEY, 0xd378c492cdcff388)), hidden);
	}

	public void set_object_locked(Guid id, bool locked)
	{
		_db.set_bool(id, _db.property_index(id, STRING_ID_64(OBJECT_LOCKED_KEY, 0x3b9b1b9d1ccaf2e8)), locked);
	}

	public Guid?[] filter_runtime_selection(Guid?[] selection)
	{
		GLib.GenericArray<Guid?> filtered = new GLib.GenericArray<Guid?>();

		foreach (Guid? id in selection) {
			if (!_db.has_object(id))
				continue;

			if (object_hidden(id) || object_locked(id))
				continue;

			filtered.add(id);
		}

		return filtered.steal();
	}

	public void generate_spawn_objects(StringBuilder sb, Guid?[] object_ids)
	{
		GLib.GenericSet<Guid?> units = guid_set_new();
		foreach (Guid id in object_ids) {
			if (_db.object_type(id) == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f) && _db.is_alive(id))
				units.add(id);
		}

		// A unit spawn already includes its descendants and components.
		GLib.GenericArray<Guid?> roots = new GLib.GenericArray<Guid?>();
		foreach (Guid id in object_ids) {
			Guid owner_id = _db.owner(id);
			while (owner_id != GUID_ZERO && !units.contains(owner_id))
				owner_id = _db.owner(owner_id);
			if (owner_id == GUID_ZERO)
				roots.add(id);
		}

		int n;
		int i = 0;
		while (i < roots.length) {
			n = 0;
			n += Unit.generate_spawn_unit_commands(sb, roots.data[i:roots.length], _db);
			n += Sound.generate_spawn_sound_commands(sb, roots.data[i:roots.length], _db);
			i += n == 0 ? 1 : n;
		}
	}

	public void generate_destroy_objects(StringBuilder sb, Guid?[] object_ids)
	{
		int n;
		int i = 0;
		while (i < object_ids.length) {
			n = 0;
			n += Unit.generate_destroy_commands(sb, object_ids[i:object_ids.length], _db);
			n += Sound.generate_destroy_commands(sb, object_ids[i:object_ids.length], _db);
			i += n == 0 ? 1 : n;
		}

		// FIXME: Replace this full-database scan when undo uses full object snapshots.
		// Undoing creation currently removes child-set links before notifying us of destruction.
		GLib.HashTableIter<Guid?, GLib.GenericArray<Value?>> iter = GLib.HashTableIter<Guid?, GLib.GenericArray<Value?>>(_db._data);
		unowned Guid? id;
		while (iter.next(out id, null)) {
			if (_db.is_alive(id))
				continue;
			StringId64 type = _db.object_type(id);
			if (type == STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f) || type == STRING_ID_64(OBJECT_TYPE_SOUND_SOURCE, 0xbe0fa879e7a28684))
				sb.append(LevelEditorApi.destroy(id));
		}
	}

	public void generate_change_objects(StringBuilder sb, Guid?[] object_ids, bool respawn_units = false)
	{
		int n;
		int i = 0;
		while (i < object_ids.length) {
			n = respawn_units ? Unit.generate_spawn_unit_commands(sb, object_ids[i:object_ids.length], _db, true) : 0;
			if (n == 0) {
				n += Unit.generate_change_commands(sb, object_ids[i:object_ids.length], _db);
				n += Sound.generate_change_sound_commands(sb, object_ids[i:object_ids.length], _db);
			}
			i += n == 0 ? 1 : n;
		}
	}

	public void send_level()
	{
		GLib.GenericArray<Guid?> unit_ids = new GLib.GenericArray<Guid?>();
		GLib.GenericArray<Guid?> sound_ids = new GLib.GenericArray<Guid?>();
		units(ref unit_ids);
		sounds(ref sound_ids);

		StringBuilder sb = new StringBuilder();
		sb.append(LevelEditorApi.reset());
		Unit.generate_spawn_unit_commands(sb, unit_ids.data, _db);
		Sound.generate_spawn_sound_commands(sb, sound_ids.data, _db);
		sb.append(LevelEditorApi.spawn_skydome(_db.get_resource(_id, _db.property_index(_id, STRING_ID_64("skydome_unit", 0x369f874f9af399e8)), "core/units/skydome/skydome")));
		_runtime.send_script(sb.str);

		send_camera();
	}

	public void units(ref GLib.GenericArray<Guid?> ids)
	{
		Guid?[] units = _db.get_set(_id, _db.property_index(_id, STRING_ID_64("units", 0x11d87c01b90297db)));
		foreach (unowned Guid? id in units)
			ids.add(id);
	}

	public void sounds(ref GLib.GenericArray<Guid?> ids)
	{
		Guid?[] sounds = _db.get_set(_id, _db.property_index(_id, STRING_ID_64("sounds", 0x78e18d73fedbb256)));
		foreach (unowned Guid? id in sounds)
			ids.add(id);
	}

	public void objects(ref GLib.GenericArray<Guid?> ids)
	{
		units(ref ids);
		sounds(ref ids);
	}

	public void send_camera()
	{
		_runtime.send_script(LevelEditorApi.camera_restore(_db.get_vector3(_id, _db.property_index(_id, STRING_ID_64("editor.camera.position", 0x3b9ff144c72f4c83)))
			, _db.get_quaternion(_id, _db.property_index(_id, STRING_ID_64("editor.camera.rotation", 0xc7df9e055172f68e)))
			, _db.get_double(_id, _db.property_index(_id, STRING_ID_64("editor.camera.orthographic_size", 0x7440577c22811692)))
			, _db.get_double(_id, _db.property_index(_id, STRING_ID_64("editor.camera.target_distance", 0x10a29a9ca45da49f)))
			, (CameraViewType)_db.get_double(_id, _db.property_index(_id, STRING_ID_64("editor.camera.view_type", 0xe5c5c6c75a8fa0e4)))
			));
	}

	public void on_camera(GLib.HashTable<string, Value?> msg)
	{
		_db.set(0, _id, _db.property_index(_id, STRING_ID_64("editor.camera.position", 0x3b9ff144c72f4c83)), Vector3.from_array((GLib.GenericArray<Value?>)msg["position"]));
		_db.set(0, _id, _db.property_index(_id, STRING_ID_64("editor.camera.rotation", 0xc7df9e055172f68e)), Quaternion.from_array((GLib.GenericArray<Value?>)msg["rotation"]));
		_db.set(0, _id, _db.property_index(_id, STRING_ID_64("editor.camera.orthographic_size", 0x7440577c22811692)), number_as_double(msg["orthographic_size"]));
		_db.set(0, _id, _db.property_index(_id, STRING_ID_64("editor.camera.target_distance", 0x10a29a9ca45da49f)), number_as_double(msg["target_distance"]));
	}
}

} /* namespace Crown */
