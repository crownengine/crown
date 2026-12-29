/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
namespace MeshResource
{
	public static void set_material_slot(Database db, Guid component_id, string slot, string material)
	{
		Guid?[] bindings = db.get_set(component_id, "data.materials");
		foreach (Guid? binding_id in bindings) {
			if (db.get_string(binding_id, "data.slot") == slot) {
				db.set_resource(binding_id, "data.material", material);
				return;
			}
		}
		Guid binding_id = Guid.new_guid();
		db.create(binding_id, OBJECT_TYPE_MESH_MATERIAL);
		db.set_string(binding_id, "data.slot", slot);
		db.set_resource(binding_id, "data.material", material);
		db.add_to_set(component_id, "data.materials", binding_id);
	}

	public static string texture_filename(ufbx.Texture texture)
	{
		if (texture.filename.data.length > 0)
			return ((string)texture.filename.data).replace("\\", Path.DIR_SEPARATOR_S);
		else if (texture.relative_filename.data.length > 0)
			return ((string)texture.relative_filename.data).replace("\\", Path.DIR_SEPARATOR_S);
		else if (texture.absolute_filename.data.length > 0)
			return ((string)texture.absolute_filename.data).replace("\\", Path.DIR_SEPARATOR_S);
		else
			return "";
	}

	public static GLib.File? texture_source_file(ufbx.Texture texture, GLib.File model_file)
	{
		if (texture.filename.data.length > 0) {
			string filename = ((string)texture.filename.data).replace("\\", Path.DIR_SEPARATOR_S);
			GLib.File texture_file = File.new_for_path(filename);
			if (texture_file.query_exists())
				return texture_file;
		}

		GLib.File? parent = model_file.get_parent();
		if (texture.relative_filename.data.length > 0) {
			string filename = ((string)texture.relative_filename.data).replace("\\", Path.DIR_SEPARATOR_S);
			GLib.File texture_file = File.new_for_path(filename);
			if (!Path.is_absolute(filename) && parent != null)
				texture_file = parent.resolve_relative_path(filename);

			if (texture_file.query_exists())
				return texture_file;
		}

		string filename = texture_filename(texture);
		if (filename.length > 0 && parent != null) {
			string basename = File.new_for_path(filename).get_basename();
			GLib.File texture_file = parent.resolve_relative_path(basename);
			if (texture_file.query_exists())
				return texture_file;

			string[] texture_directories = { "textures", "images" };
			GLib.File? directory = parent;
			while (directory != null) {
				foreach (unowned string texture_directory in texture_directories) {
					string path = Path.build_filename(texture_directory, basename);
					texture_file = directory.resolve_relative_path(path);
					if (texture_file.query_exists())
						return texture_file;
				}

				directory = directory.get_parent();
			}
		}

		return null;
	}

	public enum TextureUsage
	{
		NONE   = 0,
		COLOR  = 1 << 0,
		NORMAL = 1 << 1,
		DATA   = 1 << 2,
	}

	public static bool is_imported_child(Unit unit, Guid child_id)
	{
		Database db = unit._db;
		return db.owner(child_id) == unit._id
			&& db.get_string(child_id, "editor.import_path").has_prefix("root/")
			;
	}

	public static Guid?[] imported_children(Unit unit)
	{
		Database db = unit._db;
		Guid?[] children = db.get_set(unit._id, "children");
		if (children.length == 0
			|| db.get_string(unit._id, "editor.import_path") == ""
			)
			return children;

		GLib.GenericArray<Guid?> imported = new GLib.GenericArray<Guid?>();
		foreach (unowned Guid? child_id in children) {
			if (is_imported_child(unit, child_id))
				imported.add(child_id);
		}
		return imported.steal();
	}

	public static void remove_unmatched_children(Unit unit, Guid?[] old_children, GLib.GenericSet<Guid?> matched_children)
	{
		Database db = unit._db;
		foreach (unowned Guid? child_id in old_children) {
			if (matched_children.contains(child_id) || !is_imported_child(unit, child_id))
				continue;

			db.remove_from_set(unit._id, "children", child_id);
			db.destroy(child_id);
		}
	}

	public static void remove_owned_component(Unit unit, string type)
	{
		Guid component_id;
		if (unit.has_component(out component_id, type) && unit._db.owner(component_id) == unit._id) {
			unit._db.remove_from_set(unit._id, "components", component_id);
			unit._db.destroy(component_id);
		}
	}

	public static void remove_stale_lod_group(Unit unit)
	{
		Database db = unit._db;
		Guid group_id;
		if (!unit.has_component(out group_id, OBJECT_TYPE_LOD_GROUP))
			return;

		foreach (unowned Guid? level_id in db.get_set(group_id, "data.lod_levels")) {
			Guid mesh_unit_id = db.get_reference(level_id, "data.mesh_renderer");
			if (db.has_object(mesh_unit_id) && !db.is_alive(mesh_unit_id)) {
				remove_owned_component(unit, OBJECT_TYPE_LOD_GROUP);
				break;
			}
		}
	}

	public static bool remove_mesh_components(Unit unit, string resource_name)
	{
		Database db = unit._db;
		if (db.get_string(unit._id, "editor.import_path") == "")
			return false;

		string node_name = db.name(unit._id);
		Guid component_id;
		bool has_mesh = unit.has_component(out component_id, OBJECT_TYPE_MESH_RENDERER)
			&& db.owner(component_id) == unit._id
			&& db.get_string(component_id, "data.geometry_name") == node_name
			&& db.get_resource(component_id, "data.mesh_resource") == resource_name
			;
		if (has_mesh)
			remove_owned_component(unit, OBJECT_TYPE_MESH_RENDERER);

		if (unit.has_component(out component_id, OBJECT_TYPE_COLLIDER)
			&& db.owner(component_id) == unit._id
			&& db.get_string(component_id, "data.source") != "inline"
			&& db.get_string(component_id, "data.name") == node_name
			&& db.get_resource(component_id, "data.scene") == resource_name
			) {
			remove_owned_component(unit, OBJECT_TYPE_COLLIDER);
			remove_owned_component(unit, OBJECT_TYPE_ACTOR);
		}
		return has_mesh;
	}

	public static void create_components(Database db
		, Guid parent_unit_id
		, Guid unit_id
		, string material_name
		, string resource_name
		, string import_path
		, string node_name
		, GLib.HashTable<string, Value?> node
		)
	{
		Unit unit = Unit(db, unit_id);
		if (!db.has_object(unit_id))
			db.create(unit_id, OBJECT_TYPE_UNIT);
		Guid?[] old_children = imported_children(unit);
		db.set_name(unit_id, node_name);
		// editor.import_path is importer-owned metadata, not a filesystem path.
		// It identifies the source node in the imported hierarchy so reimport
		// can reuse the same unit and preserve component GUIDs.
		db.set_string(unit_id, "editor.import_path", import_path);

		Matrix4x4 matrix_local = Matrix4x4.from_array((GLib.GenericArray<Value?>)node["matrix_local"]);
		Vector3 position = matrix_local.t.to_vector3();
		Quaternion rotation = matrix_local.rotation();
		Vector3 scale = matrix_local.scale();

		// Create transform
		{
			Guid component_id;
			if (!unit.has_component(out component_id, OBJECT_TYPE_TRANSFORM)) {
				component_id = Guid.new_guid();
				db.create(component_id, OBJECT_TYPE_TRANSFORM);
				db.add_to_set(unit_id, "components", component_id);
			}

			unit.set_component_vector3   (component_id, "data.position", position);
			unit.set_component_quaternion(component_id, "data.rotation", rotation);
			unit.set_component_vector3   (component_id, "data.scale", scale);
			unit.set_component_string    (component_id, "data.name", node_name);
		}

		// Create mesh_renderer
		{
			Guid component_id;
			if (!unit.has_component(out component_id, OBJECT_TYPE_MESH_RENDERER)) {
				component_id = Guid.new_guid();
				db.create(component_id, OBJECT_TYPE_MESH_RENDERER);
				db.add_to_set(unit_id, "components", component_id);
			}

			unit.set_component_string(component_id, "data.geometry_name", node_name);
			MeshResource.set_material_slot(db, component_id, "default", material_name);
			unit.set_component_string(component_id, "data.mesh_resource", resource_name);
			unit.set_component_bool  (component_id, "data.visible", true);
		}

		// Create collider
		{
			Guid component_id;
			if (!unit.has_component(out component_id, OBJECT_TYPE_COLLIDER)) {
				component_id = Guid.new_guid();
				db.create(component_id, OBJECT_TYPE_COLLIDER);
				db.add_to_set(unit_id, "components", component_id);
			}

			unit.set_component_string(component_id, "data.shape", "mesh");
			unit.set_component_string(component_id, "data.scene", resource_name);
			unit.set_component_string(component_id, "data.name", node_name);
		}

		// Create actor
		{
			Guid component_id;
			if (!unit.has_component(out component_id, OBJECT_TYPE_ACTOR)) {
				component_id = Guid.new_guid();
				db.create(component_id, OBJECT_TYPE_ACTOR);
				db.add_to_set(unit_id, "components", component_id);
			}

			unit.set_component_string(component_id, "data.class", "static");
			unit.set_component_string(component_id, "data.collision_filter", "default");
			unit.set_component_double(component_id, "data.mass", 10);
			unit.set_component_string(component_id, "data.material", "default");
		}

		if (parent_unit_id != unit_id)
			db.add_to_set(parent_unit_id, "children", unit_id);

		// Reuse only children that existed before this import, and assign each
		// existing child to at most one imported node.
		GLib.GenericSet<Guid?> matched_children = new GLib.GenericSet<Guid?>(Guid.hash_func, Guid.equal_func);

		if (node.contains("children")) {
			GLib.HashTable<string, Value?> children = (GLib.HashTable<string, Value?>)node["children"];
			children.foreach((child_name, child_value) => {
					string child_import_path = import_path + "/" + child_name;
					Guid child_unit_id = GUID_ZERO;

					foreach (Guid? child_id in old_children) {
						if (matched_children.contains(child_id))
							continue;
						if (db.get_string(child_id, "editor.import_path", "") == child_import_path) {
							child_unit_id = child_id;
							break;
						}
					}

					if (child_unit_id == GUID_ZERO) {
						foreach (Guid? child_id in old_children) {
							if (matched_children.contains(child_id))
								continue;

							Unit child_unit = Unit(db, child_id);
							Guid component_id = GUID_ZERO;
							bool name_matches = db.name(child_id) == child_name;
							if (!name_matches && child_unit.has_component(out component_id, OBJECT_TYPE_TRANSFORM))
								name_matches = child_unit.get_component_string(component_id, "data.name", "") == child_name;

							if (name_matches) {
								child_unit_id = child_id;
								break;
							}
						}
					}

					if (child_unit_id == GUID_ZERO)
						child_unit_id = Guid.new_guid();
					matched_children.add(child_unit_id);

					create_components(db
					, unit_id
					, child_unit_id
					, material_name
					, resource_name
					, child_import_path
					, child_name
					, (GLib.HashTable<string, Value?>)child_value
					);
				});
		}
		remove_unmatched_children(unit, old_children, matched_children);
	}

	public static ImportResult do_import(Database database, string destination_dir, SList<string> filenames, out string? primary_path)
	{
		primary_path = null;                    // Track primary_path
		Project project = database._project;

		foreach (unowned string filename_i in filenames) {
			GLib.File file_src = File.new_for_path(filename_i);
			GLib.File file_dst       = File.new_for_path(Path.build_filename(destination_dir, file_src.get_basename()));

			string resource_filename = project.resource_filename(file_dst.get_path());
			string resource_path     = ResourceId.normalize(resource_filename);
			string resource_name     = ResourceId.name(resource_path);

			Database db = new Database(project);

			string material_name = resource_name;
			MaterialResource material_resource = MaterialResource.mesh(db, Guid.new_guid());
			if (material_resource.save(project, material_name) != 0)
				return ImportResult.ERROR;

			try {
				file_src.copy(file_dst, FileCopyFlags.OVERWRITE);
			} catch (Error e) {
				loge(e.message);
				return ImportResult.ERROR;
			}

			// Generate or modify existing .unit.
			create_object_types(db);
			Guid unit_id;
			if (db.add_from_resource_path(out unit_id, resource_name + ".unit") != 0) {
				unit_id = Guid.new_guid();
				db.create(unit_id, OBJECT_TYPE_UNIT);
			}

			try {
				GLib.HashTable<string, Value?> mesh = SJSON.load_from_path(filename_i);
				GLib.HashTable<string, Value?> mesh_nodes = (GLib.HashTable<string, Value?>)mesh["nodes"];

				Unit unit = Unit(db, unit_id);
				Guid?[] old_children = imported_children(unit);
				if (mesh_nodes.length > 1) {
					// Create an extra "root" unit to accommodate multiple root objects. This
					// "root" unit will only have a transform centered at origin to allow other
					// objects to be linked to it via the SceneGraph.
					bool was_mesh = remove_mesh_components(unit, resource_name);
					db.set_string(unit_id, "editor.import_path", "root");

					Guid component_id;
					if (!unit.has_component(out component_id, OBJECT_TYPE_TRANSFORM)) {
						component_id = Guid.new_guid();
						db.create(component_id, OBJECT_TYPE_TRANSFORM);
						db.add_to_set(unit_id, "components", component_id);
					}

					if (was_mesh) {
						db.set_name(unit_id, OBJECT_NAME_UNNAMED);
						unit.set_component_string(component_id, "data.name", "");
					}
					unit.set_component_vector3   (component_id, "data.position", VECTOR3_ZERO);
					unit.set_component_quaternion(component_id, "data.rotation", QUATERNION_IDENTITY);
					unit.set_component_vector3   (component_id, "data.scale", VECTOR3_ONE);
				}

				Guid new_unit_id = unit_id;
				GLib.GenericSet<Guid?> matched_children = new GLib.GenericSet<Guid?>(Guid.hash_func, Guid.equal_func);
				mesh_nodes.foreach((node_name, node_value) => {
						string import_path = mesh_nodes.length > 1 ? "root/" + node_name : "root";
						if (mesh_nodes.length > 1) {
							// If the mesh contains multiple root objects, create a new unit for each
							// one of those, otherwise put the components inside the base unit.
							new_unit_id = GUID_ZERO;

							foreach (Guid? child_id in old_children) {
								if (matched_children.contains(child_id))
									continue;
								if (db.get_string(child_id, "editor.import_path", "") == import_path) {
									new_unit_id = child_id;
									break;
								}
							}

							if (new_unit_id == GUID_ZERO) {
								foreach (Guid? child_id in old_children) {
									if (matched_children.contains(child_id))
										continue;

									Unit child_unit = Unit(db, child_id);
									Guid component_id = GUID_ZERO;
									bool name_matches = db.name(child_id) == node_name;
									if (!name_matches && child_unit.has_component(out component_id, OBJECT_TYPE_TRANSFORM))
										name_matches = child_unit.get_component_string(component_id, "data.name", "") == node_name;

									if (name_matches) {
										new_unit_id = child_id;
										break;
									}
								}
							}

							if (new_unit_id == GUID_ZERO)
								new_unit_id = Guid.new_guid();
							matched_children.add(new_unit_id);
						}
						create_components(db
						, unit_id
						, new_unit_id
						, material_name
						, resource_name
						, import_path
						, node_name
						, (GLib.HashTable<string, Value?>)node_value
						);
					});

				if (mesh_nodes.length > 1)
					remove_unmatched_children(unit, old_children, matched_children);

				if (db.save(project.absolute_path(resource_name) + ".unit", unit_id) != 0)
					return ImportResult.ERROR;
			} catch (JsonSyntaxError e) {
				loge(e.message);
				return ImportResult.ERROR;
			}

			primary_path = ResourceId.path(OBJECT_TYPE_UNIT, resource_name);
		}

		return ImportResult.SUCCESS;
	}

	public static void import(Import import_result, Database database, string destination_dir, SList<string> filenames, Gtk.Window? parent_window)
	{
		SList<string> fbx_filenames = new SList<string>();
		SList<string> gltf_filenames = new SList<string>();
		SList<string> obj_filenames = new SList<string>();
		SList<string> mesh_filenames = new SList<string>();
		foreach (unowned string filename_i in filenames) {
			string fi = filename_i.down();
			if (fi.has_suffix(".fbx"))
				fbx_filenames.append(filename_i);
			else if (fi.has_suffix(".gltf") || fi.has_suffix(".glb"))
				gltf_filenames.append(filename_i);
			else if (fi.has_suffix(".obj"))
				obj_filenames.append(filename_i);
			else if (fi.has_suffix(".mesh"))
				mesh_filenames.append(filename_i);
			else
				assert(false);
		}

		ImportResult res = ImportResult.SUCCESS;
		string? primary_path = null;

		if (mesh_filenames != null)
			res = MeshResource.do_import(database, destination_dir, mesh_filenames, out primary_path);

		// Scene formats call import_result from their import dialogs.
		int num_scene_formats = (fbx_filenames != null ? 1 : 0)
			+ (gltf_filenames != null ? 1 : 0)
			+ (obj_filenames != null ? 1 : 0)
			;
		if (res == ImportResult.SUCCESS && num_scene_formats > 1) {
			loge("Mixed scene format imports are not supported");
			import_result(ImportResult.ERROR, primary_path);
		} else if (res == ImportResult.SUCCESS && fbx_filenames != null) {
			FBXImporter.import(import_result, database, destination_dir, fbx_filenames, parent_window);
		} else if (res == ImportResult.SUCCESS && gltf_filenames != null) {
			GLTFImporter.import(import_result, database, destination_dir, gltf_filenames, parent_window);
		} else if (res == ImportResult.SUCCESS && obj_filenames != null) {
			OBJImporter.import(import_result, database, destination_dir, obj_filenames, parent_window);
		} else {
			import_result(res, primary_path);
		}
	}

} /* namespace MeshResource */

} /* namespace Crown */
