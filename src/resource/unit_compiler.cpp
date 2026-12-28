/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"

#if CROWN_CAN_COMPILE
#include "core/containers/array.inl"
#include "core/containers/hash_map.inl"
#include "core/filesystem/file_buffer.inl"
#include "core/guid.inl"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/math/math.h"
#include "core/memory/temp_allocator.inl"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string_id.inl"
#include "device/log.h"
#include "resource/compile_options.inl"
#include "resource/physics_resource.h"
#include "resource/resource_id.inl"
#include "resource/unit_compiler.h"
#include "resource/unit_resource.h"
#include "world/types.h"
#include <algorithm>

LOG_SYSTEM(UNIT_COMPILER, "unit_compiler")

namespace crown
{
static const s32 SKIP_COMPONENT = 1;

bool operator==(const ComponentKey &a, const ComponentKey &b)
{
	return a.component_id == b.component_id
		&& a.root_unit_index == b.root_unit_index
		;
}

u32 hash<ComponentKey>::operator()(const ComponentKey &key) const
{
	return u32(key.component_id.data1 ^ key.component_id.data2 ^ key.root_unit_index);
}

struct ProjectionInfo
{
	const char *name;
	ProjectionType::Enum type;
};

static const ProjectionInfo s_projection[] =
{
	{ "perspective",  ProjectionType::PERSPECTIVE  },
	{ "orthographic", ProjectionType::ORTHOGRAPHIC }
};
CE_STATIC_ASSERT(countof(s_projection) == ProjectionType::COUNT);

struct LightInfo
{
	const char *name;
	LightType::Enum type;
};

static const LightInfo s_light[] =
{
	{ "directional", LightType::DIRECTIONAL },
	{ "omni",        LightType::OMNI        },
	{ "spot",        LightType::SPOT        }
};
CE_STATIC_ASSERT(countof(s_light) == LightType::COUNT);

struct LodFadeModeInfo
{
	const char *name;
	LodFadeMode::Enum type;
};

static const LodFadeModeInfo s_lod_fade_mode[] =
{
	{ "none",      LodFadeMode::NONE      },
	{ "crossfade", LodFadeMode::CROSSFADE }
};
CE_STATIC_ASSERT(countof(s_lod_fade_mode) == LodFadeMode::COUNT);

static ProjectionType::Enum projection_name_to_enum(const char *name)
{
	for (u32 i = 0; i < countof(s_projection); ++i) {
		if (strcmp(name, s_projection[i].name) == 0)
			return s_projection[i].type;
	}

	return ProjectionType::COUNT;
}

static LightType::Enum light_name_to_enum(const char *name)
{
	for (u32 i = 0; i < countof(s_light); ++i) {
		if (strcmp(name, s_light[i].name) == 0)
			return s_light[i].type;
	}

	return LightType::COUNT;
}

static LodFadeMode::Enum lod_fade_mode_name_to_enum(const char *name)
{
	for (u32 i = 0; i < countof(s_lod_fade_mode); ++i) {
		if (strcmp(name, s_lod_fade_mode[i].name) == 0)
			return s_lod_fade_mode[i].type;
	}

	return LodFadeMode::COUNT;
}

namespace unit_compiler
{
	static CompilerObjectSet *object_set(CompilerObject &obj, const char *key);

} // namespace unit_compiler

static s32 compile_transform(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED_2(compiler, opts);

	TransformDesc td;
	td.position = RETURN_IF_ERROR(sjson::parse_vector3   (flat_json_object::get(obj, "data.position")));
	td.rotation = RETURN_IF_ERROR(sjson::parse_quaternion(flat_json_object::get(obj, "data.rotation")));
	td.scale    = RETURN_IF_ERROR(sjson::parse_vector3   (flat_json_object::get(obj, "data.scale")));
	if (flat_json_object::has(obj, "data.name")) {
		td.name = RETURN_IF_ERROR(sjson::parse_string_id(flat_json_object::get(obj, "data.name")));
	}

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(td.position);
	bw.write(td.rotation);
	bw.write(td.scale);
	bw.write(td.name);
	return 0;
}

static s32 compile_camera(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TempAllocator4096 ta;
	DynamicString type(ta);
	RETURN_IF_ERROR(sjson::parse_string(type, flat_json_object::get(obj, "data.projection")));

	ProjectionType::Enum pt = projection_name_to_enum(type.c_str());
	RETURN_IF_FALSE(UNIT_COMPILER, pt != ProjectionType::COUNT
		, opts
		, "Unknown projection type: '%s'"
		, type.c_str()
		);

	CameraDesc cd;
	cd.type       = pt;
	cd.fov        = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.fov")));
	cd.near_range = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.near_range")));
	cd.far_range  = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.far_range")));
	cd.half_size  = 5.0f;
	if (flat_json_object::has(obj, "data.orthographic_size")) {
		cd.half_size = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.orthographic_size")));
	}

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(cd.type);
	bw.write(cd.fov);
	bw.write(cd.near_range);
	bw.write(cd.far_range);
	bw.write(cd.half_size);
	return 0;
}

static u32 parse_uint32_or(FlatJsonObject &obj, const char *key, u32 fallback)
{
	const char *value = flat_json_object::get(obj, key);
	return value != NULL ? sjson::parse_uint32(value) : fallback;
}

static s32 compile_mesh_renderer(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	// Parse mesh and geometry references.
	TempAllocator4096 ta;
	DynamicString mesh_resource(ta);
	RETURN_IF_ERROR(sjson::parse_string(mesh_resource, flat_json_object::get(obj, "data.mesh_resource")));
	DynamicString geometry_name(ta);
	RETURN_IF_ERROR(sjson::parse_string(geometry_name, flat_json_object::get(obj, "data.geometry_name")));

	WARN_IF_MISSING(UNIT_COMPILER, "mesh", mesh_resource.c_str(), opts);
	opts.add_requirement("mesh", mesh_resource.c_str());

	// Write common mesh renderer data.
	MeshRendererDesc mrd;
	mrd.mesh_resource     = RETURN_IF_ERROR(sjson::parse_resource_name(flat_json_object::get(obj, "data.mesh_resource")));
	mrd.geometry_name     = geometry_name.to_string_id();
	mrd.flags = 0u;
	{
		bool visible = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.visible")));
		mrd.flags |= visible ? RenderableFlags::VISIBLE : 0u;
	}
	if (flat_json_object::has(obj, "data.cast_shadows")) {
		bool cast_shadows = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.cast_shadows")));
		mrd.flags |= cast_shadows ? RenderableFlags::SHADOW_CASTER : 0u;
	} else {
		mrd.flags |= RenderableFlags::SHADOW_CASTER;
	}

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(mrd.mesh_resource);
	bw.write(mrd.geometry_name);
	bw.write(mrd.flags);

	// Select explicit, legacy or fallback materials.
	const bool has_materials = flat_json_object::has(obj, "data.materials");
	CompilerObjectSet *materials = has_materials
		? unit_compiler::object_set(obj, "data.materials")
		: NULL
		;
	const u32 num_materials = materials == NULL ? 0 : array::size(materials->_objects);
	const bool use_legacy_material = !has_materials && flat_json_object::has(obj, "data.material");
	DynamicString material(ta);
	if (use_legacy_material) {
		RETURN_IF_ERROR(sjson::parse_string(material, flat_json_object::get(obj, "data.material")));
		WARN_IF_MISSING(UNIT_COMPILER, "material", material.c_str(), opts);
		opts.add_requirement("material", material.c_str());
	} else if (num_materials == 0) {
		material = "core/components/noop";
		WARN_IF_MISSING(UNIT_COMPILER, "material", material.c_str(), opts);
		opts.add_requirement("material", material.c_str());
	}

	// Put the default binding first and write the material header.
	u32 default_material = UINT32_MAX;
	for (u32 i = 0; i < num_materials; ++i) {
		CompilerObject &binding = *materials->_objects[i];
		DynamicString slot(ta);
		RETURN_IF_ERROR(sjson::parse_string(slot, flat_json_object::get(binding, "data.slot")));
		if (slot == "default") {
			default_material = i;
			break;
		}
	}
	if (default_material != UINT32_MAX)
		exchange(materials->_objects[0], materials->_objects[default_material]);
	const bool add_default_material = default_material == UINT32_MAX
		&& (use_legacy_material || num_materials == 0)
		;
	mrd.num_materials = num_materials + (add_default_material ? 1 : 0);
	mrd.render_layer = RETURN_IF_ERROR(parse_uint32_or(obj, "data.render_layer", 1u));
	bw.write(mrd.num_materials);
	bw.write(mrd.render_layer);

	if (add_default_material) {
		bw.write(StringId64(material.c_str()));
		bw.write(STRING_ID_32("default", UINT32_C(0x5974b5ec)));
		bw.write(u32(0));
	}

	// Validate and write each material binding.
	Array<StringId32> slots(ta);
	for (u32 i = 0; i < num_materials; ++i) {
		CompilerObject &binding = *materials->_objects[i];
		DynamicString slot(ta);
		RETURN_IF_ERROR(sjson::parse_string(slot, flat_json_object::get(binding, "data.slot")));
		RETURN_IF_FALSE(UNIT_COMPILER, !slot.empty(), opts, "Empty mesh material slot");
		const StringId32 slot_id = slot.to_string_id();
		for (u32 j = 0; j < array::size(slots); ++j)
			RETURN_IF_FALSE(UNIT_COMPILER, slots[j] != slot_id, opts, "Duplicate mesh material slot '%s'", slot.c_str());
		array::push_back(slots, slot_id);
		material = "";
		RETURN_IF_ERROR(sjson::parse_string(material, flat_json_object::get(binding, "data.material")));
		WARN_IF_MISSING(UNIT_COMPILER, "material", material.c_str(), opts);
		opts.add_requirement("material", material.c_str());
		bw.write(StringId64(material.c_str()));
		bw.write(slot_id);
		bw.write(u32(0));
	}
	return 0;
}

static s32 compile_sprite_renderer(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TempAllocator4096 ta;
	DynamicString sprite_resource(ta);
	RETURN_IF_ERROR(sjson::parse_string(sprite_resource, flat_json_object::get(obj, "data.sprite_resource")));
	WARN_IF_MISSING(UNIT_COMPILER, "sprite"
		, sprite_resource.c_str()
		, opts
		);
	opts.add_requirement("sprite", sprite_resource.c_str());

	DynamicString material(ta);
	RETURN_IF_ERROR(sjson::parse_string(material, flat_json_object::get(obj, "data.material")));
	WARN_IF_MISSING(UNIT_COMPILER, "material"
		, material.c_str()
		, opts
		);
	opts.add_requirement("material", material.c_str());

	SpriteRendererDesc srd;
	srd.sprite_resource   = RETURN_IF_ERROR(sjson::parse_resource_name(flat_json_object::get(obj, "data.sprite_resource")));
	srd.material_resource = RETURN_IF_ERROR(sjson::parse_resource_name(flat_json_object::get(obj, "data.material")));
	srd.layer             = RETURN_IF_ERROR(sjson::parse_int          (flat_json_object::get(obj, "data.layer")));
	srd.depth             = RETURN_IF_ERROR(sjson::parse_int          (flat_json_object::get(obj, "data.depth")));
	srd.flags = 0u;
	{
		bool visible = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.visible")));
		srd.flags = visible ? RenderableFlags::VISIBLE : 0u;
	}
	if (flat_json_object::has(obj, "data.flip_x")) {
		bool flip = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.flip_x")));
		srd.flags |= flip ? RenderableFlags::SPRITE_FLIP_X : 0u;
	}
	if (flat_json_object::has(obj, "data.flip_y")) {
		bool flip = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.flip_y")));
		srd.flags |= flip ? RenderableFlags::SPRITE_FLIP_Y : 0u;
	}

	memset(srd._pad, 0, sizeof(srd._pad));

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(srd.sprite_resource);
	bw.write(srd.material_resource);
	bw.write(srd.layer);
	bw.write(srd.depth);
	bw.write(srd.flags);
	bw.write(srd._pad, sizeof(srd._pad));
	return 0;
}

static s32 compile_lod_group(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	TempAllocator4096 ta;
	CompilerObjectSet *lod_levels = unit_compiler::object_set(obj, "data.lod_levels");
	const u32 num_lod_levels = lod_levels == NULL ? 0 : array::size(lod_levels->_objects);

	DynamicString fade_mode_name(ta);
	RETURN_IF_ERROR(sjson::parse_string(fade_mode_name, flat_json_object::get(obj, "data.fade_mode")));
	LodFadeMode::Enum fade_mode = lod_fade_mode_name_to_enum(fade_mode_name.c_str());
	RETURN_IF_FALSE(UNIT_COMPILER, fade_mode != LodFadeMode::COUNT
		, opts
		, "Unknown LOD group fade mode: '%s'"
		, fade_mode_name.c_str()
		);

	const s32 level = RETURN_IF_ERROR(sjson::parse_int(flat_json_object::get(obj, "data.level")));

	Array<LodDesc> levels(default_allocator());

	if (num_lod_levels == 0) {
		opts.warning(UNIT_COMPILER, "LOD Group has no levels: inserting an empty LOD level");
		array::push_back(levels, { UINT32_MAX, 1.0f });
	}

	for (u32 i = 0; i < num_lod_levels; ++i) {
		CompilerObject &level = *lod_levels->_objects[i];
		const Guid mesh_renderer_unit_id = RETURN_IF_ERROR(sjson::parse_guid(flat_json_object::get(level, "data.mesh_renderer")));

		LodDesc desc;
		desc.unit_index   = UINT32_MAX;
		desc.screen_size  = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(level, "data.screen_size")));

		if (mesh_renderer_unit_id != GUID_ZERO) {
			const u32 root_unit_index = compiler._unit_roots[compiler._current_unit_index];
			desc.unit_index = unit_compiler::find_unit_index(compiler, mesh_renderer_unit_id, root_unit_index);
			RETURN_IF_FALSE(UNIT_COMPILER, desc.unit_index != UINT32_MAX
				, opts
				, "LOD level references a unit outside this unit resource"
				);

			Unit *mesh_renderer_unit = unit_compiler::find_unit(compiler, desc.unit_index);
			bool has_mesh_renderer = false;
			RETURN_IF_ERROR(unit_compiler::unit_has_component_type(has_mesh_renderer
				, mesh_renderer_unit
				, STRING_ID_32("mesh_renderer", UINT32_C(0xdf017893))
				));
			RETURN_IF_FALSE(UNIT_COMPILER, has_mesh_renderer
				, opts
				, "LOD level references a unit without a mesh renderer component"
				);
		}

		RETURN_IF_FALSE(UNIT_COMPILER, desc.screen_size >= 0.0f && desc.screen_size <= 1.0f
			, opts
			, "LOD level screen_size height threshold must be in [0, 1]"
			);

		array::push_back(levels, desc);
	}

	std::sort(array::begin(levels)
		, array::end(levels)
		, [](const LodDesc &a, const LodDesc &b) {
			return a.screen_size > b.screen_size;
		}
		);

	LodGroupDesc desc;
	desc.num_levels = array::size(levels);
	desc.fade_mode = fade_mode;
	desc.level = level;

	RETURN_IF_FALSE(UNIT_COMPILER, desc.level == -1 || (u32)desc.level < desc.num_levels
		, opts
		, "LOD group level must be -1 or a valid LOD index"
		);

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(desc.num_levels);
	bw.write(desc.fade_mode);
	bw.write(desc.level);
	for (u32 i = 0; i < array::size(levels); ++i) {
		bw.write(levels[i].unit_index);
		bw.write(levels[i].screen_size);
	}
	return 0;
}

static f32 parse_float_or(FlatJsonObject &obj, const char *key, f32 fallback)
{
	const char *value = flat_json_object::get(obj, key);
	return value != NULL ? sjson::parse_float(value) : fallback;
}

static s32 compile_light(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TempAllocator4096 ta;
	DynamicString type(ta);
	RETURN_IF_ERROR(sjson::parse_string(type, flat_json_object::get(obj, "data.type")));

	LightType::Enum lt = light_name_to_enum(type.c_str());

	// Older importers wrote unsupported FBX light types into units.
	if (lt == LightType::COUNT && (type == "area" || type == "volume")) {
		opts.warning(UNIT_COMPILER, "Skipping unsupported light type: '%s'", type.c_str());
		return SKIP_COMPONENT;
	}

	RETURN_IF_FALSE(UNIT_COMPILER, lt != LightType::COUNT
		, opts
		, "Unknown light type: '%s'"
		, type.c_str()
		);

	LightDesc ld;
	ld.type        = lt;
	ld.range       = RETURN_IF_ERROR(sjson::parse_float  (flat_json_object::get(obj, "data.range")));
	ld.intensity   = RETURN_IF_ERROR(sjson::parse_float  (flat_json_object::get(obj, "data.intensity")));
	ld.spot_angle  = RETURN_IF_ERROR(sjson::parse_float  (flat_json_object::get(obj, "data.spot_angle")));
	ld.color       = RETURN_IF_ERROR(sjson::parse_vector3(flat_json_object::get(obj, "data.color")));
	ld.shadow_bias        = RETURN_IF_ERROR(parse_float_or(obj, "data.shadow_bias", 0.0004f));
	ld.shadow_bias_normal = RETURN_IF_ERROR(parse_float_or(obj, "data.shadow_bias_normal", 1.0f));
	ld.flags = 0u;
	if (flat_json_object::has(obj, "data.cast_shadows")) {
		bool cast_shadows = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.cast_shadows")));
		ld.flags |= cast_shadows ? RenderableFlags::SHADOW_CASTER : 0u;
	} else {
		ld.flags |= RenderableFlags::SHADOW_CASTER;
	}

	ld.cookie = StringId64();
	const char *cookie_json = flat_json_object::get(obj, "data.cookie");
	if (cookie_json != NULL && sjson::type(cookie_json) != JsonValueType::NIL) {
		DynamicString cookie(ta);
		RETURN_IF_ERROR(sjson::parse_string(cookie, cookie_json));

		if (!cookie.empty()) {
			WARN_IF_MISSING(UNIT_COMPILER, "texture"
				, cookie.c_str()
				, opts
				);
			opts.add_requirement("texture", cookie.c_str());
			ld.cookie = RETURN_IF_ERROR(sjson::parse_resource_name(cookie_json));
		}
	}

	ld.cookie_transform = { 1.0f, 0.0f, 0.0f };
	ld.cookie_transform.x = RETURN_IF_ERROR(parse_float_or(obj, "data.cookie_scale", 1.0f));
	ld.cookie_transform.y = RETURN_IF_ERROR(parse_float_or(obj, "data.cookie_x", 0.0f));
	ld.cookie_transform.z = RETURN_IF_ERROR(parse_float_or(obj, "data.cookie_y", 0.0f));
	ld._pad = 0u;

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(ld.cookie);
	bw.write(ld.type);
	bw.write(ld.range);
	bw.write(ld.intensity);
	bw.write(ld.spot_angle);
	bw.write(ld.color);
	bw.write(ld.shadow_bias);
	bw.write(ld.shadow_bias_normal);
	bw.write(ld.flags);
	bw.write(ld.cookie_transform);
	bw.write(ld._pad);
	return 0;
}

static s32 compile_decal(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);
	TempAllocator1024 ta;

	DecalDesc dd;
	dd.texture = RESOURCE_NAME_INVALID;
	dd.color = { 1.0f, 1.0f, 1.0f };
	dd.opacity = RETURN_IF_ERROR(parse_float_or(obj, "data.opacity", 1.0f));
	dd.sort_order = RETURN_IF_ERROR(parse_uint32_or(obj, "data.sort_order", 0u));
	dd.flags = RenderableFlags::VISIBLE;
	dd.cull_mask = RETURN_IF_ERROR(parse_uint32_or(obj, "data.cull_mask", UINT32_MAX));
	dd._pad = 0u;

	RETURN_IF_FALSE(UNIT_COMPILER, dd.opacity >= 0.0f && dd.opacity <= 1.0f
		, opts
		, "Decal opacity must be in [0, 1]"
		);

	const char *texture_json = flat_json_object::get(obj, "data.texture");
	if (texture_json != NULL && sjson::type(texture_json) != JsonValueType::NIL) {
		DynamicString texture(ta);
		RETURN_IF_ERROR(sjson::parse_string(texture, texture_json));
		if (!texture.empty()) {
			WARN_IF_MISSING(UNIT_COMPILER, "texture", texture.c_str(), opts);
			opts.add_requirement("texture", texture.c_str());
			dd.texture = StringId64(texture.c_str());
		}
	}

	const char *color_json = flat_json_object::get(obj, "data.color");
	if (color_json != NULL) {
		JsonArray color(ta);
		RETURN_IF_ERROR(sjson::parse_array(color, color_json));
		RETURN_IF_FALSE(UNIT_COMPILER, array::size(color) == 3, opts, "Expected three decal color channels");
		dd.color.x = RETURN_IF_ERROR(sjson::parse_float(color[0]));
		dd.color.y = RETURN_IF_ERROR(sjson::parse_float(color[1]));
		dd.color.z = RETURN_IF_ERROR(sjson::parse_float(color[2]));
		RETURN_IF_FALSE(UNIT_COMPILER, dd.color.x >= 0.0f && dd.color.x <= 1.0f
			&& dd.color.y >= 0.0f && dd.color.y <= 1.0f
			&& dd.color.z >= 0.0f && dd.color.z <= 1.0f
			, opts
			, "Decal color channels must be in [0, 1]"
			);
	}

	if (flat_json_object::has(obj, "data.visible")) {
		const bool visible = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.visible")));
		dd.flags = visible ? RenderableFlags::VISIBLE : 0u;
	}

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(dd.texture);
	bw.write(dd.color);
	bw.write(dd.opacity);
	bw.write(dd.sort_order);
	bw.write(dd.flags);
	bw.write(dd.cull_mask);
	bw.write(dd._pad);
	return 0;
}

static s32 compile_script(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TempAllocator4096 ta;
	DynamicString script_resource(ta);
	RETURN_IF_ERROR(sjson::parse_string(script_resource, flat_json_object::get(obj, "data.script_resource")));
	RETURN_IF_MISSING(UNIT_COMPILER, "lua"
		, script_resource.c_str()
		, opts
		);
	opts.add_requirement("lua", script_resource.c_str());

	ScriptDesc sd;
	sd.script_resource = RETURN_IF_ERROR(sjson::parse_resource_name(flat_json_object::get(obj, "data.script_resource")));
	strcpy(sd.script_resource_name, script_resource.c_str());

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(sd.script_resource);
	bw.write(sd.script_resource_name, sizeof(sd.script_resource_name));
	return 0;
}

static s32 compile_animation_state_machine(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TempAllocator4096 ta;
	DynamicString state_machine_resource(ta);
	RETURN_IF_ERROR(sjson::parse_string(state_machine_resource, flat_json_object::get(obj, "data.state_machine_resource")));
	WARN_IF_MISSING(UNIT_COMPILER, "state_machine"
		, state_machine_resource.c_str()
		, opts
		);
	opts.add_requirement("state_machine", state_machine_resource.c_str());

	AnimationStateMachineDesc asmd;
	asmd.state_machine_resource = RETURN_IF_ERROR(sjson::parse_resource_name(flat_json_object::get(obj, "data.state_machine_resource")));

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(asmd.state_machine_resource);
	return 0;
}

static s32 compile_fog(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED_2(compiler, opts);

	TempAllocator4096 ta;

	FogDesc fd;
	fd.color     = RETURN_IF_ERROR(sjson::parse_vector3(flat_json_object::get(obj, "data.color")));
	fd.density   = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.density")));
	fd.range_min = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.range_min")));
	fd.range_max = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.range_max")));
	fd.sun_blend = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.sun_blend")));
	fd.enabled   = (f32)RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.enabled")));

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(fd.color);
	bw.write(fd.density);
	bw.write(fd.range_min);
	bw.write(fd.range_max);
	bw.write(fd.sun_blend);
	bw.write(fd.enabled);
	return 0;
}

static s32 compile_global_lighting(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TempAllocator4096 ta;

	DynamicString skydome_map(ta);
	RETURN_IF_ERROR(sjson::parse_string(skydome_map, flat_json_object::get(obj, "data.skydome_map")));
	WARN_IF_MISSING(UNIT_COMPILER, "texture"
		, skydome_map.c_str()
		, opts
		);
	opts.add_requirement("texture", skydome_map.c_str());

	GlobalLightingDesc ld;
	ld.skydome_map       = RETURN_IF_ERROR(sjson::parse_resource_name(flat_json_object::get(obj, "data.skydome_map")));
	ld.skydome_intensity = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.skydome_intensity")));
	ld.ambient_color     = RETURN_IF_ERROR(sjson::parse_vector3(flat_json_object::get(obj, "data.ambient_color")));
	ld.shadow_distance   = GLOBAL_LIGHTING_DEFAULT_SHADOW_DISTANCE;
	if (flat_json_object::has(obj, "data.shadow_distance")) {
		ld.shadow_distance = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.shadow_distance")));
	}
	ld._pad = 0.0f;

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(ld.skydome_map);
	bw.write(ld.skydome_intensity);
	bw.write(ld.ambient_color);
	bw.write(ld.shadow_distance);
	bw.write(ld._pad);
	return 0;
}

static s32 compile_bloom(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED_2(compiler, opts);

	TempAllocator4096 ta;

	BloomDesc desc;
	desc.enabled   = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.enabled")));
	memset(&desc._pad, 0, sizeof(desc._pad));
	desc.threshold = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.threshold")));
	desc.weight    = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.weight")));
	desc.intensity = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.intensity")));

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(desc.enabled);
	bw.write(desc._pad, sizeof(desc._pad));
	bw.write(desc.threshold);
	bw.write(desc.weight);
	bw.write(desc.intensity);
	return 0;
}

static s32 compile_tonemap(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED(compiler);

	TonemapDesc desc;
	StringId32 type = RETURN_IF_ERROR(sjson::parse_string_id(flat_json_object::get(obj, "data.type")));

	if (type == STRING_ID_32("gamma", UINT32_C(0x960fbc97))) {
		desc.type = (f32)TonemapType::GAMMA;
	} else if (type == STRING_ID_32("reinhard", UINT32_C(0x3c25f546))) {
		desc.type = (f32)TonemapType::REINHARD;
	} else if (type == STRING_ID_32("filmic", UINT32_C(0xcebb6592))) {
		desc.type = (f32)TonemapType::FILMIC;
	} else if (type == STRING_ID_32("aces", UINT32_C(0xe426fd33))) {
		desc.type = (f32)TonemapType::ACES;
	} else {
		RETURN_IF_FALSE(UNIT_COMPILER, false, opts, "Unknown tonemap type");
	}

	memset(&desc.unused, 0, sizeof(desc.unused));

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(desc.type);
	bw.write(desc.unused, sizeof(desc.unused));
	return 0;
}

static s32 compile_color_grading(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED_2(compiler, opts);

	ColorGradingDesc desc;
	const bool enabled = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.enabled")));
	desc.enabled = enabled ? 1.0f : 0.0f;
	desc.exposure_bias = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.exposure_bias")));
	desc.contrast = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.contrast")));
	desc.saturation = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.saturation")));
	const Vector3 color_filter = RETURN_IF_ERROR(sjson::parse_vector3(flat_json_object::get(obj, "data.color_filter")));
	desc.color_filter = { color_filter.x, color_filter.y, color_filter.z, 1.0f };

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(desc.enabled);
	bw.write(desc.exposure_bias);
	bw.write(desc.contrast);
	bw.write(desc.saturation);
	bw.write(desc.color_filter);
	return 0;
}

static s32 compile_vignette(Buffer &output, UnitCompiler &compiler, CompilerObject &obj, CompileOptions &opts)
{
	CE_UNUSED_2(compiler, opts);

	VignetteDesc desc;
	desc.enabled = RETURN_IF_ERROR(sjson::parse_bool(flat_json_object::get(obj, "data.enabled")));
	memset(&desc._pad, 0, sizeof(desc._pad));
	desc.radius = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.radius")));
	desc.softness = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.softness")));
	desc.roundness = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.roundness")));
	const f32 strength = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.strength")));
	const Vector3 color = RETURN_IF_ERROR(sjson::parse_vector3(flat_json_object::get(obj, "data.color")));
	desc.color = { color.x, color.y, color.z, strength };
	desc.center.x = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.center_x")));
	desc.center.y = RETURN_IF_ERROR(sjson::parse_float(flat_json_object::get(obj, "data.center_y")));
	memset(&desc._pad2, 0, sizeof(desc._pad2));

	FileBuffer fb(output);
	BinaryWriter bw(fb);
	bw.write(desc.enabled);
	bw.write(desc._pad, sizeof(desc._pad));
	bw.write(desc.radius);
	bw.write(desc.softness);
	bw.write(desc.roundness);
	bw.write(desc.color);
	bw.write(desc.center);
	bw.write(desc._pad2, sizeof(desc._pad2));
	return 0;
}

namespace unit_compiler
{
	Buffer read_unit(const char *path, CompileOptions &opts)
	{
		Buffer buf = opts.read(path);
		array::push_back(buf, '\0');
		return buf;
	}

	// Collects the prefabs data of @a unit_json and its children recursively.
	// Prefab of deeper child is collected first.
	//
	// Consider the following hierarchy:
	//
	//   Unit      Prefab
	//   A         P
	//   +-B
	//   +-C       Q
	//      +-D    +-R
	//
	// collect_prefab(A) will collect the data needed to compile
	// the unit 'A' and all its children:
	//
	// prefab_offsets[  0] = P = { prefab = nil }   <- Prefab of A
	// prefab_offsets[  1] = Q = { prefab = nil }   <- Prefab of C
	// prefab_offsets[n-1] = A = { prefab = P   }   <- A itself
	s32 collect_prefabs(UnitCompiler &c, StringId64 unit_name, const char *unit_json, bool append_data, CompileOptions &opts)
	{
		TempAllocator4096 ta;
		JsonObject prefab(ta);
		RETURN_IF_ERROR(sjson::parse(prefab, unit_json));

		if (json_object::has(prefab, "children")) {
			JsonArray children(ta);
			RETURN_IF_ERROR(sjson::parse_array(children, prefab["children"]));

			for (u32 i = 0; i < array::size(children); ++i) {
				s32 err = collect_prefabs(c, unit_name, children[i], false, opts);
				ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
			}
		}

		if (json_object::has(prefab, "prefab")
			&& sjson::type(prefab["prefab"]) == JsonValueType::STRING) {
			TempAllocator512 ta;
			DynamicString path(ta);
			RETURN_IF_ERROR(sjson::parse_string(path, prefab["prefab"]));
			RETURN_IF_MISSING(UNIT_COMPILER, "unit"
				, path.c_str()
				, opts
				);
			StringId64 name(path.c_str());
			RETURN_IF_FALSE(UNIT_COMPILER, name != unit_name, opts, "Prefab derives from itself");
			path += ".unit";

			Buffer buf = read_unit(path.c_str(), opts);
			s32 err = collect_prefabs(c, name, array::begin(buf), true, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		if (append_data) {
			u32 prefab_offset = array::size(c._prefab_data);
			array::push(c._prefab_data, unit_json, u32(prefab._end - unit_json));
			array::push_back(c._prefab_data, '\0');
			array::push_back(c._prefab_offsets, prefab_offset);
			array::push_back(c._prefab_names, unit_name);
		}

		return 0;
	}

	const char *prefab_json(UnitCompiler &c, const char *prefab_name)
	{
		StringId64 name(prefab_name);
		for (u32 i = 0; i < array::size(c._prefab_names); ++i) {
			if (c._prefab_names[i] == name)
				return &c._prefab_data[c._prefab_offsets[i]];
		}

		return NULL;
	}

	u32 object_index(const Array<CompilerObject *> &objects, const Guid &object_id, CompileOptions &opts)
	{
		CE_UNUSED(opts);

		for (u32 i = 0; i < array::size(objects); ++i) {
			CompilerObject &obj = *objects[i];
			const char *id_json = flat_json_object::has(obj, "id")
				? flat_json_object::get(obj, "id")
				: flat_json_object::get(obj, "_guid")
				;
			Guid id = RETURN_IF_ERROR(sjson::parse_guid(id_json));
			if (id == object_id)
				return i;
		}

		return UINT32_MAX;
	}

	s32 parse_component_override_guid(Guid &component_id, const StringView &key, CompileOptions &opts)
	{
		RETURN_IF_FALSE(UNIT_COMPILER
			, key.length() == GUID_BUF_LEN && key.data()[0] == '#'
			, opts
			, "Invalid component override ID: '%.*s'"
			, (int)key.length()
			, key.data()
			);

		char guid[GUID_BUF_LEN];
		strncpy(guid, key.data() + 1, sizeof(guid) - 1);
		guid[36] = '\0';

		RETURN_IF_FALSE(UNIT_COMPILER
			, guid::try_parse(component_id, guid)
			, opts
			, "Invalid component override ID: '%.*s'"
			, (int)key.length()
			, key.data()
			);

		return 0;
	}

	Unit *find_children(Unit *unit, Guid id)
	{
		CE_ENSURE(unit != NULL);

		auto cur = hash_map::begin(unit->_children);
		auto end = hash_map::end(unit->_children);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(unit->_children, cur);

			if (cur->first == id)
				return cur->second;

			Unit *child = find_children(cur->second, id);
			if (child != NULL)
				return child;
		}

		return NULL;
	}

	static u32 find_child_unit_index(Unit *unit, Guid id)
	{
		CE_ENSURE(unit != NULL);

		auto cur = hash_map::begin(unit->_children);
		auto end = hash_map::end(unit->_children);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(unit->_children, cur);

			if (cur->first == id)
				return cur->second->_index;

			const u32 child_index = find_child_unit_index(cur->second, id);
			if (child_index != UINT32_MAX)
				return child_index;
		}

		return UINT32_MAX;
	}

	static Unit *find_root_unit(UnitCompiler &c, u32 root_unit_index)
	{
		auto cur = hash_map::begin(c._units);
		auto end = hash_map::end(c._units);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(c._units, cur);

			if (cur->second->_index == root_unit_index)
				return cur->second;
		}

		return NULL;
	}

	static Unit *find_unit_by_index(Unit *unit, u32 unit_index)
	{
		CE_ENSURE(unit != NULL);

		if (unit->_index == unit_index)
			return unit;

		auto cur = hash_map::begin(unit->_children);
		auto end = hash_map::end(unit->_children);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(unit->_children, cur);

			Unit *child = find_unit_by_index(cur->second, unit_index);
			if (child != NULL)
				return child;
		}

		return NULL;
	}

	u32 find_unit_index(UnitCompiler &c, Guid unit_id, u32 root_unit_index)
	{
		Unit *root = find_root_unit(c, root_unit_index);
		if (root != NULL) {
			auto cur = hash_map::begin(c._units);
			auto end = hash_map::end(c._units);
			for (; cur != end; ++cur) {
				HASH_MAP_SKIP_HOLE(c._units, cur);

				if (cur->second != root)
					continue;

				if (cur->first == unit_id) {
					return cur->second->_index;
				}

				const u32 child_index = find_child_unit_index(root, unit_id);
				if (child_index != UINT32_MAX)
					return child_index;

				break;
			}
		}

		auto cur = hash_map::begin(c._units);
		auto end = hash_map::end(c._units);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(c._units, cur);

			if (cur->first == unit_id)
				return cur->second->_index;

			const u32 child_index = find_child_unit_index(cur->second, unit_id);
			if (child_index != UINT32_MAX)
				return child_index;
		}

		return UINT32_MAX;
	}

	Unit *find_unit(UnitCompiler &c, u32 unit_index)
	{
		auto cur = hash_map::begin(c._units);
		auto end = hash_map::end(c._units);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(c._units, cur);

			Unit *unit = find_unit_by_index(cur->second, unit_index);
			if (unit != NULL)
				return unit;
		}

		return NULL;
	}

	s32 unit_has_component_type(bool &has_type, Unit *unit, StringId32 type)
	{
		CE_ENSURE(unit != NULL);
		has_type = false;

		for (u32 i = 0; i < array::size(unit->_components); ++i) {
			CompilerObject &component = *unit->_components[i];
			const char *type_json = flat_json_object::has(component, "_type")
				? flat_json_object::get(component, "_type")
				: flat_json_object::get(component, "type")
				;
			StringId32 component_type = RETURN_IF_ERROR(sjson::parse_string_id(type_json));

			if (component_type == type) {
				has_type = true;
				return 0;
			}
		}

		return 0;
	}

	void delete_unit(Unit *unit)
	{
		auto cur = hash_map::begin(unit->_children);
		auto end = hash_map::end(unit->_children);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(unit->_children, cur);

			delete_unit(cur->second);
		}

		CE_DELETE(default_allocator(), unit);
	}

	static CompilerObjectSet *object_set(CompilerObject &obj, const char *key)
	{
		TempAllocator512 ta;
		DynamicString k(ta);
		k = key;
		return hash_map::get(obj._sets, k, (CompilerObjectSet *)NULL);
	}

	static void set_object_set(CompilerObject &obj, const char *key, CompilerObjectSet *set)
	{
		DynamicString k(default_allocator());
		k = key;
		hash_map::set(obj._sets, k, set);
	}

	static void remove_object_set(CompilerObject &obj, const char *key)
	{
		TempAllocator512 ta;
		DynamicString k(ta);
		k = key;
		CompilerObjectSet *set = hash_map::get(obj._sets, k, (CompilerObjectSet *)NULL);
		if (set != NULL) {
			CE_DELETE(default_allocator(), set);
			hash_map::remove(obj._sets, k);
		}
	}

	static void remove_property(CompilerObject &obj, const char *key)
	{
		TempAllocator512 ta;
		DynamicString k(ta);
		k = key;
		hash_map::remove(obj, k);
	}

	static s32 merge_object(CompilerObject &obj, const JsonObject &local, DynamicString &prefix);

	static s32 create_object(CompilerObject *&obj, const char *json)
	{
		TempAllocator4096 ta;
		JsonObject local(ta);
		RETURN_IF_ERROR(sjson::parse_object(local, json));
		obj = CE_NEW(default_allocator(), CompilerObject)(default_allocator());
		DynamicString prefix(default_allocator());
		const s32 err = merge_object(*obj, local, prefix);
		if (err != 0) {
			CE_DELETE(default_allocator(), obj);
			obj = NULL;
		}
		return err;
	}

	static s32 mesh_material_slot(DynamicString &slot, const JsonObject &obj)
	{
		const char *type_json = obj["_type"];
		const char *data_json = obj["data"];
		if (type_json == NULL || data_json == NULL || sjson::type(data_json) != JsonValueType::OBJECT)
			return 1;

		TempAllocator512 ta;
		DynamicString type(ta);
		RETURN_IF_ERROR(sjson::parse_string(type, type_json));
		if (type != "mesh_material")
			return 1;

		JsonObject data(ta);
		RETURN_IF_ERROR(sjson::parse_object(data, data_json));
		const char *slot_json = data["slot"];
		if (slot_json == NULL)
			return 1;
		RETURN_IF_ERROR(sjson::parse_string(slot, slot_json));
		return slot.empty() ? 1 : 0;
	}

	static s32 mesh_material_slot(DynamicString &slot, CompilerObject &obj)
	{
		const char *type_json = flat_json_object::get(obj, "_type");
		const char *slot_json = flat_json_object::get(obj, "data.slot");
		if (type_json == NULL || slot_json == NULL)
			return 1;

		TempAllocator512 ta;
		DynamicString type(ta);
		RETURN_IF_ERROR(sjson::parse_string(type, type_json));
		if (type != "mesh_material")
			return 1;

		RETURN_IF_ERROR(sjson::parse_string(slot, slot_json));
		return slot.empty() ? 1 : 0;
	}

	static s32 warn_unsupported_material(const JsonObject &obj, const DynamicString &slot)
	{
		Guid id = RETURN_IF_ERROR(sjson::parse_guid(obj["_guid"]));
		char guid_buf[GUID_DEBUG_BUF_LEN];
		logw(UNIT_COMPILER
			, "Ignoring unsupported mesh material override %s for slot '%s' without '_prefab'"
			, guid::to_debug_string(guid_buf, sizeof(guid_buf), id)
			, slot.c_str()
			);
		return 0;
	}

	static s32 find_mesh_material_slot(u32 &index, CompilerObjectSet &objects, const DynamicString &slot)
	{
		index = UINT32_MAX;
		TempAllocator512 ta;
		for (u32 i = 0; i < array::size(objects._objects); ++i) {
			DynamicString object_slot(ta);
			const s32 slot_result = mesh_material_slot(object_slot, *objects._objects[i]);
			if (slot_result < 0)
				return -1;
			if (slot_result == 0 && object_slot == slot) {
				index = i;
				break;
			}
		}
		return 0;
	}

	static s32 merge_object_set(CompilerObject &obj, const char *key, const JsonArray &local)
	{
		CompilerObjectSet *set = object_set(obj, key);
		if (set == NULL) {
			set = CE_NEW(default_allocator(), CompilerObjectSet)(default_allocator());
			set_object_set(obj, key, set);
		}

		TempAllocator4096 ta;
		Array<u8> used(ta);
		array::resize(used, array::size(local));
		HashMap<Guid, u32> replacements(ta);
		for (u32 i = 0; i < array::size(local); ++i) {
			used[i] = 0;
			TempAllocator512 ta;
			JsonObject overr(ta);
			RETURN_IF_ERROR(sjson::parse_object(overr, local[i]));
			const char *prefab = overr["_prefab"];
			const char *id = prefab != NULL ? prefab : overr["_guid"];
			Guid target_id = RETURN_IF_ERROR(sjson::parse_guid(id));
			hash_map::set(replacements, target_id, i);
		}

		for (u32 i = 0; i < array::size(set->_objects); ++i) {
			CompilerObject &source = *set->_objects[i];
			Guid source_id = RETURN_IF_ERROR(sjson::parse_guid(flat_json_object::get(source, "_guid")));
			const u32 replacement = hash_map::get(replacements, source_id, UINT32_MAX);
			if (replacement == UINT32_MAX)
				continue;

			used[replacement] = 1;
			TempAllocator512 ta;
			JsonObject overr(ta);
			RETURN_IF_ERROR(sjson::parse_object(overr, local[replacement]));
			DynamicString prefix(default_allocator());
			if (merge_object(source, overr, prefix) != 0)
				return -1;
		}

		for (u32 i = 0; i < array::size(local); ++i) {
			if (used[i])
				continue;
			TempAllocator512 ta;
			JsonObject local_object(ta);
			RETURN_IF_ERROR(sjson::parse_object(local_object, local[i]));
			if (json_object::has(local_object, "_prefab"))
				continue;

			DynamicString slot(ta);
			const s32 slot_result = mesh_material_slot(slot, local_object);
			if (slot_result < 0)
				return -1;
			if (slot_result == 0) {
				u32 inherited_slot;
				if (find_mesh_material_slot(inherited_slot, *set, slot) != 0)
					return -1;
				if (inherited_slot != UINT32_MAX) {
					if (warn_unsupported_material(local_object, slot) != 0)
						return -1;
					continue;
				}
			}

			CompilerObject *local_instance = NULL;
			if (create_object(local_instance, local[i]) != 0)
				return -1;
			array::push_back(set->_objects, local_instance);
		}

		return 0;
	}

	static s32 merge_object(CompilerObject &obj, const JsonObject &local, DynamicString &prefix)
	{
		auto cur = json_object::begin(local);
		auto end = json_object::end(local);
		for (; cur != end; ++cur) {
			JSON_OBJECT_SKIP_HOLE(local, cur);

			DynamicString key(default_allocator());
			key = prefix;
			if (!key.empty())
				key += ".";
			key += cur->first;
			hash_map::set(obj, key, cur->second);

			if (sjson::type(cur->second) == JsonValueType::OBJECT) {
				TempAllocator4096 ta;
				JsonObject child(ta);
				RETURN_IF_ERROR(sjson::parse_object(child, cur->second));
				if (merge_object(obj, child, key) != 0)
					return -1;
			} else if (sjson::type(cur->second) == JsonValueType::ARRAY) {
				TempAllocator4096 ta;
				JsonArray array(ta);
				RETURN_IF_ERROR(sjson::parse_array(array, cur->second));
				const bool objects = object_set(obj, key.c_str()) != NULL
					|| (!array::empty(array) && sjson::type(array[0]) == JsonValueType::OBJECT)
					;
				if (objects) {
					if (merge_object_set(obj, key.c_str(), array) != 0)
						return -1;
				} else {
					remove_object_set(obj, key.c_str());
				}
			} else {
				remove_object_set(obj, key.c_str());
			}
		}

		return 0;
	}

	static s32 merge_component(CompilerObject &component, const char *local_json)
	{
		TempAllocator4096 ta;
		JsonObject local(ta);
		RETURN_IF_ERROR(sjson::parse_object(local, local_json));

		const char *data_json = local["data"];
		if (data_json == NULL || sjson::type(data_json) != JsonValueType::OBJECT) {
			DynamicString prefix(default_allocator());
			return merge_object(component, local, prefix);
		}

		JsonObject data(ta);
		RETURN_IF_ERROR(sjson::parse_object(data, data_json));
		if (json_object::has(data, "materials")) {
			if (flat_json_object::has(component, "data.material")
				&& !flat_json_object::has(component, "data.materials")) {
				JsonArray materials(ta);
				RETURN_IF_ERROR(sjson::parse_array(materials, data["materials"]));
				const char *prefab = NULL;
				for (u32 i = 0; i < array::size(materials); ++i) {
					JsonObject binding(ta);
					RETURN_IF_ERROR(sjson::parse_object(binding, materials[i]));
					if (json_object::has(binding, "_prefab")) {
						prefab = binding["_prefab"];
						break;
					}
				}

				if (prefab != NULL) {
					CompilerObjectSet *set = CE_NEW(default_allocator(), CompilerObjectSet)(default_allocator());
					CompilerObject *binding = CE_NEW(default_allocator(), CompilerObject)(default_allocator());
					DynamicString key(default_allocator());
					key = "_guid";
					hash_map::set(*binding, key, prefab);
					key = "_type";
					hash_map::set(*binding, key, (const char *)"\"mesh_material\"");
					key = "data.slot";
					hash_map::set(*binding, key, (const char *)"\"default\"");
					key = "data.material";
					hash_map::set(*binding, key, flat_json_object::get(component, "data.material"));
					array::push_back(set->_objects, binding);
					set_object_set(component, "data.materials", set);
				} else {
					DynamicString slot(ta);
					slot = "default";
					for (u32 i = 0; i < array::size(materials); ++i) {
						JsonObject binding(ta);
						RETURN_IF_ERROR(sjson::parse_object(binding, materials[i]));
						DynamicString object_slot(ta);
						const s32 result = mesh_material_slot(object_slot, binding);
						if (result < 0)
							return -1;
						if (result == 0 && object_slot == slot) {
							if (warn_unsupported_material(binding, slot) != 0)
								return -1;
							hash_map::remove(data._map, StringView("materials"));
							break;
						}
					}
				}
			}
			if (json_object::has(data, "materials"))
				remove_property(component, "data.material");
		} else if (json_object::has(data, "material")) {
			remove_object_set(component, "data.materials");
			remove_property(component, "data.materials");
		}

		hash_map::remove(local._map, StringView("data"));
		DynamicString prefix(default_allocator());
		if (merge_object(component, local, prefix) != 0)
			return -1;
		DynamicString data_key(default_allocator());
		data_key = "data";
		hash_map::set(component, data_key, data_json);
		prefix = "data";
		return merge_object(component, data, prefix);
	}

	s32 modify_unit_components(Unit *unit, const char *unit_json, CompileOptions &opts)
	{
		TempAllocator4096 ta;
		JsonObject obj(ta);
		RETURN_IF_ERROR(sjson::parse(obj, unit_json));

		if (json_object::has(obj, "components")) {
			JsonArray components(ta);
			RETURN_IF_ERROR(sjson::parse_array(components, obj["components"]));

			// Add components.
			for (u32 cc = 0; cc < array::size(components); ++cc) {
				CompilerObject *component = NULL;
				if (create_object(component, components[cc]) != 0)
					return -1;
				array::push_back(unit->_components, component);
			}
		}

		if (json_object::has(obj, "deleted_components")) {
			JsonObject deleted_components(ta);
			RETURN_IF_ERROR(sjson::parse_object(deleted_components, obj["deleted_components"]));

			// Delete components.
			auto cur = json_object::begin(deleted_components);
			auto end = json_object::end(deleted_components);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(deleted_components, cur);

				auto key = cur->first;

				// Extract GUID from key "#xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx".
				Guid component_id;
				s32 err = parse_component_override_guid(component_id, key, opts);
				ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);

				u32 comp_idx = object_index(unit->_components, component_id, opts);
				if (comp_idx != UINT32_MAX) {
					CE_DELETE(default_allocator(), unit->_components[comp_idx]);
					u32 comp_last = array::size(unit->_components) - 1;
					if (comp_idx != comp_last)
						unit->_components[comp_idx] = unit->_components[comp_last];
					array::pop_back(unit->_components);
				} else {
					continue;
				}
			}
		}

		if (json_object::has(obj, "modified_components")) {
			JsonObject modified_components(ta);
			RETURN_IF_ERROR(sjson::parse(modified_components, obj["modified_components"]));

			// Modify components.
			auto cur = json_object::begin(modified_components);
			auto end = json_object::end(modified_components);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(modified_components, cur);

				// Extract GUID from key "#xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx".
				Guid component_id;
				s32 err = parse_component_override_guid(component_id, cur->first, opts);
				ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);

				// Merge the component so later prefab overrides see its resolved data.
				u32 comp_idx = object_index(unit->_components, component_id, opts);
				if (comp_idx != UINT32_MAX) {
					if (merge_component(*unit->_components[comp_idx], cur->second) != 0)
						return -1;
				} else {
					continue;
				}
			}
		}

		return 0;
	}

	s32 parse_unit_internal(UnitCompiler &c
		, const char *unit_json
		, Unit *instance_unit
		, Unit *parent_unit
		, CompileOptions &opts
		)
	{
		TempAllocator4096 ta;
		JsonObject obj(ta);
		RETURN_IF_ERROR(sjson::parse(obj, unit_json));

		Guid id = RETURN_IF_ERROR(sjson::parse_guid(obj["_guid"]));

		Unit *unit = instance_unit;
		if (unit == NULL) {
			unit = CE_NEW(default_allocator(), Unit)(default_allocator());
		}

		if (instance_unit == NULL) {
			if (parent_unit == NULL) {
				hash_map::set(c._units, id, unit);
			} else {
				unit->_parent = parent_unit;
				hash_map::set(parent_unit->_children, id, unit);
			}
		}

		if (json_object::has(obj, "prefab")
			&& sjson::type(obj["prefab"]) == JsonValueType::STRING) {
			TempAllocator512 ta;
			DynamicString prefab(ta);
			RETURN_IF_ERROR(sjson::parse_string(prefab, obj["prefab"]));
			const char *prefab_json_data = prefab_json(c, prefab.c_str());
			RETURN_IF_FALSE(UNIT_COMPILER, prefab_json_data != NULL
				, opts
				, "Unknown prefab: '%s'"
				, prefab.c_str()
				);

			s32 err = parse_unit_internal(c
				, prefab_json_data
				, unit
				, NULL
				, opts
				);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		s32 err = modify_unit_components(unit, unit_json, opts);
		ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);

		if (json_object::has(obj, "children")) {
			JsonArray children(ta);
			RETURN_IF_ERROR(sjson::parse_array(children, obj["children"]));

			for (u32 cc = 0; cc < array::size(children); ++cc) {
				s32 err = parse_unit_internal(c
					, children[cc]
					, NULL
					, unit
					, opts
					);
				ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
			}
		}

		if (json_object::has(obj, "deleted_children")) {
			JsonArray deleted_children(ta);
			RETURN_IF_ERROR(sjson::parse_array(deleted_children, obj["deleted_children"]));

			// Delete children.
			for (u32 ii = 0; ii < array::size(deleted_children); ++ii) {
				JsonObject obj(ta);
				RETURN_IF_ERROR(sjson::parse_object(obj, deleted_children[ii]));
				Guid id = RETURN_IF_ERROR(sjson::parse_guid(obj["id"]));

				Unit *child = find_children(unit, id);
				if (child == NULL) {
					continue;
				}

				Unit *child_parent = child->_parent;
				delete_unit(child);
				hash_map::remove(child_parent->_children, id);
			}
		}

		if (json_object::has(obj, "modified_children")) {
			JsonArray modified_children(ta);
			RETURN_IF_ERROR(sjson::parse_array(modified_children, obj["modified_children"]));

			for (u32 ii = 0; ii < array::size(modified_children); ++ii) {
				JsonObject obj(ta);
				RETURN_IF_ERROR(sjson::parse_object(obj, modified_children[ii]));
				Guid id = RETURN_IF_ERROR(sjson::parse_guid(obj["id"]));

				Unit *child = find_children(unit, id);
				if (child == NULL) {
					continue;
				}

				s32 err = modify_unit_components(child, modified_children[ii], opts);
				ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
			}
		}

		// Parse unit's editor name.
		if (json_object::has(obj, "editor")) {
			JsonObject editor(ta);
			RETURN_IF_ERROR(sjson::parse(editor, obj["editor"]));

			if (json_object::has(editor, "name")) {
				unit->_editor_name = RETURN_IF_ERROR(sjson::parse_string_id(editor["name"]));
			}
		}

		return 0;
	}

	s32 flatten(UnitCompiler &c, CompileOptions &opts);

	s32 assign_unit_indices(UnitCompiler &c, Unit *unit, u32 parent_unit_index, CompileOptions &opts)
	{
		const u32 unit_index = c._num_units;
		const u32 root_unit_index = parent_unit_index == UINT32_MAX
			? unit_index
			: c._unit_roots[parent_unit_index]
			;
		unit->_index = unit_index;
		array::push_back(c._unit_parents, parent_unit_index);
		array::push_back(c._unit_roots, root_unit_index);
		array::push_back(c._unit_names, unit->_editor_name);
		++c._num_units;

		for (u32 cc = 0; cc < array::size(unit->_components); ++cc) {
			CompilerObject &component = *unit->_components[cc];
			const char *id_json = flat_json_object::has(component, "id")
				? flat_json_object::get(component, "id")
				: flat_json_object::get(component, "_guid")
				;
			Guid component_id = RETURN_IF_ERROR(sjson::parse_guid(id_json));

			const char *type_json = flat_json_object::has(component, "_type")
				? flat_json_object::get(component, "_type")
				: flat_json_object::get(component, "type")
				;
			StringId32 comp_type = RETURN_IF_ERROR(sjson::parse_string_id(type_json));

			const ComponentKey key = { component_id, root_unit_index };
			hash_map::set(c._component_unit_index, key, unit_index);
			hash_map::set(c._component_type, key, comp_type);
		}

		auto cur = hash_map::begin(unit->_children);
		auto end = hash_map::end(unit->_children);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(unit->_children, cur);

			s32 err = assign_unit_indices(c, cur->second, unit_index, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		return 0;
	}

	s32 parse_unit_from_json(UnitCompiler &c, const char *unit_json, CompileOptions &opts)
	{
		s32 err = collect_prefabs(c, StringId64(), unit_json, true, opts);
		ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);

		u32 original_unit = c._prefab_offsets[array::size(c._prefab_offsets) - 1];
		err = parse_unit_internal(c, &c._prefab_data[original_unit], NULL, NULL, opts);
		ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);

		return flatten(c, opts);
	}

	s32 parse_unit(UnitCompiler &c, const char *path, CompileOptions &opts)
	{
		return parse_unit_from_json(c, array::begin(read_unit(path, opts)), opts);
	}

	s32 parse_unit_array_from_json(UnitCompiler &c, const char *units_array_json, CompileOptions &opts)
	{
		TempAllocator4096 ta;
		JsonArray units(ta);
		RETURN_IF_ERROR(sjson::parse_array(units, units_array_json));

		Array<u32> original_units(default_allocator());

		for (u32 i = 0; i < array::size(units); ++i) {
			s32 err = collect_prefabs(c, StringId64(), units[i], true, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
			u32 original_unit = c._prefab_offsets[array::size(c._prefab_offsets) - 1];
			array::push_back(original_units, original_unit);
		}

		for (u32 i = 0; i < array::size(units); ++i) {
			s32 err = parse_unit_internal(c, &c._prefab_data[original_units[i]], NULL, NULL, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		return flatten(c, opts);
	}

	s32 flatten_unit(UnitCompiler &c, Unit *unit, u32 parent_unit_index, CompileOptions &opts)
	{
		CE_UNUSED(parent_unit_index);

		const u32 unit_index = unit->_index;
		bool unit_has_transform = false;
		bool unit_has_decal = false;

		// Compile component data for each component type found
		// in the tree of units.
		for (u32 cc = 0; cc < array::size(unit->_components); ++cc) {
			CompilerObject &component = *unit->_components[cc];
			StringId32 comp_type;
			if (!flat_json_object::has(component, "_type")) {
				comp_type = RETURN_IF_ERROR(sjson::parse_string_id(flat_json_object::get(component, "type")));
				logw(UNIT_COMPILER, "'type' property is deprecated: replace with equivalent '_type'");
			} else {
				comp_type = RETURN_IF_ERROR(sjson::parse_string_id(flat_json_object::get(component, "_type")));
			}

			if (comp_type == STRING_ID_32("transform", UINT32_C(0xad9b5315)))
				unit_has_transform = true;
			else if (comp_type == STRING_ID_32("decal", UINT32_C(0x40fb2cb3)))
				unit_has_decal = true;

			// Append data to the component data for the specified type.
			ComponentTypeData ctd_deffault(default_allocator());
			ComponentTypeData &ctd = const_cast<ComponentTypeData &>(hash_map::get(c._component_data, comp_type, ctd_deffault));
			RETURN_IF_FALSE(UNIT_COMPILER, &ctd != &ctd_deffault, opts, "Unknown component type");

			// Compile component.
			Buffer comp_data(default_allocator());
			c._current_unit_index = unit_index;
			s32 err = ctd._compiler(comp_data, c, component, opts);
			if (err == SKIP_COMPONENT)
				continue;
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);

			// One component per unit max.
			auto cur = array::begin(ctd._unit_index);
			auto end = array::end(ctd._unit_index);
			if (std::find(cur, end, unit_index) != end) {
				char buf[STRING_ID32_BUF_LEN];
				RETURN_IF_FALSE(UNIT_COMPILER, false
					, opts
					, "Unit already has a component of type: %s"
					, comp_type.to_string(buf, sizeof(buf))
					);
			}

			array::push(ctd._data, array::begin(comp_data), array::size(comp_data));
			array::push_back(ctd._unit_index, unit_index);
			++ctd._num;
		}

		RETURN_IF_FALSE(UNIT_COMPILER, !unit_has_decal || unit_has_transform
			, opts
			, "Units with a decal must have a transform component"
			);

		// Flatten children tree.
		auto cur = hash_map::begin(unit->_children);
		auto end = hash_map::end(unit->_children);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(unit->_children, cur);

			RETURN_IF_FALSE(UNIT_COMPILER, unit_has_transform
				, opts
				, "Units with children must have 'transform' component"
				);
			s32 err = flatten_unit(c, cur->second, unit_index, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		return 0;
	}

	void register_component_compiler(UnitCompiler &c, StringId32 type, CompileFunction fn, f32 spawn_order, FinalizeFunction finalizer = NULL)
	{
		ComponentTypeData ctd(default_allocator());
		ctd._compiler = fn;
		ctd._finalizer = finalizer;

		ComponentTypeInfo cti;
		cti._type = type;
		cti._spawn_order = spawn_order;

		hash_map::set(c._component_data, type, ctd);

		array::push_back(c._component_info, cti);
		std::sort(array::begin(c._component_info), array::end(c._component_info));
	}

	void register_component_compiler(UnitCompiler &c, const char *type, CompileFunction fn, f32 spawn_order, FinalizeFunction finalizer = NULL)
	{
		register_component_compiler(c, StringId32(type), fn, spawn_order, finalizer);
	}

	s32 flatten(UnitCompiler &c, CompileOptions &opts)
	{
		auto cur = hash_map::begin(c._units);
		auto end = hash_map::end(c._units);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(c._units, cur);

			s32 err = assign_unit_indices(c, cur->second, UINT32_MAX, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		cur = hash_map::begin(c._units);
		end = hash_map::end(c._units);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(c._units, cur);

			s32 err = flatten_unit(c, cur->second, UINT32_MAX, opts);
			ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
		}

		return 0;
	}

	s32 blob(Buffer &output, UnitCompiler &c, CompileOptions &opts)
	{
		FileBuffer fb(output);
		BinaryWriter bw(fb);

		// Count component types.
		u32 num_component_types = 0;
		auto cur = hash_map::begin(c._component_data);
		auto end = hash_map::end(c._component_data);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(c._component_data, cur);

			if (cur->second._num > 0)
				++num_component_types;
		}

		// Write header.
		UnitResource ur;
		ur.version = RESOURCE_HEADER(RESOURCE_VERSION_UNIT);
		ur.num_units = c._num_units;
		ur.num_component_types = num_component_types;

		bw.write(ur.version);
		bw.write(ur.num_units);
		bw.write(ur.num_component_types);

		// Write parents.
		for (u32 ii = 0; ii < c._num_units; ++ii)
			bw.write(c._unit_parents[ii]);

		for (u32 ii = 0; ii < array::size(c._component_info); ++ii) {
			const StringId32 comp_type = c._component_info[ii]._type;

			ComponentTypeData ctd_deffault(default_allocator());
			ComponentTypeData &ctd = hash_map::get(c._component_data, comp_type, ctd_deffault);

			if (ctd._num == 0)
				continue;

			if (ctd._finalizer != NULL && !ctd._finalized) {
				s32 err = ctd._finalizer(ctd._data, ctd._num, opts);
				ENSURE_OR_RETURN(UNIT_COMPILER, err == 0, opts);
				ctd._finalized = true;
			}

			// Write component data.
			ComponentData cd;
			cd.type = comp_type;
			cd.num_instances = ctd._num;
			cd.data_size = array::size(ctd._data);

			bw.align(alignof(ComponentData));
			bw.write(cd.type);
			bw.write(cd.num_instances);
			bw.write(cd.data_size);
			for (u32 jj = 0; jj < array::size(ctd._unit_index); ++jj)
				bw.write(ctd._unit_index[jj]);
			bw.align(16);
			bw.write(array::begin(ctd._data), array::size(ctd._data));
		}

		return 0;
	}

} // namespace unit_compiler

CompilerObjectSet::CompilerObjectSet(Allocator &a)
	: _objects(a)
{
}

CompilerObjectSet::~CompilerObjectSet()
{
	for (u32 i = 0; i < array::size(_objects); ++i)
		CE_DELETE(default_allocator(), _objects[i]);
}

CompilerObject::CompilerObject(Allocator &a)
	: FlatJsonObject(a)
	, _sets(a)
{
}

CompilerObject::~CompilerObject()
{
	auto cur = hash_map::begin(_sets);
	auto end = hash_map::end(_sets);
	for (; cur != end; ++cur) {
		HASH_MAP_SKIP_HOLE(_sets, cur);
		CE_DELETE(default_allocator(), cur->second);
	}
}

Unit::Unit(Allocator &a)
	: _index(UINT32_MAX)
	, _components(a)
	, _children(a)
	, _parent(NULL)
{
}

Unit::~Unit()
{
	for (u32 i = 0; i < array::size(_components); ++i)
		CE_DELETE(default_allocator(), _components[i]);
}

UnitCompiler::UnitCompiler(Allocator &a)
	: _units(a)
	, _prefab_data(a)
	, _prefab_offsets(a)
	, _prefab_names(a)
	, _component_data(a)
	, _component_unit_index(a)
	, _component_type(a)
	, _component_info(a)
	, _unit_names(a)
	, _unit_parents(a)
	, _unit_roots(a)
	, _current_unit_index(UINT32_MAX)
	, _num_units(0)
{
	unit_compiler::register_component_compiler(*this, "transform",               &compile_transform,                                  0.0f);
	unit_compiler::register_component_compiler(*this, "camera",                  &compile_camera,                                     1.0f);
	unit_compiler::register_component_compiler(*this, "mesh_renderer",           &compile_mesh_renderer,                              1.0f);
	unit_compiler::register_component_compiler(*this, "sprite_renderer",         &compile_sprite_renderer,                            1.0f);
	unit_compiler::register_component_compiler(*this, "light",                   &compile_light,                                      1.0f);
	unit_compiler::register_component_compiler(*this, "lod_group",               &compile_lod_group,                                  2.0f);
	unit_compiler::register_component_compiler(*this, "script",                  &compile_script,                                     1.0f);
	unit_compiler::register_component_compiler(*this, "collider",                &physics_resource_internal::compile_collider,        1.0f, &physics_resource_internal::finalize_collider);
	unit_compiler::register_component_compiler(*this, "actor",                   &physics_resource_internal::compile_actor,           2.0f);
	unit_compiler::register_component_compiler(*this, "mover",                   &physics_resource_internal::compile_mover,           2.0f);
	unit_compiler::register_component_compiler(*this, "fixed_joint",             &physics_resource_internal::compile_fixed_joint,     3.0f);
	unit_compiler::register_component_compiler(*this, "hinge_joint",             &physics_resource_internal::compile_hinge_joint,     3.0f);
	unit_compiler::register_component_compiler(*this, "spherical_joint",         &physics_resource_internal::compile_spherical_joint, 3.0f);
	unit_compiler::register_component_compiler(*this, "limb_joint",              &physics_resource_internal::compile_limb_joint,      3.0f);
	unit_compiler::register_component_compiler(*this, "spring_joint",            &physics_resource_internal::compile_spring_joint,    3.0f);
	unit_compiler::register_component_compiler(*this, "d6_joint",                &physics_resource_internal::compile_d6_joint,        3.0f);
	unit_compiler::register_component_compiler(*this, "animation_state_machine", &compile_animation_state_machine,                    3.0f);
	unit_compiler::register_component_compiler(*this, "fog",                     &compile_fog,                                        0.0f);
	unit_compiler::register_component_compiler(*this, "global_lighting",         &compile_global_lighting,                            0.0f);
	unit_compiler::register_component_compiler(*this, "bloom",                   &compile_bloom,                                      0.0f);
	unit_compiler::register_component_compiler(*this, "color_grading",           &compile_color_grading,                              0.0f);
	unit_compiler::register_component_compiler(*this, "tonemap",                 &compile_tonemap,                                    0.0f);
	unit_compiler::register_component_compiler(*this, "vignette",                &compile_vignette,                                   0.0f);
	unit_compiler::register_component_compiler(*this, "decal",                   &compile_decal,                                      1.0f);
}

UnitCompiler::~UnitCompiler()
{
	auto cur = hash_map::begin(_units);
	auto end = hash_map::end(_units);
	for (; cur != end; ++cur) {
		HASH_MAP_SKIP_HOLE(_units, cur);

		unit_compiler::delete_unit(cur->second);
	}

	hash_map::clear(_units);
}

} // namespace crown

#endif // if CROWN_CAN_COMPILE
