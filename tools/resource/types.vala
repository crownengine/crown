/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
const string OBJECT_TYPE_ACTOR                   = "actor";
const string OBJECT_TYPE_ANIMATION_EVENT         = "animation_event";
const string OBJECT_TYPE_ANIMATION_FRAME         = "animation_frame";
const string OBJECT_TYPE_ANIMATION_STATE_MACHINE = "animation_state_machine";
const string OBJECT_TYPE_BLOOM                   = "bloom";
const string OBJECT_TYPE_CAMERA                  = "camera";
const string OBJECT_TYPE_COLLIDER                = "collider";
const string OBJECT_TYPE_COLOR_GRADING           = "color_grading";
const string OBJECT_TYPE_D6_JOINT                = "d6_joint";
const string OBJECT_TYPE_FIXED_JOINT             = "fixed_joint";
const string OBJECT_TYPE_FOG                     = "fog";
const string OBJECT_TYPE_FONT                    = "font";
const string OBJECT_TYPE_FONT_GLYPH              = "font_glyph";
const string OBJECT_TYPE_GLOBAL_LIGHTING         = "global_lighting";
const string OBJECT_TYPE_HINGE_JOINT             = "hinge_joint";
const string OBJECT_TYPE_LEVEL                   = "level";
const string OBJECT_TYPE_LIGHT                   = "light";
const string OBJECT_TYPE_LIMB_JOINT              = "limb_joint";
const string OBJECT_TYPE_LOD_GROUP               = "lod_group";
const string OBJECT_TYPE_LOD_LEVEL               = "lod_level";
const string OBJECT_TYPE_MATERIAL                = "material";
const string OBJECT_TYPE_MESH                    = "mesh";
const string OBJECT_TYPE_MESH_ANIMATION          = "mesh_animation";
const string OBJECT_TYPE_MESH_BONE               = "mesh_bone";
const string OBJECT_TYPE_MESH_RENDERER           = "mesh_renderer";
const string OBJECT_TYPE_MESH_SKELETON           = "mesh_skeleton";
const string OBJECT_TYPE_MOVER                   = "mover";
const string OBJECT_TYPE_NODE_ANIMATION          = "node_animation";
const string OBJECT_TYPE_NODE_TRANSITION         = "node_transition";
const string OBJECT_TYPE_SCRIPT                  = "script";
const string OBJECT_TYPE_SOUND                   = "sound";
const string OBJECT_TYPE_SOUND_SOURCE            = "sound_source";
const string OBJECT_TYPE_SPHERICAL_JOINT         = "spherical_joint";
const string OBJECT_TYPE_SPRING_JOINT            = "spring_joint";
const string OBJECT_TYPE_SPRITE                  = "sprite";
const string OBJECT_TYPE_SPRITE_ANIMATION        = "sprite_animation";
const string OBJECT_TYPE_SPRITE_FRAME            = "sprite_frame";
const string OBJECT_TYPE_SPRITE_RENDERER         = "sprite_renderer";
const string OBJECT_TYPE_STAT_CONFIG             = "stat_config";
const string OBJECT_TYPE_STAT_COUNTER            = "stat_counter";
const string OBJECT_TYPE_STAT_PANEL              = "stat_panel";
const string OBJECT_TYPE_STATE_MACHINE           = "state_machine";
const string OBJECT_TYPE_STATE_MACHINE_NODE      = "state_machine_node";
const string OBJECT_TYPE_STATE_MACHINE_VARIABLE  = "state_machine_variable";
const string OBJECT_TYPE_TEXTURE                 = "texture";
const string OBJECT_TYPE_TEXTURE_SAMPLER         = "texture_sampler";
const string OBJECT_TYPE_TONEMAP                 = "tonemap";
const string OBJECT_TYPE_TRANSFORM               = "transform";
const string OBJECT_TYPE_UNIFORM_MATRIX4X4       = "uniform_matrix4x4";
const string OBJECT_TYPE_UNIFORM_VECTOR4         = "uniform_vector4";
const string OBJECT_TYPE_UNIT                    = "unit";
const string OBJECT_TYPE_VIGNETTE                = "vignette";
const string OBJECT_TYPE_MESH_MATERIAL           = "mesh_material";
const string OBJECT_TYPE_DECAL                   = "decal";

// UI order reference table:
//
// spatial         500
// rendering       1000
//   global_lighti 1001
//   camera        1100
//   light         1101
//   mesh          1102
//   sprite        1103
//   lod_group     1104
//   fog           1105
//   decal         1106
// physics         2000
//   collider      2100
//   actor         2101
//   mover         2102
//   fixed_joint   2103
//   hinge_joint   2104
//   spring_joint  2105
//   spherical_joint 2106
//   d6_joint      2107
//   limb_joint    2108
// animation       3000
//   state_machine 3100
// scripting       7000
//   lua_script    7100
// post-processing 9000
//   bloom         9100
//   color_grading 9200
//   tonemap       9900
//   vignette      9950

public static void node_name_enum_callback(InputField enum_property, InputEnum combo, Project project)
{
	try {
		string? path = ResourceId.path(OBJECT_TYPE_MESH, (string?)enum_property.union_value());
		Mesh mesh = Mesh.load_from_path(project, path);

		combo.clear();
		for (int i = 0; i < mesh._nodes.length; ++i)
			combo.append(mesh._nodes[i], mesh._nodes[i]);
	} catch (JsonSyntaxError e) {
		loge(e.message);
	}
}

public static void class_enum_callback(InputField property_enum, InputEnum combo, Project project)
{
	try {
		string path = ResourceId.path("physics_config", "global");
		GLib.HashTable<string, Value?> global = SJSON.load_from_path(project.absolute_path(path));

		combo.clear();
		if (global.contains("actors")) {
			GLib.HashTable<string, Value?> obj = (GLib.HashTable<string, Value?>)global["actors"];
			obj.foreach((key, _value) => combo.append(key, key));
		}
	} catch (JsonSyntaxError e) {
		loge(e.message);
	}
}

public static void collision_filter_enum_callback(InputField property_enum, InputEnum combo, Project project)
{
	try {
		string path = ResourceId.path("physics_config", "global");
		GLib.HashTable<string, Value?> global = SJSON.load_from_path(project.absolute_path(path));

		combo.clear();
		if (global.contains("collision_filters")) {
			GLib.HashTable<string, Value?> obj = (GLib.HashTable<string, Value?>)global["collision_filters"];
			obj.foreach((key, _value) => combo.append(key, key));
		}
	} catch (JsonSyntaxError e) {
		loge(e.message);
	}
}

public static void material_enum_callback(InputField property_enum, InputEnum combo, Project project)
{
	try {
		string path = ResourceId.path("physics_config", "global");
		GLib.HashTable<string, Value?> global = SJSON.load_from_path(project.absolute_path(path));

		combo.clear();
		if (global.contains("materials")) {
			GLib.HashTable<string, Value?> obj = (GLib.HashTable<string, Value?>)global["materials"];
			obj.foreach((key, _value) => combo.append(key, key));
		}
	} catch (JsonSyntaxError e) {
		loge(e.message);
	}
}

public static void mesh_material_name_aspect(out string name, Database database, Guid id)
{
	name = database.get_string(id, database.property_index(id, STRING_ID_64("data.slot", 0x0de060e1cd2f27fe)));
}

public static void create_object_types(Database database)
{
	PropertyDefinition[] properties;

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.position",
			tooltip = _("Local Position."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.rotation",
			tooltip = _("Local Rotation."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.scale",
			deffault = VECTOR3_ONE,
			tooltip = _("Local Scale."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.name",
			hidden = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_TRANSFORM
		, properties
		, 500
		, _("General")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enabled",
			deffault = false,
			tooltip = _("Enable vignette effect."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.color",
			editor = PropertyEditorType.COLOR,
			min = VECTOR3_ZERO,
			max = VECTOR3_ONE,
			deffault = VECTOR3_ZERO,
			tooltip = _("Tint color of the vignette."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.strength",
			min = 0.0,
			max = 1.0,
			deffault = 0.8,
			tooltip = _("Overall blend strength of the effect."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.radius",
			min = 0.0,
			max = 1.0,
			deffault = 0.6,
			tooltip = _("Normalized distance from the center where darkening begins."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.softness",
			min = 0.0,
			deffault = 0.6,
			tooltip = _("Width of the fade between the full scene color and the full tint."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.roundness",
			min = 0.001,
			max = 64.0,
			deffault = 2.0,
			tooltip = _("Shape exponent: 2.0 is round/elliptical, higher values are squarer."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.center_x",
			min = 0.0,
			max = 1.0,
			deffault = 0.5,
			tooltip = _("Horizontal center of the vignette."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.center_y",
			min = 0.0,
			max = 1.0,
			deffault = 0.5,
			tooltip = _("Vertical center of the vignette."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_VIGNETTE
		, properties
		, 9950
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.mesh_resource",
			label = _("Scene"),
			resource_type = OBJECT_TYPE_MESH,
			deffault = "core/components/noop",
			tooltip = _("Mesh resource where to read geometries from."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.geometry_name",
			label = _("Node"),
			editor = PropertyEditorType.ENUM,
			enum_property = "data.mesh_resource",
			enum_callback = node_name_enum_callback,
			deffault = "Noop",
			tooltip = _("Geometry to render."),
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.material",
			resource_type = OBJECT_TYPE_MATERIAL,
			deffault = "core/components/noop",
			hidden = true,
			tooltip = _("Material used to render to the geometry."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.visible",
			deffault = true,
			tooltip = _("Enable geometry rendering. If disabled it skips any rendering, for example shadow casting."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.cast_shadows",
			deffault = true,
			tooltip = _("Enable geometry shadow rendering."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "data.materials",
			label = _("Materials"),
			object_type = STRING_ID_64(OBJECT_TYPE_MESH_MATERIAL, 0x6701353384dd782d),
			fixed_set = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.UINT32,
			name = "data.render_layer",
			deffault = (uint32)1,
			tooltip = _("The mesh's 32-bit render layer mask."),
		},
	};
	database.create_object_type(OBJECT_TYPE_MESH_RENDERER
		, properties
		, 1102
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT | ObjectTypeFlags.LEAF
		, OBJECT_TYPE_TRANSFORM
		);

	PropertyDefinition[] material_properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.slot",
			deffault = "",
			hidden = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.material",
			resource_type = OBJECT_TYPE_MATERIAL,
			deffault = "core/fallback/fallback",
		},
	};
	StringId64 mesh_material_type = database.create_object_type(OBJECT_TYPE_MESH_MATERIAL, material_properties, 1102);
	database.set_aspect(mesh_material_type, STRING_ID_64("name", 0xd4c943cba60c270b), mesh_material_name_aspect);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.sprite_resource",
			label = _("Sprite"),
			resource_type = OBJECT_TYPE_SPRITE,
			deffault = "core/components/noop",
			tooltip = _("Sprite resource containing frames."),
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.material",
			resource_type = OBJECT_TYPE_MATERIAL,
			deffault = "core/components/noop",
			tooltip = _("Material used to render the sprite."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.layer",
			min = 0.0,
			max = 7.0,
			tooltip = _("Sorting layer. Higher values makes the sprite appear in front."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.depth",
			min = 0.0,
			max = (double)uint32.MAX,
			tooltip = _("Higher values make the sprite apper in front of other sprites in the same layer."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.visible",
			deffault = true,
			tooltip = _("Enable sprite rendering."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.flip_x",
			tooltip = _("Flips the sprite on the X axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.flip_y",
			tooltip = _("Flips the sprite on the Y axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_SPRITE_RENDERER
		, properties
		, 1103
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.type",
			editor = PropertyEditorType.ENUM,
			enum_values = { "directional", "omni", "spot" },
			deffault = "omni",
			tooltip = _("Light type."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name =  "data.range",
			min = 0.0,
			deffault = 15.0,
			tooltip = _("Objects farther than this value won't be lit."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.intensity",
			min = 0.0,
			deffault = 500.0,
			tooltip = _("Light intensity."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.spot_angle",
			editor = PropertyEditorType.ANGLE,
			min = 0.0,
			max = 90.0,
			deffault = MathUtils.rad(45.0),
			tooltip = _("Angle of the light's outer cone (Spot only)."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name =  "data.color",
			editor = PropertyEditorType.COLOR,
			min = VECTOR3_ZERO,
			max = VECTOR3_ONE,
			deffault = VECTOR3_ONE,
			tooltip = _("Light color."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.shadow_bias",
			min =  0.0,
			max =  1.0,
			deffault = 0.0004,
			tooltip = _("Too low values increase shadow acne. Too high values cause peter-panning."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.shadow_bias_normal",
			min = 0.0,
			deffault = 1.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name =  "data.cast_shadows",
			deffault = true,
			tooltip = _("Enable shadow casting.")
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.cookie",
			label = _("Cookie"),
			resource_type = OBJECT_TYPE_TEXTURE,
			tooltip = _("Light cookie pattern."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.cookie_scale",
			min = 0.001,
			deffault = 1.0,
			tooltip = _("Cookie pattern size."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.cookie_x",
			label = _("Offset"),
			deffault = 0.0,
			tooltip = _("Cookie offset along X axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.cookie_y",
			deffault = 0.0,
			tooltip = _("Cookie offset along Y axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_LIGHT
		, properties
		, 1101
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.mesh_renderer",
			deffault = GUID_ZERO,
			tooltip = _("Mesh to render at this LOD level."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name =  "data.screen_size",
			min = 0.0,
			max = 1.0,
			deffault = 1.0,
			tooltip = _("Activate this LOD level when the group height covers this screen percentage or less."),
		},
	};
	database.create_object_type(OBJECT_TYPE_LOD_LEVEL
		, properties
		, 1104
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.level",
			min = -1.0,
			deffault = -1.0,
			tooltip = _("Select the LOD level to render. Use -1 for automatic selection."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.fade_mode",
			editor = PropertyEditorType.ENUM,
			enum_values = { "none", "crossfade" },
			deffault = "none",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "data.lod_levels",
			object_type = STRING_ID_64(OBJECT_TYPE_LOD_LEVEL, 0x5aeafa4cb5acd79a),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 2.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_LOD_GROUP
		, properties
		, 1104
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT | ObjectTypeFlags.LEAF
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.projection",
			editor = PropertyEditorType.ENUM,
			enum_values = { "orthographic", "perspective" },
			deffault = "perspective",
			tooltip = _("Camera projection type."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.fov",
			label = _("FOV"),
			editor = PropertyEditorType.ANGLE,
			min = 0.0,
			max = 90.0,
			deffault = MathUtils.rad(45.0),
			tooltip = _("Vertical Field of View."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.orthographic_size",
			min = 0.01,
			deffault = 5.0,
			tooltip = _("Vertical half-size of the orthographic view volume."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.near_range",
			min = 0.01,
			deffault = 0.1,
			tooltip = _("Objects closer than this value will not be rendered."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.far_range",
			min = 0.01,
			deffault = 1000.0,
			tooltip = _("Objects farther than this value will not be rendered."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_CAMERA
		, properties
		, 1100
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.source",
			editor = PropertyEditorType.ENUM,
			enum_values = { "mesh", "inline" },
			deffault = "mesh",
			tooltip = _("Collider type. Inline let you specify the geometry manually."),
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.scene",
			resource_type = OBJECT_TYPE_MESH,
			deffault = "core/components/noop",
			tooltip = _("Mesh resource where to read geometries from."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.name",
			label = _("Node"),
			editor = PropertyEditorType.ENUM,
			enum_property = "data.scene",
			enum_callback = node_name_enum_callback,
			deffault = "Noop",
			tooltip = _("Geometry to use as collider (Mesh only)."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.shape",
			editor = PropertyEditorType.ENUM,
			enum_values = { "sphere", "capsule", "box", "convex_hull", "mesh" },
			deffault = "box",
			tooltip = _("Shape to use as collider (Inline only)."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.collider_data.position",
			tooltip = _("Shape's local position."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.collider_data.rotation",
			tooltip = _("Shape's local rotation."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.collider_data.half_extents",     // Box only.
			min = VECTOR3_ZERO,
			deffault = Vector3(0.5, 0.5, 0.5),
			tooltip = _("Box radius."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.collider_data.radius",     // Sphere and capsule only.
			min = 0.0,
			deffault = 0.5,
			tooltip = _("Sphere or Capsule radius."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.collider_data.height",     // Capsule only.
			min = 0.0,
			deffault = 1.0,
			tooltip = _("Capsule height."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_COLLIDER
		, properties
		, 2100
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "_global_physics_config",
			deffault = "global",
			resource_type = "physics_config",
			hidden = true,
			not_serialized = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.class",
			editor = PropertyEditorType.ENUM,
			enum_property = "_global_physics_config",
			enum_callback = class_enum_callback,
			deffault = "static",
			tooltip = _("Actor class."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.collision_filter",
			editor = PropertyEditorType.ENUM,
			enum_property = "_global_physics_config",
			enum_callback = collision_filter_enum_callback,
			deffault = "default",
			tooltip = _("Actor collision filter."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.material",
			editor = PropertyEditorType.ENUM,
			enum_property = "_global_physics_config",
			enum_callback = material_enum_callback,
			deffault = "default",
			tooltip = _("Actor physics material."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.mass",
			min = 0.0,
			deffault = 1.0,
			tooltip = _("Actor physical mass."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.lock_translation_x",
			tooltip = _("Prevent the actor from moving along the X axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.lock_translation_y",
			tooltip = _("Prevent the actor from moving along the Y axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.lock_translation_z",
			tooltip = _("Prevent the actor from moving along the Z axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.lock_rotation_x",
			tooltip = _("Prevent the actor from rotating around the X axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.lock_rotation_y",
			tooltip = _("Prevent the actor from rotating around the Y axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.lock_rotation_z",
			tooltip = _("Prevent the actor from rotating around the Z axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 2.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_ACTOR
		, properties
		, 2101
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.script_resource",
			label = _("Script"),
			resource_type = "lua",
			deffault = "core/components/noop",
			tooltip = _("Script."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_SCRIPT
		, properties
		, 7100
		, _("Scripting")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.state_machine_resource",
			label = _("State Machine"),
			resource_type = OBJECT_TYPE_STATE_MACHINE,
			deffault = "core/components/noop",
			tooltip = _("State Machine."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_ANIMATION_STATE_MACHINE
		, properties
		, 3100
		, _("Animation")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "source",
		},
	};
	database.create_object_type(OBJECT_TYPE_SOUND, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "position",
			tooltip = _("Local position."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "rotation",
			tooltip = _("Local rotation."),
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "name",
			resource_type = OBJECT_TYPE_SOUND,
			deffault = null,
			tooltip = _("Sound resource to play."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "range",
			min = 0.0,
			deffault = 10.0,
			tooltip = _("Listeners farther than this value will not hear the sound."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "volume",
			min = 0.0,
			max = 1.0,
			deffault = 1.0,
			tooltip = _("Sound volume."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "loop",
			tooltip = _("Restart playback at the end."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "group",
			deffault = "music",
			tooltip = _("Mixing group this sound belongs to."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "editor.name",
			deffault = "sound",
			hidden = true,
			tooltip = _("Instance name inside the level."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "editor.hidden",
			deffault = false,
			hidden = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "editor.locked",
			deffault = false,
			hidden = true,
		},
	};
	StringId64 sound_source_type = database.create_object_type(OBJECT_TYPE_SOUND_SOURCE, properties, 3.0);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "frame",
			min = 0.0
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "index",
			min = 0.0
		},
	};
	database.create_object_type(OBJECT_TYPE_ANIMATION_FRAME, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "frames",
			object_type = STRING_ID_64(OBJECT_TYPE_ANIMATION_FRAME, 0x5b6893db5cc56d9e),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "frames_per_second",
			min = 0.0,
			tooltip = _("Speed at which the animation will be played."),
		},
	};
	database.create_object_type(OBJECT_TYPE_SPRITE_ANIMATION, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "index",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "pivot",
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "region",
		},
	};
	database.create_object_type(OBJECT_TYPE_SPRITE_FRAME, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "frames",
			object_type = STRING_ID_64(OBJECT_TYPE_SPRITE_FRAME, 0x1fb42b4c64dd9c48),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "width",
			min = 0.0
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "height",
			min = 0.0
		},
	};
	database.create_object_type(OBJECT_TYPE_SPRITE, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name =  "data.color",
			editor = PropertyEditorType.COLOR,
			min = VECTOR3_ZERO,
			max = VECTOR3_ONE,
			deffault = Vector3(0.83, 0.83, 0.83),
			tooltip = _("Fog color."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.density",
			min = 0.0,
			deffault = 0.02,
			tooltip = _("Fog density."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name =  "data.range_min",
			min = 0.0,
			tooltip = _("Distance from the camera where the fog starts."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name =  "data.range_max",
			min = 0.0,
			deffault = 1000.0,
			tooltip = _("Distance from the camera where the fog ends."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.sun_blend",
			min =  0.0,
			max =  1.0,
			tooltip = _("Blend sun and fog colors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enabled",
			tooltip = _("Enable fog effect."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_FOG
		, properties
		, 1105
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.texture",
			resource_type = OBJECT_TYPE_TEXTURE,
			tooltip = _("Texture to project along local -Z. Leave empty to disable projection."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.color",
			editor = PropertyEditorType.COLOR,
			min = VECTOR3_ZERO,
			max = VECTOR3_ONE,
			deffault = VECTOR3_ONE,
			tooltip = _("Tint applied to the projected texture."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.opacity",
			min = 0.0,
			max = 1.0,
			deffault = 1.0,
			tooltip = _("Multiplies the texture's alpha."),
		},
		PropertyDefinition()
		{
			type = PropertyType.UINT32,
			name = "data.sort_order",
			tooltip = _("Higher values draw on top of lower values."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.visible",
			deffault = true,
			tooltip = _("Enable decal projection."),
		},
		PropertyDefinition()
		{
			type = PropertyType.UINT32,
			name = "data.cull_mask",
			deffault = uint32.MAX,
			tooltip = _("Project onto meshes whose render layer shares a bit with this mask."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 1.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_DECAL
		, properties
		, 1106
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "_global_physics_config",
			deffault = "global",
			resource_type = "physics_config",
			hidden = true,
			not_serialized = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.height",
			min = 0.0,
			deffault = 1.80,
			tooltip = _("Mover capsule height."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.radius",
			min = 0.0,
			deffault = 0.50,
			tooltip = _("Mover capsule radius."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.max_slope_angle",
			editor = PropertyEditorType.ANGLE,
			min = 0.0,
			max = 90.0,
			deffault = MathUtils.rad(45.0f),
			tooltip = _("Mover won't climb slopes steeper than this angle."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.step_height",
			min = 0.0,
			deffault = 0.5,
			tooltip = _("Mover step height."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.collision_filter",
			editor = PropertyEditorType.ENUM,
			enum_property = "_global_physics_config",
			enum_callback = collision_filter_enum_callback,
			deffault = "default",
			tooltip = _("Mover collision filter."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.center",
			tooltip = _("Capsule center relative to the local position."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 2.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_MOVER
		, properties
		, 2102
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_TRANSFORM
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.other_actor",
			label = _("Other Unit"),
			deffault = GUID_ZERO,
			tooltip = _("Other unit to attach the joint to. Leave empty to attach the joint to the world."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enable_collisions",
			tooltip = _("Enable collisions between the connected actors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.break_force",
			input_double_flags = InputDoubleFlags.INFINITY,
			deffault = (double)float.MAX,
			min = 0.0,
			tooltip = _("Linear break threshold. Use Infinity to disable breaking."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_FIXED_JOINT
		, properties
		, 2103
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_ACTOR
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.other_actor",
			label = _("Other Unit"),
			deffault = GUID_ZERO,
			tooltip = _("Other unit to attach the joint to. Leave empty to attach the joint to the world."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.other_position",
			tooltip = _("Other position in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.position",
			tooltip = _("Position in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enable_collisions",
			tooltip = _("Enable collisions between the connected actors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.break_force",
			input_double_flags = InputDoubleFlags.INFINITY,
			deffault = (double)float.MAX,
			min = 0.0,
			tooltip = _("Linear break threshold. Use Infinity to disable breaking."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_SPHERICAL_JOINT
		, properties
		, 2106
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_ACTOR
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.other_actor",
			label = _("Other Unit"),
			deffault = GUID_ZERO,
			tooltip = _("Other unit to attach the joint to. Leave empty to attach the joint to the world."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.other_position",
			tooltip = _("Other position in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.other_rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Other rotation in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.position",
			tooltip = _("Position in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Joint rotation in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.linear_motion_x",
			label = _("Linear X Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How motion along the joint X axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.linear_motion_y",
			label = _("Linear Y Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How motion along the joint Y axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.linear_motion_z",
			label = _("Linear Z Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How motion along the joint Z axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.linear_lower_limit",
			deffault = VECTOR3_ZERO,
			tooltip = _("Per-axis linear lower limits, used when the corresponding linear motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.linear_upper_limit",
			deffault = VECTOR3_ZERO,
			tooltip = _("Per-axis linear upper limits, used when the corresponding linear motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.angular_motion_x",
			label = _("Angular X Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How rotation around the joint X axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.angular_motion_y",
			label = _("Angular Y Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How rotation around the joint Y axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.angular_motion_z",
			label = _("Angular Z Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How rotation around the joint Z axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.angular_lower_limit",
			deffault = VECTOR3_ZERO,
			editor = PropertyEditorType.ANGLE,
			tooltip = _("Per-axis angular lower limits, used when the corresponding angular motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.angular_upper_limit",
			deffault = VECTOR3_ZERO,
			editor = PropertyEditorType.ANGLE,
			tooltip = _("Per-axis angular upper limits, used when the corresponding angular motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.linear_motor_x",
			label = _("Linear X Motor"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "off", "velocity", "position" },
			deffault = "off",
			tooltip = _("Motor mode for motion along the joint X axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.linear_motor_y",
			label = _("Linear Y Motor"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "off", "velocity", "position" },
			deffault = "off",
			tooltip = _("Motor mode for motion along the joint Y axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.linear_motor_z",
			label = _("Linear Z Motor"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "off", "velocity", "position" },
			deffault = "off",
			tooltip = _("Motor mode for motion along the joint Z axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.linear_target_velocity",
			deffault = VECTOR3_ZERO,
			tooltip = _("Linear motor target velocity, used by axes whose linear motor mode is Velocity."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.linear_target_position",
			deffault = VECTOR3_ZERO,
			tooltip = _("Linear motor target position, used by axes whose linear motor mode is Position."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.linear_max_motor_force",
			deffault = VECTOR3_ZERO,
			tooltip = _("Per-axis linear motor force limits."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.angular_motor_x",
			label = _("Angular X Motor"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "off", "velocity", "position" },
			deffault = "off",
			tooltip = _("Motor mode for rotation around the joint X axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.angular_motor_y",
			label = _("Angular Y Motor"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "off", "velocity", "position" },
			deffault = "off",
			tooltip = _("Motor mode for rotation around the joint Y axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.angular_motor_z",
			label = _("Angular Z Motor"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "off", "velocity", "position" },
			deffault = "off",
			tooltip = _("Motor mode for rotation around the joint Z axis."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.angular_target_velocity",
			deffault = VECTOR3_ZERO,
			tooltip = _("Angular motor target velocity, used by axes whose angular motor mode is Velocity."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.angular_target_position",
			deffault = VECTOR3_ZERO,
			editor = PropertyEditorType.ANGLE,
			tooltip = _("Angular motor target position, used by axes whose angular motor mode is Position."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.angular_max_motor_force",
			deffault = VECTOR3_ZERO,
			tooltip = _("Per-axis angular motor force limits."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enable_collisions",
			tooltip = _("Enable collisions between the connected actors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.break_force",
			input_double_flags = InputDoubleFlags.INFINITY,
			deffault = (double)float.MAX,
			min = 0.0,
			tooltip = _("Linear break threshold. Use Infinity to disable breaking."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_D6_JOINT
		, properties
		, 2107
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_ACTOR
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.other_actor",
			label = _("Other Unit"),
			deffault = GUID_ZERO,
			tooltip = _("Other unit to attach the joint to. Leave empty to attach the joint to the world."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.other_position",
			tooltip = _("Other position in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.other_rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Other rotation in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.position",
			tooltip = _("Position in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Joint rotation in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.twist_motion",
			label = _("Twist Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How twist around the joint X axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.swing_y_motion",
			label = _("Swing Y Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How swing around the joint Y axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.swing_z_motion",
			label = _("Swing Z Motion"),
			editor = PropertyEditorType.ENUM,
			enum_values = { "locked", "limited", "free" },
			deffault = "locked",
			tooltip = _("How swing around the joint Z axis is constrained."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.twist_lower_limit",
			deffault = 0.0,
			editor = PropertyEditorType.ANGLE,
			tooltip = _("Lower twist limit, used when Twist Motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.twist_upper_limit",
			deffault = 0.0,
			editor = PropertyEditorType.ANGLE,
			tooltip = _("Upper twist limit, used when Twist Motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.swing_y_limit",
			deffault = 0.0,
			editor = PropertyEditorType.ANGLE,
			min = 0.0,
			tooltip = _("Symmetric swing limit around the joint Y axis, used when Swing Y Motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.swing_z_limit",
			deffault = 0.0,
			editor = PropertyEditorType.ANGLE,
			min = 0.0,
			tooltip = _("Symmetric swing limit around the joint Z axis, used when Swing Z Motion is Limited."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enable_collisions",
			tooltip = _("Enable collisions between the connected actors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.break_force",
			input_double_flags = InputDoubleFlags.INFINITY,
			deffault = (double)float.MAX,
			min = 0.0,
			tooltip = _("Linear break threshold. Use Infinity to disable breaking."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_LIMB_JOINT
		, properties
		, 2108
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_ACTOR
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.other_actor",
			label = _("Other Unit"),
			deffault = GUID_ZERO,
			tooltip = _("Other unit to attach the joint to. Leave empty to attach the joint to the world."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.other_position",
			tooltip = _("Other position in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.other_rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Other rotation in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.position",
			tooltip = _("Position in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.axis",
			deffault = Vector3(0, 0, 1),
			tooltip = _("Hinge axis in both joint frames."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Joint rotation in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enable_collisions",
			tooltip = _("Enable collisions between the connected actors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.break_force",
			input_double_flags = InputDoubleFlags.INFINITY,
			deffault = (double)float.MAX,
			min = 0.0,
			tooltip = _("Linear break threshold. Use Infinity to disable breaking."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.use_motor",
			tooltip = _("Enable the hinge motor."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.target_velocity",
			tooltip = _("Motor target angular velocity."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.max_motor_impulse",
			min = 0.0,
			tooltip = _("Maximum motor impulse."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.use_limits",
			tooltip = _("Enable hinge limits."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.lower_limit",
			editor = PropertyEditorType.ANGLE,
			deffault = -MathUtils.rad(45.0),
			tooltip = _("Lower hinge limit."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.upper_limit",
			editor = PropertyEditorType.ANGLE,
			deffault = MathUtils.rad(45.0),
			tooltip = _("Upper hinge limit."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.bounciness",
			min = 0.0,
			tooltip = _("Bounce factor applied at the limits."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_HINGE_JOINT
		, properties
		, 2104
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_ACTOR
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
			name = "data.other_actor",
			label = _("Other Unit"),
			deffault = GUID_ZERO,
			tooltip = _("Other unit to attach the joint to. Leave empty to attach the joint to the world."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.other_position",
			tooltip = _("Other position in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.other_rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Other rotation in Other Unit's local space, or world space if Other Unit is unset."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.position",
			tooltip = _("Position in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "data.rotation",
			deffault = QUATERNION_IDENTITY,
			tooltip = _("Joint rotation in local space."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enable_collisions",
			tooltip = _("Enable collisions between the connected actors."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.break_force",
			input_double_flags = InputDoubleFlags.INFINITY,
			deffault = (double)float.MAX,
			min = 0.0,
			tooltip = _("Linear break threshold. Use Infinity to disable breaking."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.stiffness",
			min = 0.0,
			deffault = 10.0,
			tooltip = _("Linear spring stiffness."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.damping",
			min = 0.0,
			deffault = 0.0,
			tooltip = _("Linear spring damping."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 3.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_SPRING_JOINT
		, properties
		, 2105
		, _("Physics")
		, ObjectTypeFlags.UNIT_COMPONENT
		, OBJECT_TYPE_ACTOR
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "data.skydome_map",
			label = _("Skydome Map"),
			resource_type = OBJECT_TYPE_TEXTURE,
			deffault = "core/units/skydome/skydome",
			tooltip = _("Texture to use as skydome."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.skydome_intensity",
			min = 0.0,
			deffault = 1.0,
			tooltip = _("Skydome intensity multiplier."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name =  "data.ambient_color",
			editor = PropertyEditorType.COLOR,
			min = VECTOR3_ZERO,
			max = VECTOR3_ONE,
			tooltip = _("Ambient color applied to objects."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.shadow_distance",
			label = _("Shadow Distance"),
			min = 0.0,
			deffault = 100.0,
			tooltip = _("Maximum distance from the camera at which shadows are rendered."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_GLOBAL_LIGHTING
		, properties
		, 1001
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enabled",
			deffault = true,
			tooltip = _("Enable bloom effect."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.threshold",
			min = 0.0,
			hidden = true
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.weight",
			min = 0.0,
			max = 1.0,
			deffault = 0.05,
			tooltip = _("Bloom weight."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.intensity",
			min = 0.0,
			max = 2.0,
			deffault = 0.8,
			tooltip = _("Bloom intensity multiplier."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_BLOOM
		, properties
		, 9100
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "data.enabled",
			deffault = false,
			tooltip = _("Enable color grading."),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "data.color_filter",
			editor = PropertyEditorType.COLOR,
			min = VECTOR3_ZERO,
			max = VECTOR3_ONE,
			deffault = VECTOR3_ONE,
			tooltip = _("Color to multiply with the HDR input to produce a tinted output."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.exposure_bias",
			deffault = 0.0,
			tooltip = _("Scene exposure bias in EV."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.contrast",
			min = 0.0,
			max = 2.0,
			deffault = 1.0,
			tooltip = _("Adjust the tonal range of bright and dark areas. 1.0 means neutral."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "data.saturation",
			min = 0.0,
			max = 2.0,
			deffault = 1.0,
			tooltip = _("Adjust the intensity of the colors. 1.0 means neutral."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_COLOR_GRADING
		, properties
		, 9200
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "data.type",
			editor = PropertyEditorType.ENUM,
			enum_values = { "gamma", "reinhard", "filmic", "aces" },
			deffault = "reinhard",
			tooltip = _("Tonemapping operator. Gamma means no tonemapping is applied."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "spawn_order",
			deffault = 0.0,
			hidden = true,
			not_serialized = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_TONEMAP
		, properties
		, 9900
		, _("Rendering")
		, ObjectTypeFlags.UNIT_COMPONENT
		);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "editor.name",
			deffault = OBJECT_NAME_UNNAMED,
			tooltip = _("Instance name inside the level."),
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "editor.hidden",
			deffault = false,
			hidden = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "editor.locked",
			deffault = false,
			hidden = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "prefab",
			resource_type = OBJECT_TYPE_UNIT,
			deffault = null,
			tooltip = _("Unit prefab."),
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "children",
			object_type = STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f),
		},
#if false
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "components",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "deleted_components",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "modified_components",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "deleted_children",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "modified_children",
		},
#endif /* if false */
	};
	StringId64 unit_type = database.create_object_type(OBJECT_TYPE_UNIT, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "shader",
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			resource_type = "shader",
			name = "shader_library",
			deffault = "core/shaders/default",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			object_type = STRING_ID_64(OBJECT_TYPE_TEXTURE_SAMPLER, 0x703635aedd770877),
			name = "textures",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			object_type = STRING_ID_64(OBJECT_TYPE_UNIFORM_VECTOR4, 0x0727ab62adb92bf0),
			name = "uniforms",
		},
	};
	database.create_object_type(OBJECT_TYPE_MATERIAL, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "label",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "order",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "counters",
		},
	};
	StringId64 stat_counter_type = database.create_object_type(OBJECT_TYPE_STAT_COUNTER, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "label",
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "font",
			resource_type = OBJECT_TYPE_FONT,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "font_size",
			deffault = 16.0,
			min = 1.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "material",
			resource_type = OBJECT_TYPE_MATERIAL,
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "margin.left",
			label = "Margin Left",
			deffault = "0",
			tooltip = "Fraction of the screen width.",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "margin.right",
			label = "Margin Right",
			deffault = "0",
			tooltip = "Fraction of the screen width.",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "margin.bottom",
			label = "Margin Bottom",
			deffault = "0",
			tooltip = "Fraction of the screen height.",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "margin.top",
			label = "Margin Top",
			deffault = "0",
			tooltip = "Fraction of the screen height.",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "padding.left",
			label = "Padding Left",
			deffault = 12.0,
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "padding.right",
			label = "Padding Right",
			deffault = 12.0,
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "padding.bottom",
			label = "Padding Bottom",
			deffault = 8.0,
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "padding.top",
			label = "Padding Top",
			deffault = 8.0,
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "order",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "counters",
			object_type = stat_counter_type,
		},
	};
	StringId64 stat_panel_type = database.create_object_type(OBJECT_TYPE_STAT_PANEL, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "panels",
			object_type = stat_panel_type,
		},
	};
	database.create_object_type(OBJECT_TYPE_STAT_CONFIG, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "source",
			resource_type = OBJECT_TYPE_MESH,
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "rigid_skinning",
			deffault = false,
			hidden = true,
		},
	};
	database.create_object_type(OBJECT_TYPE_MESH, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "name",
			label = _("Animation"),
			resource_type = OBJECT_TYPE_MESH_ANIMATION,
			tooltip = _("Animation to play."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "weight",
			editor = PropertyEditorType.EXPRESSION,
			tooltip = _("Expression to evaluate the animation weight."),
		}
	};
	StringId64 node_animation_type = database.create_object_type(OBJECT_TYPE_NODE_ANIMATION, properties);

	database.set_aspect(node_animation_type
		, STRING_ID_64("name", 0xd4c943cba60c270b)
		, (out name, database, id) => {
			string? anim_name = database.get_resource(id, database.property_index(id, STRING_ID_64("name", 0xd4c943cba60c270b)));
			name = anim_name == null ? "(None)" : GLib.Path.get_basename(anim_name);
		});

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "event",
			tooltip = _("Event that triggers this transition."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "mode",
			editor = PropertyEditorType.ENUM,
			enum_values = { "immediate", "wait_until_end" },
			tooltip = _("Enter the state immediately or wait until the animation ends."),
		},
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_STATE_MACHINE_NODE, 0x20aedaf23037aaf8),
			name = "to",
			tooltip = _("Animation state to enter to."),
		},
	};
	StringId64 node_transition_type = database.create_object_type(OBJECT_TYPE_NODE_TRANSITION, properties);

	database.set_aspect(node_transition_type
		, STRING_ID_64("name", 0xd4c943cba60c270b)
		, (out name, database, id) => {
			string node_name = "Unknown";
			Guid to_node = database.get_reference(id, database.property_index(id, STRING_ID_64("to", 0x9558f59f36417bc6)));
			if (to_node != GUID_ZERO)
				node_name = database.get_string(to_node, database.property_index(to_node, STRING_ID_64("name", 0xd4c943cba60c270b)));
			name = "To %s".printf(node_name);
		});

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
			deffault = "New Node",
			tooltip = _("State name."),
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "animations",
			object_type = node_animation_type,
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "loop",
			tooltip = _("Restart the animation when it ends."),
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "speed",
			editor = PropertyEditorType.EXPRESSION,
			tooltip = _("Expression to evaluate the animation speed."),
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "transitions",
			object_type = node_transition_type,
		},
	};
	StringId64 state_machine_node_type = database.create_object_type(OBJECT_TYPE_STATE_MACHINE_NODE, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
			tooltip = _("Variable name."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "value",
			tooltip = _("Variable value."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "min",
			deffault = -1.0,
			tooltip = _("Minimum value."),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "max",
			deffault = 1.0,
			tooltip = _("Maximum value."),
		},
	};
	StringId64 state_machine_variable_type = database.create_object_type(OBJECT_TYPE_STATE_MACHINE_VARIABLE, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.REFERENCE,
			object_type = STRING_ID_64(OBJECT_TYPE_STATE_MACHINE_NODE, 0x20aedaf23037aaf8),
			name = "initial_state",
			tooltip = _("Animation state to enter at the beginning."),
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "states",
			object_type = state_machine_node_type,
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "variables",
			object_type = state_machine_variable_type,
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "animation_type",
			deffault = OBJECT_TYPE_SPRITE_ANIMATION,
			hidden = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "skeleton_name",
			resource_type = OBJECT_TYPE_MESH_SKELETON,
			tooltip = _("Animation skeleton to use."),
		},
	};
	database.create_object_type(OBJECT_TYPE_STATE_MACHINE, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "editor.camera.orthographic_size",
			deffault = Vector3(20, -20, 20).length(),
		},
		PropertyDefinition()
		{
			type = PropertyType.VECTOR3,
			name = "editor.camera.position",
			deffault = Vector3(20, -20, 20),
		},
		PropertyDefinition()
		{
			type = PropertyType.QUATERNION,
			name = "editor.camera.rotation",
			deffault = Quaternion.look(Vector3(-20, 20, -20).normalize(), Vector3(0.0, 0.0, 1.0)),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "editor.camera.target_distance",
			deffault = Vector3(20, -20, 20).length(),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "editor.camera.view_type",
			deffault = (double)CameraViewType.PERSPECTIVE,
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "sounds",
			object_type = sound_source_type,
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "units",
			object_type = unit_type,
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "skydome_unit",
			resource_type = OBJECT_TYPE_UNIT,
			deffault = "core/units/skydome/skydome",
		},
	};
	database.create_object_type(OBJECT_TYPE_LEVEL, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "cp",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "width",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "height",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x_advance",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x_offset",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "y",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "y_offset",
			min = 0.0,
		},
	};
	database.create_object_type(OBJECT_TYPE_FONT_GLYPH, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "glyphs",
			object_type = STRING_ID_64(OBJECT_TYPE_FONT_GLYPH, 0x950882c567ca2dad),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "font_size",
			min = 0.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "size",
			min = 0.0,
		},
	};
	database.create_object_type(OBJECT_TYPE_FONT, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "source",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "stack_name",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "skin_name",
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "target_skeleton",
			resource_type = OBJECT_TYPE_MESH_SKELETON,
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "events",
			object_type = STRING_ID_64(OBJECT_TYPE_ANIMATION_EVENT, 0xb3d820f511d13bd1),
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "bounds_sample_rate",
			tooltip = _("Rate at which the animation is sampled to compute geometry bounds."),
			deffault = 30.0,
			min = 10.0,
			max = 60.0,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "bounds_epsilon",
			tooltip = _("Extra padding applied to the calculated geometry bounds."),
			deffault = 0.001,
			min = 0.0,
		},
	};
	database.create_object_type(OBJECT_TYPE_MESH_ANIMATION, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "children",
			object_type = STRING_ID_64(OBJECT_TYPE_MESH_BONE, 0x0e2e3f571084be90),
		},
	};
	database.create_object_type(OBJECT_TYPE_MESH_BONE, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			name = "mesh_resource",
			label = _("Source Mesh"),
			resource_type = OBJECT_TYPE_MESH,
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "skin_name",
		},
		PropertyDefinition()
		{
			type = PropertyType.OBJECTS_SET,
			name = "skeleton",
			object_type = STRING_ID_64(OBJECT_TYPE_MESH_BONE, 0x0e2e3f571084be90),
		},
	};
	database.create_object_type(OBJECT_TYPE_MESH_SKELETON, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "source",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "generate_mips",
			deffault = true,
			not_serialized = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "normal_map",
			not_serialized = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "output.android.format",
			editor = PropertyEditorType.ENUM,
			enum_values = { "BC1", "BC2", "BC3", "BC4", "BC5", "PTC14", "RGB8", "RGBA8" },
			deffault = "BC1",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.android.generate_mips",
			deffault = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "output.android.mip_skip_largest",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.android.normal_map",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.android.linear",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.android.premultiply_alpha",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "output.html5.format",
			editor = PropertyEditorType.ENUM,
			enum_values = { "BC1", "BC2", "BC3", "BC4", "BC5", "PTC14", "RGB8", "RGBA8" },
			deffault = "BC1",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.html5.generate_mips",
			deffault = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "output.html5.mip_skip_largest",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.html5.normal_map",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.html5.linear",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.html5.premultiply_alpha",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "output.linux.format",
			editor = PropertyEditorType.ENUM,
			enum_values = { "BC1", "BC2", "BC3", "BC4", "BC5", "PTC14", "RGB8", "RGBA8" },
			deffault = "BC1",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.linux.generate_mips",
			deffault = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "output.linux.mip_skip_largest",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.linux.normal_map",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.linux.linear",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.linux.premultiply_alpha",
		},
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "output.windows.format",
			editor = PropertyEditorType.ENUM,
			enum_values = { "BC1", "BC2", "BC3", "BC4", "BC5", "PTC14", "RGB8", "RGBA8" },
			deffault = "BC1",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.windows.generate_mips",
			deffault = true,
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "output.windows.mip_skip_largest",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.windows.normal_map",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.windows.linear",
		},
		PropertyDefinition()
		{
			type = PropertyType.BOOL,
			name = "output.windows.premultiply_alpha",
		},
	};
	database.create_object_type(OBJECT_TYPE_TEXTURE, properties, 0.0, null, ObjectTypeFlags.RESOURCE);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.RESOURCE,
			resource_type = OBJECT_TYPE_TEXTURE,
			name = "texture",
		},
	};
	database.create_object_type(OBJECT_TYPE_TEXTURE_SAMPLER, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "time",
		},
	};
	database.create_object_type(OBJECT_TYPE_ANIMATION_EVENT, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x.x",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x.y",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x.z",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "x.w",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "y.x",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "y.y",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "y.z",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "y.w",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "z.x",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "z.y",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "z.z",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "z.w",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "t.x",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "t.y",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "t.z",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "t.w",
		},
	};
	database.create_object_type(OBJECT_TYPE_UNIFORM_MATRIX4X4, properties);

	properties =
	{
		PropertyDefinition()
		{
			type = PropertyType.STRING,
			name = "name",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "value.x",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "value.y",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "value.z",
		},
		PropertyDefinition()
		{
			type = PropertyType.DOUBLE,
			name = "value.w",
		},
	};
	database.create_object_type(OBJECT_TYPE_UNIFORM_VECTOR4, properties);
}

} /* namespace Crown */
