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
		Guid?[] bindings = db.get_set(component_id, db.property_index(component_id, STRING_ID_64("data.materials", 0xb4c01840c957402d)));
		foreach (Guid? binding_id in bindings) {
			if (db.get_string(binding_id, db.property_index(binding_id, STRING_ID_64("data.slot", 0x0de060e1cd2f27fe))) == slot) {
				db.set_resource(binding_id, db.property_index(binding_id, STRING_ID_64("data.material", 0xf014ddbddc53c116)), material);
				return;
			}
		}
		Guid binding_id = Guid.new_guid();
		db.create(binding_id, STRING_ID_64(OBJECT_TYPE_MESH_MATERIAL, 0x6701353384dd782d));
		db.set_string(binding_id, db.property_index(binding_id, STRING_ID_64("data.slot", 0x0de060e1cd2f27fe)), slot);
		db.set_resource(binding_id, db.property_index(binding_id, STRING_ID_64("data.material", 0xf014ddbddc53c116)), material);
		db.add_to_set(component_id, db.property_index(component_id, STRING_ID_64("data.materials", 0xb4c01840c957402d)), binding_id);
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

	public static Gdk.Pixbuf pack_rma(Gdk.Pixbuf? roughness_map, Gdk.Pixbuf? metallic_map, Gdk.Pixbuf? ao_map, double roughness, double metallic)
	{
		Gdk.Pixbuf?[] channels = { roughness_map, metallic_map, ao_map };
		double[] values = { roughness, metallic, 1.0 };
		int width = 1;
		int height = 1;
		foreach (unowned Gdk.Pixbuf? image in channels) {
			if (image != null) {
				width = int.max(width, image.width);
				height = int.max(height, image.height);
			}
		}
		Gdk.Pixbuf output = new Gdk.Pixbuf(Gdk.Colorspace.RGB, false, 8, width, height);
		unowned uint8[] pixels = output.get_pixels();
		for (int channel = 0; channel < channels.length; ++channel) {
			Gdk.Pixbuf? image = channels[channel];
			uint8 fallback = (uint8)(values[channel].clamp(0.0, 1.0)*255.0 + 0.5);
			for (int y = 0; y < height; ++y) {
				for (int x = 0; x < width; ++x) {
					uint8 value = fallback;
					if (image != null) {
						unowned uint8[] input = image.get_pixels();
						int sx = (int)((int64)x*image.width/width);
						int sy = (int)((int64)y*image.height/height);
						value = input[sy*image.get_rowstride() + sx*image.get_n_channels()];
					}
					pixels[y*output.get_rowstride() + x*3 + channel] = value;
				}
			}
		}
		return output;
	}

	private static Gdk.Pixbuf? rma_input(Database db, Project project, string? resource_name, GLib.File destination) throws GLib.Error
	{
		if (resource_name == null)
			return null;
		Guid id;
		if (db.add_from_resource_path(out id, resource_name + ".texture") != LoadError.SUCCESS)
			throw new GLib.IOError.FAILED("Failed to load RMA input '%s'".printf(resource_name));
		string source = db.get_string(id, db.property_index(id, STRING_ID_64("source", 0x921f1370045bad6e)));
		GLib.File file = GLib.File.new_for_path(project.absolute_path(source));
		if (file.equal(destination))
			throw new GLib.IOError.FAILED("RMA output would overwrite input '%s'".printf(source));
		return new Gdk.Pixbuf.from_file(file.get_path());
	}

	public static int import_rma_texture(out string? resource_name
		, Database db
		, Project project
		, string destination_dir
		, bool create_textures_folder
		, string material_name
		, string? roughness_map
		, string? metallic_map
		, string? ao_map
		, double roughness
		, double metallic
		)
	{
		resource_name = null;
		string textures_dir = create_textures_folder ? Path.build_filename(destination_dir, "textures") : destination_dir;
		string directory = Path.build_filename(textures_dir, "_derived");
		string filename = Path.build_filename(directory, Path.get_basename(material_name) + "_rma.png");
		GLib.File destination = GLib.File.new_for_path(filename);
		string source = ResourceId.normalize(project.resource_filename(filename));
		string name = ResourceId.name(source);
		Guid id;
		LoadError load_error = db.add_from_resource_path(out id, name + ".texture");
		if (load_error != LoadError.SUCCESS && load_error != LoadError.NOT_FOUND) {
			loge("Failed to load derived RMA texture '%s'".printf(name));
			return 1;
		}
		try {
			Gdk.Pixbuf? r = rma_input(db, project, roughness_map, destination);
			Gdk.Pixbuf? m = rma_input(db, project, metallic_map, destination);
			Gdk.Pixbuf? a = rma_input(db, project, ao_map, destination);
			if (GLib.DirUtils.create_with_parents(directory, 0755) != 0)
				throw new GLib.IOError.FAILED("Failed to create '%s'".printf(directory));
			pack_rma(r, m, a, roughness, metallic).save(filename, "png");
		} catch (GLib.Error e) {
			loge(e.message);
			return 1;
		}
		if (load_error == LoadError.NOT_FOUND) {
			TextureResource texture = TextureResource(db, Guid.new_guid(), source, TextureFormat.RGB8, true, false, true);
			if (texture.save(project, name) != 0)
				return 1;
		} else {
			db.set_string(id, db.property_index(id, STRING_ID_64("source", 0x921f1370045bad6e)), source);
			if (db.save(project.absolute_path(name) + ".texture", id) != 0)
				return 1;
		}
		resource_name = name;
		return 0;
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
			&& db.get_string(child_id, db.property_index(child_id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a))).has_prefix("root/")
			;
	}

	public static Guid?[] imported_children(Unit unit)
	{
		Database db = unit._db;
		Guid?[] children = db.get_set(unit._id, db.property_index(unit._id, STRING_ID_64("children", 0x6fbb13de0e1dce0d)));
		if (children.length == 0
			|| db.get_string(unit._id, db.property_index(unit._id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a))) == ""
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

			db.remove_from_set(unit._id, db.property_index(unit._id, STRING_ID_64("children", 0x6fbb13de0e1dce0d)), child_id);
			db.destroy(child_id);
		}
	}

	public static void remove_owned_component(Unit unit, StringId64 type)
	{
		Guid component_id;
		if (unit.has_component(out component_id, type) && unit._db.owner(component_id) == unit._id) {
			unit._db.remove_from_set(unit._id, unit._db.property_index(unit._id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
			unit._db.destroy(component_id);
		}
	}

	public static void remove_stale_lod_group(Unit unit)
	{
		Database db = unit._db;
		Guid group_id;
		if (!unit.has_component(out group_id, STRING_ID_64(OBJECT_TYPE_LOD_GROUP, 0x97993ef522a1a9f0)))
			return;

		foreach (unowned Guid? level_id in db.get_set(group_id, db.property_index(group_id, STRING_ID_64("data.lod_levels", 0xf8b66d06ee19128f)))) {
			Guid mesh_unit_id = db.get_reference(level_id, db.property_index(level_id, STRING_ID_64("data.mesh_renderer", 0xba4d878d19255e65)));
			if (db.has_object(mesh_unit_id) && !db.is_alive(mesh_unit_id)) {
				remove_owned_component(unit, STRING_ID_64(OBJECT_TYPE_LOD_GROUP, 0x97993ef522a1a9f0));
				break;
			}
		}
	}

	public static bool remove_mesh_components(Unit unit, string resource_name)
	{
		Database db = unit._db;
		if (db.get_string(unit._id, db.property_index(unit._id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a))) == "")
			return false;

		string node_name = db.name(unit._id);
		Guid component_id;
		bool has_mesh = unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_MESH_RENDERER, 0x345b95f8df017893))
			&& db.owner(component_id) == unit._id
			&& db.get_string(component_id, db.property_index(component_id, STRING_ID_64("data.geometry_name", 0x040a59886a3e4a2d))) == node_name
			&& db.get_resource(component_id, db.property_index(component_id, STRING_ID_64("data.mesh_resource", 0xd08afb39c15cc158))) == resource_name
			;
		if (has_mesh)
			remove_owned_component(unit, STRING_ID_64(OBJECT_TYPE_MESH_RENDERER, 0x345b95f8df017893));

		if (unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e))
			&& db.owner(component_id) == unit._id
			&& db.get_string(component_id, db.property_index(component_id, STRING_ID_64("data.source", 0xeb6e9c3c75dcfe5a))) != "inline"
			&& db.get_string(component_id, db.property_index(component_id, STRING_ID_64("data.name", 0x2b855b7e7675517f))) == node_name
			&& db.get_resource(component_id, db.property_index(component_id, STRING_ID_64("data.scene", 0x8f8eae68a99b51cc))) == resource_name
			) {
			remove_owned_component(unit, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e));
			remove_owned_component(unit, STRING_ID_64(OBJECT_TYPE_ACTOR, 0xac2b738a374cf583));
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
			db.create(unit_id, STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f));
		Guid?[] old_children = imported_children(unit);
		db.set_name(unit_id, node_name);
		// editor.import_path is importer-owned metadata, not a filesystem path.
		// It identifies the source node in the imported hierarchy so reimport
		// can reuse the same unit and preserve component GUIDs.
		db.set_string(unit_id, db.property_index(unit_id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a)), import_path);

		Matrix4x4 matrix_local = Matrix4x4.from_array((GLib.GenericArray<Value?>)node["matrix_local"]);
		Vector3 position = matrix_local.t.to_vector3();
		Quaternion rotation = matrix_local.rotation();
		Vector3 scale = matrix_local.scale();

		// Create transform
		{
			Guid component_id;
			if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315))) {
				component_id = Guid.new_guid();
				db.create(component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315));
				db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
			}

			unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.position", 0xbf17708e8bd2a30b)), position);
			unit.set_component_quaternion(component_id, unit._db.property_index(component_id, STRING_ID_64("data.rotation", 0x3c8974411eeaf63c)), rotation);
			unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.scale", 0x16021af8bd4fea50)), scale);
			unit.set_component_string    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.name", 0x2b855b7e7675517f)), node_name);
		}

		// Create mesh_renderer
		{
			Guid component_id;
			if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_MESH_RENDERER, 0x345b95f8df017893))) {
				component_id = Guid.new_guid();
				db.create(component_id, STRING_ID_64(OBJECT_TYPE_MESH_RENDERER, 0x345b95f8df017893));
				db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
			}

			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.geometry_name", 0x040a59886a3e4a2d)), node_name);
			MeshResource.set_material_slot(db, component_id, "default", material_name);
			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.mesh_resource", 0xd08afb39c15cc158)), resource_name);
			unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.visible", 0xad0490cc1fffda48)), true);
		}

		// Create collider
		{
			Guid component_id;
			if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e))) {
				component_id = Guid.new_guid();
				db.create(component_id, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e));
				db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
			}

			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.shape", 0xd4ffa681b8480051)), "mesh");
			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.scene", 0x8f8eae68a99b51cc)), resource_name);
			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.name", 0x2b855b7e7675517f)), node_name);
		}

		// Create actor
		{
			Guid component_id;
			if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_ACTOR, 0xac2b738a374cf583))) {
				component_id = Guid.new_guid();
				db.create(component_id, STRING_ID_64(OBJECT_TYPE_ACTOR, 0xac2b738a374cf583));
				db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
			}

			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.class", 0xf5345d5fdfcd4f82)), "static");
			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.collision_filter", 0x493f7c3cd3e78169)), "default");
			unit.set_component_double(component_id, unit._db.property_index(component_id, STRING_ID_64("data.mass", 0xb77cc8d9b93f1d8e)), 10);
			unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.material", 0xf014ddbddc53c116)), "default");
		}

		if (parent_unit_id != unit_id)
			db.add_to_set(parent_unit_id, db.property_index(parent_unit_id, STRING_ID_64("children", 0x6fbb13de0e1dce0d)), unit_id);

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
						if (db.get_string(child_id, db.property_index(child_id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a)), "") == child_import_path) {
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
							if (!name_matches && child_unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315)))
								name_matches = child_unit.get_component_string(component_id, child_unit._db.property_index(component_id, STRING_ID_64("data.name", 0x2b855b7e7675517f)), "") == child_name;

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
			create_object_types(db);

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
			Guid unit_id;
			if (db.add_from_resource_path(out unit_id, resource_name + ".unit") != 0) {
				unit_id = Guid.new_guid();
				db.create(unit_id, STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f));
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
					db.set_string(unit_id, db.property_index(unit_id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a)), "root");

					Guid component_id;
					if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315))) {
						component_id = Guid.new_guid();
						db.create(component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315));
						db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
					}

					if (was_mesh) {
						db.set_name(unit_id, OBJECT_NAME_UNNAMED);
						unit.set_component_string(component_id, db.property_index(component_id, STRING_ID_64("data.name", 0x2b855b7e7675517f)), "");
					}
					unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.position", 0xbf17708e8bd2a30b)), VECTOR3_ZERO);
					unit.set_component_quaternion(component_id, unit._db.property_index(component_id, STRING_ID_64("data.rotation", 0x3c8974411eeaf63c)), QUATERNION_IDENTITY);
					unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.scale", 0x16021af8bd4fea50)), VECTOR3_ONE);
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
								if (db.get_string(child_id, db.property_index(child_id, STRING_ID_64("editor.import_path", 0xbfe7f0f8d6d0656a)), "") == import_path) {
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
									if (!name_matches && child_unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315)))
										name_matches = child_unit.get_component_string(component_id, child_unit._db.property_index(component_id, STRING_ID_64("data.name", 0x2b855b7e7675517f)), "") == node_name;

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
