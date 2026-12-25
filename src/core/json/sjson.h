/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "core/guid.h"
#include "core/json/types.h"
#include "core/math/types.h"
#include "core/strings/types.h"

namespace crown
{
///
typedef void (*SJsonError)(const char *msg, void *user_data);

#define RETURN_IF_ERROR(sjson_func) \
	sjson_func;                     \
	do {                            \
		if (sjson::has_error())     \
			return -1;              \
	} while (0)

/// Functions to parse SJSON-encoded data.
///
/// @ingroup JSON
namespace sjson
{
	/// Sets @a callback as error handler. Pass NULL to restore the default handler.
	void set_error_callback(SJsonError callback, void *user_data);

	/// Returns the error handler and user data for this thread.
	void get_error_callback(SJsonError &callback, void *&user_data);

	/// Clears the error flag on this thread.
	void clear_error();

	/// Returns whether a parse error occurred on this thread.
	bool has_error();

	/// Returns the data type of the SJSON string @a json.
	JsonValueType::Enum type(const char *json);

	/// Returns the SJSON number @a json as int.
	s32 parse_int(const char *json);

	/// Returns the SJSON number @a json as u32.
	u32 parse_uint32(const char *json);

	/// Returns the SJSON number @a json as u64.
	u64 parse_uint64(const char *json);

	/// Returns the SJSON number @a json as f32.
	f32 parse_float(const char *json);

	/// Returns the SJSON boolean @a json as bool.
	bool parse_bool(const char *json);

	/// Parses the SJSON string @a json and puts it into @a str.
	void parse_string(DynamicString &str, const char *json);

	/// Decodes a quoted string in [@a json, @a end) into a null-terminated string
	/// starting at @a json. Returns false if the string is invalid or incomplete.
	bool parse_string_in_place(char *json, const char *end);

	/// Parses the SJSON array @a json and puts it into @a arr as pointers to
	/// the corresponding items into the original @a json string.
	void parse_array(JsonArray &arr, const char *json);

	/// Parses the SJSON object @a json and puts it into @a obj as map from
	/// key to pointer to the corresponding value into the original string @a json.
	void parse_object(JsonObject &obj, const char *json);

	/// Parses the SJSON-encoded @a json.
	void parse(JsonObject &obj, const char *json);

	/// Parses the SJSON-encoded @a json.
	void parse(JsonObject &obj, Buffer &json);

} // namespace sjson

namespace sjson
{
	/// Returns the array @a json as Vector2.
	/// @note Vector2 = [x, y]
	Vector2 parse_vector2(const char *json);

	/// Returns the array @a json as Vector3.
	/// @note Vector3 = [x, y, z]
	Vector3 parse_vector3(const char *json);

	/// Returns the array @a json as Vector4.
	/// @note Vector4 = [x, y, z, w]
	Vector4 parse_vector4(const char *json);

	/// Returns the array @a json as Quaternion.
	/// @note Quaternion = [x, y, z, w]
	Quaternion parse_quaternion(const char *json);

	/// Returns the array @a json as Matrix4x4.
	/// @note Matrix4x4 = [xx, xy, xz, xw, yx, yy, yz, yw, zx, zy, zz, zw, tx, ty, tz, tw]
	Matrix4x4 parse_matrix4x4(const char *json);

	/// Returns the string @a json as StringId32.
	StringId32 parse_string_id(const char *json);

	/// Returns the string @a json as StringId64.
	StringId64 parse_resource_name(const char *json);

	/// Returns the string @a json as Guid.
	Guid parse_guid(const char *json);

	/// Parses the SJSON verbatim string @a json and puts it into @a string.
	void parse_verbatim(DynamicString &str, const char *json);

} // namespace sjson

} // namespace crown
