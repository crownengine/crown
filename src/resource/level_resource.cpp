/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"

#if CROWN_CAN_COMPILE
#include "core/containers/array.inl"
#include "core/filesystem/file.h"
#include "core/filesystem/filesystem.h"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/memory/globals.h"
#include "core/memory/temp_allocator.inl"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string_id.inl"
#include "device/log.h"
#include "resource/compile_options.inl"
#include "resource/level_resource.h"
#include "resource/unit_compiler.h"

LOG_SYSTEM(LEVEL_RESOURCE, "level_resource")

namespace crown
{
namespace level_resource_internal
{
	static void write_header(CompileOptions &opts, const LevelResource &lr)
	{
		opts.write(lr.version);
		opts.write(lr.num_units);
		opts.write(lr.unit_names_offset);
		opts.write(lr.units_offset);
		opts.write(lr.num_sounds);
		opts.write(lr.sounds_offset);
		opts.write(lr.skydome_unit);
	}

	s32 compile(CompileOptions &opts)
	{
		Buffer buf = opts.read();
		TempAllocator4096 ta;
		JsonObject obj(ta);
		RETURN_IF_ERROR(sjson::parse(obj, buf));

		Array<LevelSound> sounds(default_allocator());
		if (json_object::has(obj, "sounds")) {
			JsonArray sounds_json(ta);
			RETURN_IF_ERROR(sjson::parse_array(sounds_json, obj["sounds"]));

			for (u32 i = 0; i < array::size(sounds_json); ++i) {
				JsonObject sound(ta);
				RETURN_IF_ERROR(sjson::parse_object(sound, sounds_json[i]));

				const char *sound_name_json = sound["name"];
				if (sound_name_json != NULL
					&& sjson::type(sound_name_json) == JsonValueType::NIL)
					continue;

				DynamicString sound_name(ta);
				RETURN_IF_ERROR(sjson::parse_string(sound_name, sound_name_json));
				WARN_IF_MISSING(LEVEL_RESOURCE, "sound"
					, sound_name.c_str()
					, opts
					);
				opts.add_requirement("sound", sound_name.c_str());

				LevelSound ls = {};
				ls.name     = RETURN_IF_ERROR(sjson::parse_resource_name(sound_name_json));
				ls.position = RETURN_IF_ERROR(sjson::parse_vector3      (sound["position"]));
				ls.volume   = RETURN_IF_ERROR(sjson::parse_float        (sound["volume"]));
				ls.range    = RETURN_IF_ERROR(sjson::parse_float        (sound["range"]));
				ls.loop     = RETURN_IF_ERROR(sjson::parse_bool         (sound["loop"]));
				ls.group    = StringId32(0u);
				if (json_object::has(sound, "group")) {
					ls.group = RETURN_IF_ERROR(sjson::parse_string_id(sound["group"]));
				}

				array::push_back(sounds, ls);
			}
		}

		UnitCompiler uc(default_allocator());

		if (json_object::has(obj, "units")) {
			s32 err = unit_compiler::parse_unit_array_from_json(uc, obj["units"], opts);
			ENSURE_OR_RETURN(LEVEL_RESOURCE, err == 0, opts);
		}

		Buffer units_blob(default_allocator());
		s32 err = unit_compiler::blob(units_blob, uc, opts);
		ENSURE_OR_RETURN(LEVEL_RESOURCE, err == 0, opts);

		StringId64 skydome_unit;
		if (json_object::has(obj, "skydome_unit")) {
			TempAllocator256 ta;
			DynamicString skydome_unit_name(ta);

			RETURN_IF_ERROR(sjson::parse_string(skydome_unit_name, obj["skydome_unit"]));
			WARN_IF_MISSING(LEVEL_RESOURCE, "unit"
				, skydome_unit_name.c_str()
				, opts
				);
			opts.add_requirement("unit", skydome_unit_name.c_str());
			skydome_unit = RETURN_IF_ERROR(sjson::parse_resource_name(obj["skydome_unit"]));
		} else {
			opts.add_requirement("unit", "core/units/skydome/skydome");
			skydome_unit = STRING_ID_64("core/units/skydome/skydome", UINT64_C(0x60bc932e8c477ec2));
		}

		// Write
		LevelResource lr = {};
		lr.version           = RESOURCE_HEADER(RESOURCE_VERSION_LEVEL);
		lr.num_units         = uc._num_units;
		lr.num_sounds        = array::size(sounds);
		lr.skydome_unit      = skydome_unit;

		write_header(opts, lr);

		// Write level sounds
		opts.align(alignof(LevelSound));
		lr.sounds_offset = opts._output.position();
		for (u32 i = 0; i < array::size(sounds); ++i) {
			opts.write(sounds[i].name);
			opts.write(sounds[i].position);
			opts.write(sounds[i].volume);
			opts.write(sounds[i].range);
			opts.write(sounds[i].loop);
			opts.write(sounds[i].group);
			opts.write(sounds[i]._pad, sizeof(sounds[i]._pad));
		}

		// Write unit names
		opts.align(alignof(StringId32));
		lr.unit_names_offset = opts._output.position();
		for (u32 i = 0; i < array::size(uc._unit_names); ++i)
			opts.write(uc._unit_names[i]);

		// Write units
		opts.align(16);
		lr.units_offset = opts._output.position();
		opts.write(units_blob);

		const u32 end = opts._output.position();
		opts._output.seek(0);
		write_header(opts, lr);
		opts._output.seek(end);
		return 0;
	}

} // namespace level_resource_internal

} // namespace crown
#endif // if CROWN_CAN_COMPILE
