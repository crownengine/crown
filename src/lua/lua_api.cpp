/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "core/containers/hash_set.inl"
#include "core/containers/array.inl"
#include "core/guid.h"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/math/color4.inl"
#include "core/math/constants.h"
#include "core/math/frustum.inl"
#include "core/math/intersection.h"
#include "core/math/math.inl"
#include "core/math/matrix4x4.inl"
#include "core/math/obb.inl"
#include "core/math/plane3.inl"
#include "core/math/quaternion.inl"
#include "core/math/types.h"
#include "core/math/vector2.inl"
#include "core/math/vector3.inl"
#include "core/memory/memory.inl"
#include "core/memory/temp_allocator.inl"
#include "core/profiler.h"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string_id.inl"
#include "core/strings/string_stream.inl"
#include "device/console_server.h"
#include "device/device.h"
#include "core/network/http.h"
#include "device/input_device.h"
#include "device/input_manager.h"
#include "device/log.h"
#include "device/save_game.h"
#include "lua/lua_environment.h"
#include "lua/lua_stack.inl"
#include "resource/resource_id.inl"
#include "resource/resource_manager.h"
#include "resource/resource_package.h"
#include "world/animation_state_machine.h"
#include "world/debug_line.h"
#include "world/gui.h"
#include "world/material.h"
#include "world/physics_world.h"
#include "world/render_world.h"
#include "world/scene_graph.h"
#include "world/script_world.h"
#include "world/sound_world.h"
#include "world/unit_manager.h"
#include "world/world.h"
#include <float.h> // FLT_MAX
#include <math.h>  // HUGE_VAL

LOG_SYSTEM(LUA, "lua")

namespace crown
{
static int material_set_texture(lua_State *L)
{
	LuaStack stack(L);
	const StringId64 texture = stack.is_nil(3) ? StringId64() : stack.get_resource_name(3);
	stack.get_material(1)->set_texture(stack.get_string_id_32(2), texture);
	return 0;
}

static u32 get_u32(lua_State *L, int i)
{
	const f64 value = luaL_checknumber(L, i);
	luaL_argcheck(L, value >= 0.0 && value <= UINT32_MAX && value == (u32)value, i, "expected u32");
	return (u32)value;
}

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

static LightType::Enum name_to_light_type(const char *name)
{
	for (u32 i = 0; i < countof(s_light); ++i) {
		if (strcmp(s_light[i].name, name) == 0)
			return s_light[i].type;
	}

	return LightType::COUNT;
}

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

static LodFadeMode::Enum name_to_lod_fade_mode(const char *name)
{
	for (u32 i = 0; i < countof(s_lod_fade_mode); ++i) {
		if (strcmp(s_lod_fade_mode[i].name, name) == 0)
			return s_lod_fade_mode[i].type;
	}

	return LodFadeMode::COUNT;
}

struct ProjectionInfo
{
	const char *name;
	ProjectionType::Enum type;
};

static const ProjectionInfo s_projection[] =
{
	{ "orthographic", ProjectionType::ORTHOGRAPHIC },
	{ "perspective",  ProjectionType::PERSPECTIVE  }
};
CE_STATIC_ASSERT(countof(s_projection) == ProjectionType::COUNT);

static ProjectionType::Enum name_to_projection_type(const char *name)
{
	for (u32 i = 0; i < countof(s_projection); ++i) {
		if (strcmp(s_projection[i].name, name) == 0)
			return s_projection[i].type;
	}

	return ProjectionType::COUNT;
}

struct MouseCursorInfo
{
	const char *name;
	MouseCursor::Enum type;
};

static const MouseCursorInfo s_cursor[] =
{
	{ "arrow",               MouseCursor::ARROW               },
	{ "hand",                MouseCursor::HAND                },
	{ "text_input",          MouseCursor::TEXT_INPUT          },
	{ "corner_top_left",     MouseCursor::CORNER_TOP_LEFT     },
	{ "corner_top_right",    MouseCursor::CORNER_TOP_RIGHT    },
	{ "corner_bottom_left",  MouseCursor::CORNER_BOTTOM_LEFT  },
	{ "corner_bottom_right", MouseCursor::CORNER_BOTTOM_RIGHT },
	{ "size_horizontal",     MouseCursor::SIZE_HORIZONTAL     },
	{ "size_vertical",       MouseCursor::SIZE_VERTICAL       },
	{ "wait",                MouseCursor::WAIT                }
};
CE_STATIC_ASSERT(countof(s_cursor) == MouseCursor::COUNT);

static MouseCursor::Enum name_to_mouse_cursor(const char *name)
{
	for (u32 i = 0; i < countof(s_cursor); ++i) {
		if (strcmp(s_cursor[i].name, name) == 0)
			return s_cursor[i].type;
	}

	return MouseCursor::COUNT;
}

struct CursorModeInfo
{
	const char *name;
	CursorMode::Enum type;
};

static const CursorModeInfo s_mode[] =
{
	{ "normal", CursorMode::NORMAL },
	{ "disabled", CursorMode::DISABLED }
};
CE_STATIC_ASSERT(countof(s_mode) == CursorMode::COUNT);

static CursorMode::Enum name_to_cursor_mode(const char *name)
{
	for (u32 i = 0; i < countof(s_mode); ++i) {
		if (strcmp(s_mode[i].name, name) == 0)
			return s_mode[i].type;
	}

	return CursorMode::COUNT;
}

struct TimestepPolicyInfo
{
	StringId32 name;
	TimestepPolicy::Enum type;
};

static const TimestepPolicyInfo s_timestep_policy[] =
{
	{ STRING_ID_32("variable", UINT32_C(0xd638145a)), TimestepPolicy::VARIABLE },
	{ STRING_ID_32("smoothed", UINT32_C(0x460246ef)), TimestepPolicy::SMOOTHED },
};
CE_STATIC_ASSERT(countof(s_timestep_policy) == TimestepPolicy::COUNT);

struct TonemapInfo
{
	const char *name;
	TonemapType::Enum type;
};

static const TonemapInfo s_tonemap[] =
{
	{ "gamma",    TonemapType::GAMMA    },
	{ "reinhard", TonemapType::REINHARD },
	{ "filmic",   TonemapType::FILMIC   },
	{ "aces",     TonemapType::ACES     }
};
CE_STATIC_ASSERT(countof(s_tonemap) == TonemapType::COUNT);

static TonemapType::Enum name_to_tonemap_type(const char *name)
{
	for (u32 i = 0; i < countof(s_tonemap); ++i) {
		if (strcmp(s_tonemap[i].name, name) == 0)
			return s_tonemap[i].type;
	}

	return TonemapType::COUNT;
}

static TimestepPolicy::Enum name_to_timestep_policy(const StringId32 name)
{
	for (u32 i = 0; i < countof(s_timestep_policy); ++i) {
		if (s_timestep_policy[i].name == name)
			return s_timestep_policy[i].type;
	}

	return TimestepPolicy::COUNT;
}

static int vector3box_store(lua_State *L)
{
	LuaStack stack(L);

	Vector3 &v = stack.get_vector3box(1);

	if (stack.num_args() == 2)
		v = stack.get_vector3(2);
	else
		v = { stack.get_float(2), stack.get_float(3), stack.get_float(4) };

	return 0;
}

static int vector3box_unbox(lua_State *L)
{
	LuaStack stack(L, +1);
	stack.push_vector3(stack.get_vector3box(1));
	return 1;
}

static int matrix4x4box_store(lua_State *L)
{
	LuaStack stack(L);
	stack.get_matrix4x4box(1) = stack.get_matrix4x4(2);
	return 0;
}

static int matrix4x4box_unbox(lua_State *L)
{
	LuaStack stack(L, +1);
	stack.push_matrix4x4(stack.get_matrix4x4box(1));
	return 1;
}

static int quaternion_to_string(lua_State *L)
{
	LuaStack stack(L, +1);
	char buf[256];
	stack.push_string(to_string(buf, sizeof(buf), stack.get_quaternion(1)));
	return 1;
}

static int quaternionbox_store(lua_State *L)
{
	LuaStack stack(L);

	Quaternion &q = stack.get_quaternionbox(1);

	if (stack.num_args() == 2)
		q = stack.get_quaternion(2);
	else
		q = { stack.get_float(2), stack.get_float(3), stack.get_float(4), stack.get_float(5) };

	return 0;
}

static int quaternionbox_unbox(lua_State *L)
{
	LuaStack stack(L, +1);

	const Quaternion &q = stack.get_quaternionbox(1);

	stack.push_quaternion(q);
	return 1;
}

static int input_device_name(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_string(dev.name());
	return 1;
}

static int input_device_connected(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_bool(dev.connected());
	return 1;
}

static int input_device_num_buttons(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_int(dev.num_buttons());
	return 1;
}

static int input_device_num_axes(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_int(dev.num_axes());
	return 1;
}

static int input_device_pressed(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_bool(dev.pressed(stack.get_int(1)));
	return 1;
}

static int input_device_released(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_bool(dev.released(stack.get_int(1)));
	return 1;
}

static int input_device_any_pressed(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	const u8 button = dev.any_pressed();
	if (button != UINT8_MAX)
		stack.push_int(button);
	else
		stack.push_nil();
	return 1;
}

static int input_device_any_released(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	const u8 button = dev.any_released();
	if (button != UINT8_MAX)
		stack.push_int(button);
	else
		stack.push_nil();
	return 1;
}

static int input_device_button(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_float(dev.button(stack.get_int(1)));
	return 1;
}

static int input_device_axis(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	stack.push_vector3(dev.axis(stack.get_int(1)));
	return 1;
}

static int input_device_button_name(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	const char *name = dev.button_name(stack.get_int(1));

	if (name != NULL)
		stack.push_string(name);
	else
		stack.push_nil();

	return 1;
}

static int input_device_axis_name(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	const char *name = dev.axis_name(stack.get_int(1));

	if (name != NULL)
		stack.push_string(name);
	else
		stack.push_nil();

	return 1;
}

static int input_device_button_id(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	const u8 id = dev.button_id(stack.get_string_id_32(1));

	if (id != UINT8_MAX)
		stack.push_int(id);
	else
		stack.push_nil();

	return 1;
}

static int input_device_axis_id(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +1);
	const u8 id = dev.axis_id(stack.get_string_id_32(1));

	if (id != UINT8_MAX)
		stack.push_int(id);
	else
		stack.push_nil();

	return 1;
}

static int input_device_deadzone(lua_State *L, const InputDevice &dev)
{
	LuaStack stack(L, +2);
	int axis_id = stack.get_int(1);
	DeadzoneMode::Enum mode;
	f32 size = dev.deadzone(axis_id, &mode);

	if (mode != DeadzoneMode::COUNT) {
		stack.push_int(mode);
		stack.push_float(size);
	} else {
		stack.push_nil();
		stack.push_nil();
	}

	return 2;
}

static int input_device_set_deadzone(lua_State *L, InputDevice &dev)
{
	LuaStack stack(L);
	int axis_id = stack.get_int(1);
	DeadzoneMode::Enum mode = (DeadzoneMode::Enum)stack.get_int(2);
	f32 size = stack.get_float(3);
	dev.set_deadzone(axis_id, mode, size);
	return 0;
}

static void lua_dump_table(lua_State *L, int i, StringStream &json)
{
	LuaStack stack(L);

	bool comma = false;
	int array_index = 1;

	json << "{";

	stack.push_nil();
	while (stack.next(i) != 0) {
		if (comma)
			json << ",";
		comma = true;

		json << "\"";
		if (lua_type(L, -2) == LUA_TSTRING)
			json << stack.get_string(-2);
		else
			json << array_index++;
		json << "\":";

		if (stack.is_nil(i + 2)) {
			json << "null";
		} else if (stack.is_bool(i + 2)) {
			const bool b = stack.get_bool(i + 2);
			json << (b ? "true" : "false");
		} else if (lua_type(L, i + 2) == LUA_TNUMBER) {
			json << stack.get_float(i + 2);
		} else if (lua_type(L, i + 2) == LUA_TSTRING) {
			const char *str = stack.get_string(i + 2);
			json << "\"";
			for (; *str; ++str) {
				if (*str == '"' || *str == '\\')
					json << '\\';
				json << *str;
			}
			json << "\"";
		} else if (stack.is_vector3(i + 2)) {
			const Vector3 v = stack.get_vector3(i + 2);
			json << "[";
			json << v.x << ",";
			json << v.y << ",";
			json << v.z;
			json << "]";
		} else if (stack.is_quaternion(i + 2)) {
			const Quaternion q = stack.get_quaternion(i + 2);
			json << "[";
			json << q.x << ",";
			json << q.y << ",";
			json << q.z << ",";
			json << q.w;
			json << "]";
		} else if (stack.is_matrix4x4(i + 2)) {
			const Matrix4x4 m = stack.get_matrix4x4(i + 2);
			json << "[";
			json << m.x.x << ",";
			json << m.x.y << ",";
			json << m.x.z << ",";
			json << m.x.w << ",";

			json << m.y.x << ",";
			json << m.y.y << ",";
			json << m.y.z << ",";
			json << m.y.w << ",";

			json << m.z.x << ",";
			json << m.z.y << ",";
			json << m.z.z << ",";
			json << m.z.w << ",";

			json << m.t.x << ",";
			json << m.t.y << ",";
			json << m.t.z << ",";
			json << m.t.w;
			json << "]";
		} else if (stack.is_table(i + 2)) {
			lua_dump_table(L, i + 2, json);
		} else {
			LUA_ASSERT(false, stack, "Unsupported key value");
		}

		stack.pop(1);
	}

	json << "}";
}

static int lua_abs_index(lua_State *L, int i)
{
	return i > 0 || i <= LUA_REGISTRYINDEX
		? i
		: lua_gettop(L) + i + 1
		;
}

static void lua_save_data_write_indent(StringStream &sjson, u32 depth)
{
	for (u32 ii = 0; ii < depth; ++ii)
		sjson << "\t";
}

static bool lua_save_data_is_reserved_type(const char *type)
{
	return strcmp(type, "table") == 0
		|| strcmp(type, "vector3") == 0
		|| strcmp(type, "vector3box") == 0
		|| strcmp(type, "matrix4x4") == 0
		|| strcmp(type, "matrix4x4box") == 0
		;
}

static void lua_save_data_write_string(StringStream &sjson, const char *str, u32 len)
{
	CE_ENSURE(str != NULL);

	sjson << "\"";
	for (u32 ii = 0; ii < len; ++ii) {
		const char ch = str[ii];
		switch (ch) {
		case '"':  sjson << "\\\""; break;
		case '\\': sjson << "\\\\"; break;
		case '\b': sjson << "\\b";  break;
		case '\f': sjson << "\\f";  break;
		case '\n': sjson << "\\n";  break;
		case '\r': sjson << "\\r";  break;
		case '\t': sjson << "\\t";  break;
		default:
			sjson << ch;
			break;
		}
	}
	sjson << "\"";
}

static void lua_save_data_write_string(StringStream &sjson, lua_State *L, int i)
{
	size_t len = 0;
	const char *str = lua_tolstring(L, i, &len);
	lua_save_data_write_string(sjson, str, (u32)len);
}

static void lua_save_data_write_key(StringStream &sjson, lua_State *L, int i)
{
	if (lua_type(L, i) != LUA_TSTRING)
		luaL_error(L, "Unsupported save data key type");

	size_t len = 0;
	const char *str = lua_tolstring(L, i, &len);
	CE_ENSURE(str != NULL);
	lua_save_data_write_string(sjson, str, (u32)len);
}

static void lua_save_data_write_vector3(StringStream &sjson, const char *type, const Vector3 &v)
{
	sjson << "{ type = \"" << type << "\" data = [ ";
	sjson << v.x << " " << v.y << " " << v.z;
	sjson << " ] }";
}

static void lua_save_data_write_matrix4x4(StringStream &sjson, const char *type, const Matrix4x4 &m)
{
	sjson << "{ type = \"" << type << "\" data = [ ";
	sjson << m.x.x << " " << m.x.y << " " << m.x.z << " " << m.x.w << " ";
	sjson << m.y.x << " " << m.y.y << " " << m.y.z << " " << m.y.w << " ";
	sjson << m.z.x << " " << m.z.y << " " << m.z.z << " " << m.z.w << " ";
	sjson << m.t.x << " " << m.t.y << " " << m.t.z << " " << m.t.w;
	sjson << " ] }";
}

static bool lua_save_data_table_collides_with_typed_object(lua_State *L, int i)
{
	i = lua_abs_index(L, i);

	u32 count = 0;
	bool has_type = false;
	bool has_data = false;

	lua_pushnil(L);
	while (lua_next(L, i) != 0) {
		++count;
		if (lua_type(L, -2) == LUA_TSTRING) {
			const char *key = lua_tostring(L, -2);
			has_type = has_type || strcmp(key, "type") == 0;
			has_data = has_data || strcmp(key, "data") == 0;
		}
		lua_pop(L, 1);
	}

	if (count != 2 || !has_type || !has_data)
		return false;

	lua_getfield(L, i, "type");
	const bool collides = lua_type(L, -1) == LUA_TSTRING
		&& lua_save_data_is_reserved_type(lua_tostring(L, -1))
		;
	lua_pop(L, 1);
	return collides;
}

static void lua_save_data_write_value(lua_State *L, int i, StringStream &sjson, u32 depth);

static void lua_save_data_write_table(lua_State *L, int i, StringStream &sjson, u32 depth, bool root, bool force_regular)
{
	i = lua_abs_index(L, i);
	const u32 child_depth = root ? depth : depth + 1;

	if (!force_regular && lua_save_data_table_collides_with_typed_object(L, i)) {
		if (!root)
			sjson << "{\n";

		lua_save_data_write_indent(sjson, child_depth);
		sjson << "type = \"table\"\n";
		lua_save_data_write_indent(sjson, child_depth);
		sjson << "data = ";
		lua_save_data_write_table(L, i, sjson, child_depth, false, true);

		sjson << "\n";
		if (!root) {
			lua_save_data_write_indent(sjson, depth);
			sjson << "}";
		}
		return;
	}

	if (!root)
		sjson << "{\n";

	lua_pushnil(L);
	while (lua_next(L, i) != 0) {
		lua_save_data_write_indent(sjson, child_depth);
		lua_save_data_write_key(sjson, L, -2);
		sjson << " = ";
		lua_save_data_write_value(L, -1, sjson, child_depth);
		sjson << "\n";
		lua_pop(L, 1);
	}

	if (!root) {
		lua_save_data_write_indent(sjson, depth);
		sjson << "}";
	}
}

static void lua_save_data_write_value(lua_State *L, int i, StringStream &sjson, u32 depth)
{
	LuaStack stack(L);
	const int type = lua_type(L, i);

	if (type == LUA_TBOOLEAN) {
		sjson << (stack.get_bool(i) ? "true" : "false");
	} else if (type == LUA_TNUMBER) {
		sjson << (f64)lua_tonumber(L, i);
	} else if (type == LUA_TSTRING) {
		lua_save_data_write_string(sjson, L, i);
	} else if (type == LUA_TLIGHTUSERDATA && stack.is_vector3(i)) {
		lua_save_data_write_vector3(sjson, "vector3", stack.get_vector3(i));
	} else if (type == LUA_TLIGHTUSERDATA && stack.is_matrix4x4(i)) {
		lua_save_data_write_matrix4x4(sjson, "matrix4x4", stack.get_matrix4x4(i));
	} else if (stack.has_metatable(i, "Vector3Box")) {
		lua_save_data_write_vector3(sjson, "vector3box", stack.get_vector3box(i));
	} else if (stack.has_metatable(i, "Matrix4x4Box")) {
		lua_save_data_write_matrix4x4(sjson, "matrix4x4box", stack.get_matrix4x4box(i));
	} else if (type == LUA_TTABLE) {
		lua_save_data_write_table(L, i, sjson, depth, false, false);
	} else {
		luaL_error(L, "Unsupported save data value type");
	}
}

static void lua_save_data_write_root_table(lua_State *L, int i, StringStream &sjson)
{
	lua_save_data_write_table(L, i, sjson, 0, true, false);
}

static bool lua_save_data_push_sjson_value(lua_State *L, const char *value, bool &error);
static bool lua_save_data_push_sjson_object(lua_State *L, const char *value, bool &error, bool force_regular);

static bool lua_save_data_push_sjson_array(lua_State *L, const char *value, bool &error)
{
	const int top = lua_gettop(L);
	LuaStack stack(L, INT_MAX);
	TempAllocator1024 ta;
	JsonArray arr(ta);
	sjson::parse_array(arr, value);
	if (error) {
		lua_settop(L, top);
		return false;
	}

	stack.push_table(array::size(arr));
	for (u32 ii = 0; ii < array::size(arr); ++ii) {
		stack.push_key_begin(ii + 1);
		if (!lua_save_data_push_sjson_value(L, arr[ii], error)) {
			lua_settop(L, top);
			return false;
		}
		stack.push_key_end();
	}

	return true;
}

static bool lua_save_data_parse_typed_object(DynamicString &type, const JsonObject &obj, bool &error)
{
	if (json_object::size(obj) != 2
		|| !json_object::has(obj, "type")
		|| !json_object::has(obj, "data")
		|| sjson::type(obj["type"]) != JsonValueType::STRING
		) {
		return false;
	}

	sjson::parse_string(type, obj["type"]);
	if (error)
		return false;

	return lua_save_data_is_reserved_type(type.c_str());
}

static bool lua_save_data_push_sjson_object(lua_State *L, const char *value, bool &error, bool force_regular)
{
	const int top = lua_gettop(L);
	LuaStack stack(L, INT_MAX);
	TempAllocator4096 ta;
	JsonObject obj(ta);
	sjson::parse(obj, value);
	if (error) {
		lua_settop(L, top);
		return false;
	}

	if (!force_regular) {
		DynamicString type(ta);
		if (lua_save_data_parse_typed_object(type, obj, error)) {
			if (type == "table") {
				if (!lua_save_data_push_sjson_object(L, obj["data"], error, true)) {
					lua_settop(L, top);
					return false;
				}
				return true;
			}

			JsonArray arr(ta);
			sjson::parse_array(arr, obj["data"]);
			if (error) {
				lua_settop(L, top);
				return false;
			}

			if (type == "vector3" || type == "vector3box") {
				if (array::size(arr) != 3) {
					error = true;
					lua_settop(L, top);
					return false;
				}

				Vector3 v = sjson::parse_vector3(obj["data"]);
				if (error) {
					lua_settop(L, top);
					return false;
				}

				if (type == "vector3")
					stack.push_vector3(v);
				else
					stack.push_vector3box(v);
				return true;
			} else if (type == "matrix4x4" || type == "matrix4x4box") {
				if (array::size(arr) != 16) {
					error = true;
					lua_settop(L, top);
					return false;
				}

				Matrix4x4 m = sjson::parse_matrix4x4(obj["data"]);
				if (error) {
					lua_settop(L, top);
					return false;
				}

				if (type == "matrix4x4")
					stack.push_matrix4x4(m);
				else
					stack.push_matrix4x4box(m);
				return true;
			}
		}
		if (error) {
			lua_settop(L, top);
			return false;
		}
	}

	stack.push_table(0, json_object::size(obj));
	auto cur = json_object::begin(obj);
	auto end = json_object::end(obj);
	for (; cur != end; ++cur) {
		JSON_OBJECT_SKIP_HOLE(obj, cur);

		lua_pushlstring(L, cur->first.data(), cur->first.length());
		if (!lua_save_data_push_sjson_value(L, cur->second, error)) {
			lua_settop(L, top);
			return false;
		}
		lua_settable(L, -3);
	}

	return true;
}

static bool lua_save_data_push_sjson_value(lua_State *L, const char *value, bool &error)
{
	const int top = lua_gettop(L);
	LuaStack stack(L, INT_MAX);

	switch (sjson::type(value)) {
	case JsonValueType::NIL:
		stack.push_nil();
		break;

	case JsonValueType::BOOL: {
		const bool val = sjson::parse_bool(value);
		if (error) {
			lua_settop(L, top);
			return false;
		}
		stack.push_bool(val);
		return true;
	}

	case JsonValueType::NUMBER: {
		const f32 val = sjson::parse_float(value);
		if (error) {
			lua_settop(L, top);
			return false;
		}
		stack.push_float(val);
		return true;
	}

	case JsonValueType::STRING: {
		TempAllocator1024 ta;
		DynamicString str(ta);
		sjson::parse_string(str, value);
		if (error) {
			lua_settop(L, top);
			return false;
		}
		stack.push_lstring(str.c_str(), str.length());
		break;
	}

	case JsonValueType::ARRAY:
		if (!lua_save_data_push_sjson_array(L, value, error)) {
			lua_settop(L, top);
			return false;
		}
		return true;

	case JsonValueType::OBJECT:
		if (!lua_save_data_push_sjson_object(L, value, error, false)) {
			lua_settop(L, top);
			return false;
		}
		return true;

	default:
		stack.push_nil();
		break;
	}

	if (error) {
		lua_settop(L, top);
		return false;
	}
	return true;
}

static bool lua_save_data_push_table(lua_State *L, const void *data)
{
	const int top = lua_gettop(L);
	CE_ENSURE(data != NULL);
	if (data == NULL)
		return false;

	bool parse_error = false;
	sjson::set_error_callback([](const char *msg, void *user_data) {
			CE_UNUSED(msg);
			*(bool *)user_data = true;
		}
		, &parse_error
		);

	const bool parsed = lua_save_data_push_sjson_object(L, (const char *)data, parse_error, false);
	sjson::set_error_callback(NULL, NULL);

	if (!parsed || parse_error) {
		lua_settop(L, top);
		return false;
	}

	return true;
}

void load_api(LuaEnvironment &env)
{
	// code-format off
	env.add_module_function("Math", "ray_plane_intersection", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Plane3 p = plane3::from_point_and_normal(stack.get_vector3(3)
				, stack.get_vector3(4)
				);
			const f32 t = ray_plane_intersection(stack.get_vector3(1)
				, stack.get_vector3(2)
				, p
				);
			stack.push_float(t);
			return 1;
		});
	env.add_module_function("Math", "ray_disc_intersection", [](lua_State *L) {
			LuaStack stack(L, +1);
			const f32 t = ray_disc_intersection(stack.get_vector3(1)
				, stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_float(4)
				, stack.get_vector3(5)
				);
			stack.push_float(t);
			return 1;
		});
	env.add_module_function("Math", "ray_sphere_intersection", [](lua_State *L) {
			LuaStack stack(L, +1);
			Sphere s;
			s.c = stack.get_vector3(3);
			s.r = stack.get_float(4);
			const f32 t = ray_sphere_intersection(stack.get_vector3(1)
				, stack.get_vector3(2)
				, s
				);
			stack.push_float(t);
			return 1;
		});
	env.add_module_function("Math", "ray_obb_intersection", [](lua_State *L) {
			LuaStack stack(L, +1);
			const f32 t = ray_obb_intersection(stack.get_vector3(1)
				, stack.get_vector3(2)
				, stack.get_matrix4x4(3)
				, stack.get_vector3(4)
				);
			stack.push_float(t);
			return 1;
		});
	env.add_module_function("Math", "ray_triangle_intersection", [](lua_State *L) {
			LuaStack stack(L, +1);
			const f32 t = ray_triangle_intersection(stack.get_vector3(1)
				, stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_vector3(4)
				, stack.get_vector3(5)
				);
			stack.push_float(t);
			return 1;
		});
	env.add_module_function("Math", "obb_intersects_frustum", [](lua_State *L) {
			LuaStack stack(L, +1);

			u32 param_i = 1;

			OBB obb;
			obb.tm = stack.get_matrix4x4(param_i++);
			obb.half_extents = stack.get_vector3(param_i++);

			Frustum f;
			for (u32 ii = 0; ii < countof(f.planes); ++ii) {
				f.planes[ii].n = stack.get_vector3(param_i++);
				f.planes[ii].d = stack.get_float(param_i++);
			}

			stack.push_bool(obb_intersects_frustum(obb, f));
			return 1;
		});

	env.add_module_function("Math", "obb_vertices", [](lua_State *L) {
			LuaStack stack(L, +8);
			Matrix4x4 tm = stack.get_matrix4x4(1);
			Vector3 half_extents = stack.get_vector3(2);

			Vector3 vertices[8];
			obb::to_vertices(vertices, { tm, half_extents });

			for (u32 ii = 0; ii < 8; ++ii)
				stack.push_vector3(vertices[ii]);

			return 8;
		});
	env.add_module_function("Math", "obb_merge", [](lua_State *L) {
			LuaStack stack(L, +2);
			OBB a = { stack.get_matrix4x4(1), stack.get_vector3(2) };
			OBB b = { stack.get_matrix4x4(3), stack.get_vector3(4) };
			a = obb::merge(a, b);

			int num = stack.num_args();
			for (int i = 4; i < num; i += 2) {
				b = { stack.get_matrix4x4(i + 1), stack.get_vector3(i + 2) };
				a = obb::merge(a, b);
			}

			stack.push_matrix4x4(a.tm);
			stack.push_vector3(a.half_extents);
			return 2;
		});

	env.add_module_function("Vector3", "x", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_vector3(1).x);
			return 1;
		});
	env.add_module_function("Vector3", "y", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_vector3(1).y);
			return 1;
		});
	env.add_module_function("Vector3", "z", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_vector3(1).z);
			return 1;
		});
	env.add_module_function("Vector3", "set_x", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_vector3(1).x = stack.get_float(2);
			return 0;
		});
	env.add_module_function("Vector3", "set_y", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_vector3(1).y = stack.get_float(2);
			return 0;
		});
	env.add_module_function("Vector3", "set_z", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_vector3(1).z = stack.get_float(2);
			return 0;
		});
	env.add_module_function("Vector3", "elements", [](lua_State *L) {
			LuaStack stack(L, +3);
			const Vector3 &a = stack.get_vector3(1);
			stack.push_float(a.x);
			stack.push_float(a.y);
			stack.push_float(a.z);
			return 3;
		});
	env.add_module_function("Vector3", "add", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_vector3(1) + stack.get_vector3(2));
			return 1;
		});
	env.add_module_function("Vector3", "subtract", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_vector3(1) - stack.get_vector3(2));
			return 1;
		});
	env.add_module_function("Vector3", "multiply", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_vector3(1) * stack.get_float(2));
			return 1;
		});
	env.add_module_function("Vector3", "dot", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(dot(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "cross", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(cross(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "equal", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_vector3(1) == stack.get_vector3(2));
			return 1;
		});
	env.add_module_function("Vector3", "length", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(length(stack.get_vector3(1)));
			return 1;
		});
	env.add_module_function("Vector3", "length_squared", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(length_squared(stack.get_vector3(1)));
			return 1;
		});
	env.add_module_function("Vector3", "set_length", [](lua_State *L) {
			LuaStack stack(L);
			set_length(stack.get_vector3(1), stack.get_float(2));
			return 0;
		});
	env.add_module_function("Vector3", "normalize", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(normalize(stack.get_vector3(1)));
			return 1;
		});
	env.add_module_function("Vector3", "distance", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(distance(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "distance_squared", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(distance_squared(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(angle(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "max", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(max(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "min", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(min(stack.get_vector3(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Vector3", "lerp", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(lerp(stack.get_vector3(1), stack.get_vector3(2), stack.get_float(3)));
			return 1;
		});
	env.add_module_function("Vector3", "forward", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_FORWARD);
			return 1;
		});
	env.add_module_function("Vector3", "backward", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_BACKWARD);
			return 1;
		});
	env.add_module_function("Vector3", "left", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_LEFT);
			return 1;
		});
	env.add_module_function("Vector3", "right", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_RIGHT);
			return 1;
		});
	env.add_module_function("Vector3", "up", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_UP);
			return 1;
		});
	env.add_module_function("Vector3", "down", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_DOWN);
			return 1;
		});
	env.add_module_function("Vector3", "zero", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(VECTOR3_ZERO);
			return 1;
		});
	env.add_module_function("Vector3", "to_string", [](lua_State *L) {
			LuaStack stack(L, +1);
			char buf[256];
			stack.push_string(to_string(buf, sizeof(buf), stack.get_vector3(1)));
			return 1;
		});
	env.add_module_metafunction("Vector3", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);
			Vector3 v;
			v.x = stack.get_float(1 + 1);
			v.y = stack.get_float(2 + 1);
			v.z = stack.get_float(3 + 1);
			stack.push_vector3(v);
			return 1;
		});

	env.add_module_metafunction("Vector2", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);
			Vector2 v;
			v.x = stack.get_float(1 + 1);
			v.y = stack.get_float(2 + 1);
			stack.push_vector2(v);
			return 1;
		});

	env.add_module_function("Vector3Box", "store", vector3box_store);
	env.add_module_function("Vector3Box", "unbox", vector3box_unbox);
	env.add_module_metafunction("Vector3Box", "store",      vector3box_store);
	env.add_module_metafunction("Vector3Box", "unbox",      vector3box_unbox);
	env.add_module_metafunction("Vector3Box", "__index",    NULL);
	env.add_module_metafunction("Vector3Box", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			Vector3 &v = stack.get_vector3box(1);
			stack.push_fstring("Vector3Box (%p)", &v);
			return 1;
		});
	env.add_module_metafunction("Vector3Box", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);

			if (stack.num_args() == 0 + 1) {
				stack.push_vector3box(VECTOR3_ZERO);
			} else if (stack.num_args() == 1 + 1) {
				stack.push_vector3box(stack.get_vector3(1 + 1));
			} else {
				Vector3 v;
				v.x = stack.get_float(1 + 1);
				v.y = stack.get_float(2 + 1);
				v.z = stack.get_float(3 + 1);
				stack.push_vector3box(v);
			}

			return 1;
		});

	env.add_module_function("Matrix4x4", "from_quaternion", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(from_quaternion_translation(stack.get_quaternion(1), VECTOR3_ZERO));
			return 1;
		});
	env.add_module_function("Matrix4x4", "from_translation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(from_translation(stack.get_vector3(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "from_quaternion_translation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(from_quaternion_translation(stack.get_quaternion(1), stack.get_vector3(2)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "from_axes", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(from_axes(stack.get_vector3(1), stack.get_vector3(2), stack.get_vector3(3), stack.get_vector3(4)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "copy", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_matrix4x4(1));
			return 1;
		});
	env.add_module_function("Matrix4x4", "add", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_matrix4x4(1) + stack.get_matrix4x4(2));
			return 1;
		});
	env.add_module_function("Matrix4x4", "subtract", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_matrix4x4(1) - stack.get_matrix4x4(2));
			return 1;
		});
	env.add_module_function("Matrix4x4", "multiply", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_matrix4x4(1) * stack.get_matrix4x4(2));
			return 1;
		});
	env.add_module_function("Matrix4x4", "equal", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_matrix4x4(1) == stack.get_matrix4x4(2));
			return 1;
		});
	env.add_module_function("Matrix4x4", "transpose", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(transpose(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "invert", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(invert(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "x", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(x(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "y", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(y(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "z", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(z(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "set_x", [](lua_State *L) {
			LuaStack stack(L);
			set_x(stack.get_matrix4x4(1), stack.get_vector3(2));
			return 0;
		});
	env.add_module_function("Matrix4x4", "set_y", [](lua_State *L) {
			LuaStack stack(L);
			set_y(stack.get_matrix4x4(1), stack.get_vector3(2));
			return 0;
		});
	env.add_module_function("Matrix4x4", "set_z", [](lua_State *L) {
			LuaStack stack(L);
			set_z(stack.get_matrix4x4(1), stack.get_vector3(2));
			return 0;
		});
	env.add_module_function("Matrix4x4", "translation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(translation(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "set_translation", [](lua_State *L) {
			LuaStack stack(L);
			set_translation(stack.get_matrix4x4(1), stack.get_vector3(2));
			return 0;
		});
	env.add_module_function("Matrix4x4", "rotation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(rotation(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "set_rotation", [](lua_State *L) {
			LuaStack stack(L);
			set_rotation(stack.get_matrix4x4(1), stack.get_quaternion(2));
			return 0;
		});
	env.add_module_function("Matrix4x4", "scale", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(scale(stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_function("Matrix4x4", "set_scale", [](lua_State *L) {
			LuaStack stack(L);
			set_scale(stack.get_matrix4x4(1), stack.get_vector3(2));
			return 0;
		});
	env.add_module_function("Matrix4x4", "identity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(MATRIX4X4_IDENTITY);
			return 1;
		});
	env.add_module_function("Matrix4x4", "transform", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_vector3(2) * stack.get_matrix4x4(1));
			return 1;
		});
	env.add_module_function("Matrix4x4", "to_string", [](lua_State *L) {
			LuaStack stack(L, +1);
			char buf[1024];
			stack.push_string(to_string(buf, sizeof(buf), stack.get_matrix4x4(1)));
			return 1;
		});
	env.add_module_metafunction("Matrix4x4", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);
			Matrix4x4 m;
			m.x.x = stack.get_float(1 + 1);
			m.x.y = stack.get_float(2 + 1);
			m.x.z = stack.get_float(3 + 1);
			m.x.w = stack.get_float(4 + 1);
			m.y.x = stack.get_float(5 + 1);
			m.y.y = stack.get_float(6 + 1);
			m.y.z = stack.get_float(7 + 1);
			m.y.w = stack.get_float(8 + 1);
			m.z.x = stack.get_float(9 + 1);
			m.z.y = stack.get_float(10 + 1);
			m.z.z = stack.get_float(11 + 1);
			m.z.w = stack.get_float(12 + 1);
			m.t.x = stack.get_float(13 + 1);
			m.t.y = stack.get_float(14 + 1);
			m.t.z = stack.get_float(15 + 1);
			m.t.w = stack.get_float(16 + 1);
			stack.push_matrix4x4(m);
			return 1;
		});

	env.add_module_function("Matrix4x4Box", "store", matrix4x4box_store);
	env.add_module_function("Matrix4x4Box", "unbox", matrix4x4box_unbox);
	env.add_module_metafunction("Matrix4x4Box", "store",      matrix4x4box_store);
	env.add_module_metafunction("Matrix4x4Box", "unbox",      matrix4x4box_unbox);
	env.add_module_metafunction("Matrix4x4Box", "__index",    NULL);
	env.add_module_metafunction("Matrix4x4Box", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			Matrix4x4 &m = stack.get_matrix4x4box(1);
			stack.push_fstring("Matrix4x4Box (%p)", &m);
			return 1;
		});
	env.add_module_metafunction("Matrix4x4Box", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);

			if (stack.num_args() == 0 + 1)
				stack.push_matrix4x4box(MATRIX4X4_IDENTITY);
			else
				stack.push_matrix4x4box(stack.get_matrix4x4(1 + 1));

			return 1;
		});

	env.add_module_function("Quaternion", "from_axis_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(from_axis_angle(stack.get_vector3(1), stack.get_float(2)));
			return 1;
		});
	env.add_module_function("Quaternion", "from_elements", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion({ stack.get_float(1), stack.get_float(2), stack.get_float(3), stack.get_float(4) });
			return 1;
		});
	env.add_module_function("Quaternion", "negate", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(-stack.get_quaternion(1));
			return 1;
		});
	env.add_module_function("Quaternion", "identity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(QUATERNION_IDENTITY);
			return 1;
		});
	env.add_module_function("Quaternion", "multiply", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(stack.get_quaternion(1) * stack.get_quaternion(2));
			return 1;
		});
	env.add_module_function("Quaternion", "multiply_by_scalar", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(stack.get_quaternion(1) * stack.get_float(2));
			return 1;
		});
	env.add_module_function("Quaternion", "dot", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(dot(stack.get_quaternion(1), stack.get_quaternion(2)));
			return 1;
		});
	env.add_module_function("Quaternion", "length", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(length(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "normalize", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(normalize(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "conjugate", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(conjugate(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "inverse", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(inverse(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "power", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(power(stack.get_quaternion(1), stack.get_float(2)));
			return 1;
		});
	env.add_module_function("Quaternion", "elements", [](lua_State *L) {
			LuaStack stack(L, +4);
			const Quaternion &q = stack.get_quaternion(1);
			stack.push_float(q.x);
			stack.push_float(q.y);
			stack.push_float(q.z);
			stack.push_float(q.w);
			return 4;
		});
	env.add_module_function("Quaternion", "look", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Vector3 up = stack.num_args() == 2 ? stack.get_vector3(2) : VECTOR3_ZAXIS;
			stack.push_quaternion(look(stack.get_vector3(1), up));
			return 1;
		});
	env.add_module_function("Quaternion", "right", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(right(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "up", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(up(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "forward", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(forward(stack.get_quaternion(1)));
			return 1;
		});
	env.add_module_function("Quaternion", "lerp", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(lerp(stack.get_quaternion(1), stack.get_quaternion(2), stack.get_float(3)));
			return 1;
		});
	env.add_module_function("Quaternion", "to_string",          quaternion_to_string);
	env.add_module_metafunction("Quaternion", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(from_axis_angle(stack.get_vector3(1 + 1), stack.get_float(2 + 1)));
			return 1;
		});

	env.add_module_function("QuaternionBox", "store", quaternionbox_store);
	env.add_module_function("QuaternionBox", "unbox", quaternionbox_unbox);
	env.add_module_metafunction("QuaternionBox", "store",      quaternionbox_store);
	env.add_module_metafunction("QuaternionBox", "unbox",      quaternionbox_unbox);
	env.add_module_metafunction("QuaternionBox", "__index",    NULL);
	env.add_module_metafunction("QuaternionBox", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			Quaternion &q = stack.get_quaternionbox(1);
			stack.push_fstring("QuaternionBox (%p)", &q);
			return 1;
		});
	env.add_module_metafunction("QuaternionBox", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);

			if (stack.num_args() == 0 + 1) {
				stack.push_quaternionbox(QUATERNION_IDENTITY);
			} else if (stack.num_args() == 1 + 1) {
				stack.push_quaternionbox(stack.get_quaternion(1 + 1));
			} else {
				Quaternion q = { stack.get_float(1 + 1)
					, stack.get_float(2 + 1)
					, stack.get_float(3 + 1)
					, stack.get_float(4 + 1)
					};
				stack.push_quaternionbox(q);
			}

			return 1;
		});

	env.add_module_function("Color4", "lerp", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(lerp(stack.get_color4(1), stack.get_color4(2), stack.get_float(3)));
			return 1;
		});
	env.add_module_function("Color4", "black", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_BLACK);
			return 1;
		});
	env.add_module_function("Color4", "white", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_WHITE);
			return 1;
		});
	env.add_module_function("Color4", "red", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_RED);
			return 1;
		});
	env.add_module_function("Color4", "green", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_GREEN);
			return 1;
		});
	env.add_module_function("Color4", "blue", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_BLUE);
			return 1;
		});
	env.add_module_function("Color4", "yellow", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_YELLOW);
			return 1;
		});
	env.add_module_function("Color4", "orange", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(COLOR4_ORANGE);
			return 1;
		});
	env.add_module_function("Color4", "to_string", quaternion_to_string);
	env.add_module_metafunction("Color4", "__call", [](lua_State *L) {
			LuaStack stack(L, +1);
			u8 r = (u8)stack.get_int(1 + 1);
			u8 g = (u8)stack.get_int(2 + 1);
			u8 b = (u8)stack.get_int(3 + 1);
			u8 a = (u8)stack.get_int(4 + 1);
			stack.push_color4(from_rgba(r, g, b, a));
			return 1;
		});

	env.add_module_metafunction("Lightuserdata_mt", "__add", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Vector3 &a = stack.get_vector3(1);
			const Vector3 &b = stack.get_vector3(2);
			stack.push_vector3(a + b);
			return 1;
		});
	env.add_module_metafunction("Lightuserdata_mt", "__sub", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Vector3 &a = stack.get_vector3(1);
			const Vector3 &b = stack.get_vector3(2);
			stack.push_vector3(a - b);
			return 1;
		});
	env.add_module_metafunction("Lightuserdata_mt", "__mul", [](lua_State *L) {
			LuaStack stack(L, +1);
			const int i = stack.is_number(1) ? 1 : 2;
			stack.push_vector3(stack.get_float(i) * stack.get_vector3(3 - i));
			return 1;
		});
	env.add_module_metafunction("Lightuserdata_mt", "__unm", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(-stack.get_vector3(1));
			return 1;
		});
	env.add_module_metafunction("Lightuserdata_mt", "__index", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Vector3 &v = stack.get_vector3(1);
			const char *s = stack.get_string(2);

			switch (s[0]) {
			case 'x': stack.push_float(v.x); return 1;
			case 'y': stack.push_float(v.y); return 1;
			case 'z': stack.push_float(v.z); return 1;
			default: LUA_ASSERT(false, stack, "Bad index: '%c'", s[0]); return 0;
			}
		});
	env.add_module_metafunction("Lightuserdata_mt", "__newindex", [](lua_State *L) {
			LuaStack stack(L);
			Vector3 &v = stack.get_vector3(1);
			const char *s = stack.get_string(2);
			const f32 value = stack.get_float(3);

			switch (s[0]) {
			case 'x': v.x = value; break;
			case 'y': v.y = value; break;
			case 'z': v.z = value; break;
			default: LUA_ASSERT(false, stack, "Bad index: '%c'", s[0]); break;
			}

			return 0;
		});
	env.add_module_metafunction("Lightuserdata_mt", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			const char *type_name = stack.type_name(1);
			if (stack.is_vector3(1)) {
				char buf[256];
				to_string(buf, sizeof(buf), stack.get_vector3(1));
				stack.push_fstring("%s: %s", type_name, buf);
			} else if (stack.is_quaternion(1)) {
				char buf[256];
				to_string(buf, sizeof(buf), stack.get_quaternion(1));
				stack.push_fstring("%s: %s", type_name, buf);
			} else if (stack.is_matrix4x4(1)) {
				char buf[1024];
				to_string(buf, sizeof(buf), stack.get_matrix4x4(1));
				stack.push_fstring("%s: %s", type_name, buf);
			} else if (stack.is_unit(1)) {
				stack.push_fstring("%s: %u", type_name, stack.get_unit(1)._idx);
			} else {
				stack.push_fstring("%s: %p", type_name, stack.get_pointer(1));
			}
			return 1;
		});

#define KEYBOARD(name)                                                          \
	[](lua_State* L)                                                            \
	{                                                                           \
		return input_device_ ## name(L, *device()->_input_manager->keyboard()); \
	}

#define MOUSE(name)                                                          \
	[](lua_State* L)                                                         \
	{                                                                        \
		return input_device_ ## name(L, *device()->_input_manager->mouse()); \
	}

#define TOUCH(name)                                                          \
	[](lua_State* L)                                                         \
	{                                                                        \
		return input_device_ ## name(L, *device()->_input_manager->touch()); \
	}

#define PAD(index, name)                                                           \
	[](lua_State* L)                                                               \
	{                                                                              \
		return input_device_ ## name(L, *device()->_input_manager->joypad(index)); \
	}

	if (device()->_input_manager != NULL) {
		env.add_module_function("Keyboard", "name",         KEYBOARD(name));
		env.add_module_function("Keyboard", "connected",    KEYBOARD(connected));
		env.add_module_function("Keyboard", "num_buttons",  KEYBOARD(num_buttons));
		env.add_module_function("Keyboard", "num_axes",     KEYBOARD(num_axes));
		env.add_module_function("Keyboard", "pressed",      KEYBOARD(pressed));
		env.add_module_function("Keyboard", "released",     KEYBOARD(released));
		env.add_module_function("Keyboard", "any_pressed",  KEYBOARD(any_pressed));
		env.add_module_function("Keyboard", "any_released", KEYBOARD(any_released));
		env.add_module_function("Keyboard", "button",       KEYBOARD(button));
		env.add_module_function("Keyboard", "button_name",  KEYBOARD(button_name));
		env.add_module_function("Keyboard", "button_id",    KEYBOARD(button_id));
		lua_getglobal(env.L, "Keyboard");
		device()->_input_manager->keyboard()->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);

		env.add_module_function("Mouse", "name",         MOUSE(name));
		env.add_module_function("Mouse", "connected",    MOUSE(connected));
		env.add_module_function("Mouse", "num_buttons",  MOUSE(num_buttons));
		env.add_module_function("Mouse", "num_axes",     MOUSE(num_axes));
		env.add_module_function("Mouse", "pressed",      MOUSE(pressed));
		env.add_module_function("Mouse", "released",     MOUSE(released));
		env.add_module_function("Mouse", "any_pressed",  MOUSE(any_pressed));
		env.add_module_function("Mouse", "any_released", MOUSE(any_released));
		env.add_module_function("Mouse", "button",       MOUSE(button));
		env.add_module_function("Mouse", "axis",         MOUSE(axis));
		env.add_module_function("Mouse", "button_name",  MOUSE(button_name));
		env.add_module_function("Mouse", "axis_name",    MOUSE(axis_name));
		env.add_module_function("Mouse", "button_id",    MOUSE(button_id));
		env.add_module_function("Mouse", "axis_id",      MOUSE(axis_id));
		lua_getglobal(env.L, "Mouse");
		device()->_input_manager->mouse()->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);

		env.add_module_function("Touch", "name",         TOUCH(name));
		env.add_module_function("Touch", "connected",    TOUCH(connected));
		env.add_module_function("Touch", "num_buttons",  TOUCH(num_buttons));
		env.add_module_function("Touch", "num_axes",     TOUCH(num_axes));
		env.add_module_function("Touch", "pressed",      TOUCH(pressed));
		env.add_module_function("Touch", "released",     TOUCH(released));
		env.add_module_function("Touch", "any_pressed",  TOUCH(any_pressed));
		env.add_module_function("Touch", "any_released", TOUCH(any_released));
		env.add_module_function("Touch", "button",       TOUCH(button));
		env.add_module_function("Touch", "axis",         TOUCH(axis));
		env.add_module_function("Touch", "button_name",  TOUCH(button_name));
		env.add_module_function("Touch", "axis_name",    TOUCH(axis_name));
		env.add_module_function("Touch", "button_id",    TOUCH(button_id));
		env.add_module_function("Touch", "axis_id",      TOUCH(axis_id));
		lua_getglobal(env.L, "Touch");
		device()->_input_manager->touch()->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);

		env.add_module_function("Pad1", "name",         PAD(0, name));
		env.add_module_function("Pad1", "connected",    PAD(0, connected));
		env.add_module_function("Pad1", "num_buttons",  PAD(0, num_buttons));
		env.add_module_function("Pad1", "num_axes",     PAD(0, num_axes));
		env.add_module_function("Pad1", "pressed",      PAD(0, pressed));
		env.add_module_function("Pad1", "released",     PAD(0, released));
		env.add_module_function("Pad1", "any_pressed",  PAD(0, any_pressed));
		env.add_module_function("Pad1", "any_released", PAD(0, any_released));
		env.add_module_function("Pad1", "button",       PAD(0, button));
		env.add_module_function("Pad1", "axis",         PAD(0, axis));
		env.add_module_function("Pad1", "button_name",  PAD(0, button_name));
		env.add_module_function("Pad1", "axis_name",    PAD(0, axis_name));
		env.add_module_function("Pad1", "button_id",    PAD(0, button_id));
		env.add_module_function("Pad1", "axis_id",      PAD(0, axis_id));
		env.add_module_function("Pad1", "deadzone",     PAD(0, deadzone));
		env.add_module_function("Pad1", "set_deadzone", PAD(0, set_deadzone));
		lua_getglobal(env.L, "Pad1");
		device()->_input_manager->joypad(0)->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);

		env.add_module_function("Pad2", "name",         PAD(1, name));
		env.add_module_function("Pad2", "connected",    PAD(1, connected));
		env.add_module_function("Pad2", "num_buttons",  PAD(1, num_buttons));
		env.add_module_function("Pad2", "num_axes",     PAD(1, num_axes));
		env.add_module_function("Pad2", "pressed",      PAD(1, pressed));
		env.add_module_function("Pad2", "released",     PAD(1, released));
		env.add_module_function("Pad2", "any_pressed",  PAD(1, any_pressed));
		env.add_module_function("Pad2", "any_released", PAD(1, any_released));
		env.add_module_function("Pad2", "button",       PAD(1, button));
		env.add_module_function("Pad2", "axis",         PAD(1, axis));
		env.add_module_function("Pad2", "button_name",  PAD(1, button_name));
		env.add_module_function("Pad2", "axis_name",    PAD(1, axis_name));
		env.add_module_function("Pad2", "button_id",    PAD(1, button_id));
		env.add_module_function("Pad2", "axis_id",      PAD(1, axis_id));
		env.add_module_function("Pad2", "deadzone",     PAD(1, deadzone));
		env.add_module_function("Pad2", "set_deadzone", PAD(1, set_deadzone));
		lua_getglobal(env.L, "Pad2");
		device()->_input_manager->joypad(1)->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);

		env.add_module_function("Pad3", "name",         PAD(2, name));
		env.add_module_function("Pad3", "connected",    PAD(2, connected));
		env.add_module_function("Pad3", "num_buttons",  PAD(2, num_buttons));
		env.add_module_function("Pad3", "num_axes",     PAD(2, num_axes));
		env.add_module_function("Pad3", "pressed",      PAD(2, pressed));
		env.add_module_function("Pad3", "released",     PAD(2, released));
		env.add_module_function("Pad3", "any_pressed",  PAD(2, any_pressed));
		env.add_module_function("Pad3", "any_released", PAD(2, any_released));
		env.add_module_function("Pad3", "button",       PAD(2, button));
		env.add_module_function("Pad3", "axis",         PAD(2, axis));
		env.add_module_function("Pad3", "button_name",  PAD(2, button_name));
		env.add_module_function("Pad3", "axis_name",    PAD(2, axis_name));
		env.add_module_function("Pad3", "button_id",    PAD(2, button_id));
		env.add_module_function("Pad3", "axis_id",      PAD(2, axis_id));
		env.add_module_function("Pad3", "deadzone",     PAD(2, deadzone));
		env.add_module_function("Pad3", "set_deadzone", PAD(2, set_deadzone));
		lua_getglobal(env.L, "Pad3");
		device()->_input_manager->joypad(2)->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);

		env.add_module_function("Pad4", "name",         PAD(3, name));
		env.add_module_function("Pad4", "connected",    PAD(3, connected));
		env.add_module_function("Pad4", "num_buttons",  PAD(3, num_buttons));
		env.add_module_function("Pad4", "num_axes",     PAD(3, num_axes));
		env.add_module_function("Pad4", "pressed",      PAD(3, pressed));
		env.add_module_function("Pad4", "released",     PAD(3, released));
		env.add_module_function("Pad4", "any_pressed",  PAD(3, any_pressed));
		env.add_module_function("Pad4", "any_released", PAD(3, any_released));
		env.add_module_function("Pad4", "button",       PAD(3, button));
		env.add_module_function("Pad4", "axis",         PAD(3, axis));
		env.add_module_function("Pad4", "button_name",  PAD(3, button_name));
		env.add_module_function("Pad4", "axis_name",    PAD(3, axis_name));
		env.add_module_function("Pad4", "button_id",    PAD(3, button_id));
		env.add_module_function("Pad4", "axis_id",      PAD(3, axis_id));
		env.add_module_function("Pad4", "deadzone",     PAD(3, deadzone));
		env.add_module_function("Pad4", "set_deadzone", PAD(3, set_deadzone));
		lua_getglobal(env.L, "Pad4");
		device()->_input_manager->joypad(3)->_lua_object = luaL_ref(env.L, LUA_REGISTRYINDEX);
	}

#undef PAD
#undef TOUCH
#undef MOUSE
#undef KEYBOARD

	env.add_module_function("World", "spawn_unit", [](lua_State *L) {
			LuaStack stack(L, +1);
			const int nargs = stack.num_args();

			World *world          = stack.get_world(1);
			const StringId64 name = stack.get_resource_name(2);

			u32 flags = SpawnFlags::NONE;
			Vector3 pos;
			Quaternion rot;
			Vector3 scl;

			if (nargs > 2) {
				flags |= SpawnFlags::OVERRIDE_POSITION;
				pos = stack.get_vector3(3);
			}
			if (nargs > 3) {
				flags |= SpawnFlags::OVERRIDE_ROTATION;
				rot = stack.get_quaternion(4);
			}
			if (nargs > 4) {
				flags |= SpawnFlags::OVERRIDE_SCALE;
				scl = stack.get_vector3(5);
			}

			char name_str[RESOURCE_ID_BUF_LEN];
			LUA_ASSERT(device()->_resource_manager->can_get(RESOURCE_TYPE_UNIT, name)
				, stack
				, "Unit not loaded: " RESOURCE_ID_FMT_STR
				, resource_id(RESOURCE_TYPE_UNIT, name).to_string(name_str, sizeof(name_str))
				);
			CE_UNUSED(name_str);

			stack.push_unit(world->spawn_unit(name, flags, pos, rot, scl));
			return 1;
		});
	env.add_module_function("World", "spawn_empty_unit", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_unit(stack.get_world(1)->spawn_empty_unit());
			return 1;
		});
	env.add_module_function("World", "spawn_skydome", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_unit(stack.get_world(1)->spawn_skydome(stack.get_resource_name(2)));
			return 1;
		});
	env.add_module_function("World", "destroy_unit", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->destroy_unit(stack.get_unit(2));
			return 0;
		});
	env.add_module_function("World", "num_units", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_int(stack.get_world(1)->num_units());
			return 1;
		});
	env.add_module_function("World", "units", [](lua_State *L) {
			LuaStack stack(L, +1);

			TempAllocator1024 alloc;
			Array<UnitId> units(alloc);
			stack.get_world(1)->units(units);

			const u32 num = array::size(units);

			stack.push_table(num);
			for (u32 i = 0; i < num; ++i) {
				stack.push_key_begin((s32)i + 1);
				stack.push_unit(units[i]);
				stack.push_key_end();
			}

			return 1;
		});
	env.add_module_function("World", "unit_by_name", [](lua_State *L) {
			LuaStack stack(L, +1);
			UnitId unit = stack.get_world(1)->unit_by_name(stack.get_string_id_32(2));

			if (unit == UNIT_INVALID)
				stack.push_nil();
			else
				stack.push_unit(unit);

			return 1;
		});
	env.add_module_function("World", "camera_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			World *world = stack.get_world(1);
			UnitId unit = stack.get_unit(2);

			CameraDesc cd;
			cd.type       = name_to_projection_type(stack.get_string(3));
			cd.fov        = stack.get_float(4);
			cd.near_range = stack.get_float(5);
			cd.far_range  = stack.get_float(6);
			cd.half_size  = 5.0f;

			stack.push_id(world->camera_create(unit, cd).i);
			return 1;
		});
	env.add_module_function("World", "camera_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->camera_destroy(stack.get_camera_instance(2));
			return 0;
		});
	env.add_module_function("World", "camera_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			CameraId inst = stack.get_world(1)->camera_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("World", "camera_set_projection_type", [](lua_State *L) {
			LuaStack stack(L);

			const char *name = stack.get_string(3);
			const ProjectionType::Enum pt = name_to_projection_type(name);
			LUA_ASSERT(pt != ProjectionType::COUNT, stack, "Unknown projection type: '%s'", name);

			stack.get_world(1)->camera_set_projection_type(stack.get_camera_instance(2), pt);
			return 0;
		});
	env.add_module_function("World", "camera_projection_type", [](lua_State *L) {
			LuaStack stack(L, +1);
			ProjectionType::Enum type = stack.get_world(1)->camera_projection_type(stack.get_camera_instance(2));
			stack.push_string(s_projection[type].name);
			return 1;
		});
	env.add_module_function("World", "camera_fov", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_world(1)->camera_fov(stack.get_camera_instance(2)));
			return 1;
		});
	env.add_module_function("World", "camera_set_fov", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->camera_set_fov(stack.get_camera_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "camera_near_clip_distance", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_world(1)->camera_near_clip_distance(stack.get_camera_instance(2)));
			return 1;
		});
	env.add_module_function("World", "camera_set_near_clip_distance", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->camera_set_near_clip_distance(stack.get_camera_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "camera_far_clip_distance", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_world(1)->camera_far_clip_distance(stack.get_camera_instance(2)));
			return 1;
		});
	env.add_module_function("World", "camera_set_far_clip_distance", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->camera_set_far_clip_distance(stack.get_camera_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "camera_set_orthographic_size", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->camera_set_orthographic_size(stack.get_camera_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "camera_screen_to_world", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_world(1)->camera_screen_to_world(stack.get_camera_instance(2), stack.get_vector3(3)));
			return 1;
		});
	env.add_module_function("World", "camera_world_to_screen", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_world(1)->camera_world_to_screen(stack.get_camera_instance(2), stack.get_vector3(3)));
			return 1;
		});
	env.add_module_function("World", "update_animations", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->update_animations(stack.get_float(2));
			return 0;
		});
	env.add_module_function("World", "update_scene", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->update_scene(stack.get_float(2));
			return 0;
		});
#if CROWN_DEBUG || CROWN_DEVELOPMENT
	env.add_module_function("World", "update_render_transforms", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->update_render_transforms();
			return 0;
		});
#endif
	env.add_module_function("World", "update", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->update(stack.get_float(2));
			return 0;
		});
	env.add_module_function("World", "play_sound", [](lua_State *L) {
			LuaStack stack(L, +1);
			const s32 nargs        = stack.num_args();
			World *world           = stack.get_world(1);
			const StringId64 name  = stack.get_resource_name(2);
			const bool loop        = nargs > 2 ? stack.get_bool(3)    : false;
			const f32 volume       = nargs > 3 ? stack.get_float(4)   : 1.0f;
			const f32 range        = nargs > 4 ? stack.get_float(5)   : 70.0f;

			u32 flags = PlaySoundFlags::NONE;
			Vector3 pos = VECTOR3_ZERO;
			StringId32 group = StringId32(0u);

			if (nargs > 5 && !stack.is_nil(6)) {
				flags |= PlaySoundFlags::ENABLE_ATTENUATION;
				pos = stack.get_vector3(6);
			}
			if (nargs > 6 && !stack.is_nil(7))
				group = stack.get_string_id_32(7);

			char name_str[RESOURCE_ID_BUF_LEN];
			LUA_ASSERT(device()->_resource_manager->can_get(RESOURCE_TYPE_SOUND, name)
				, stack
				, "Sound not loaded: " RESOURCE_ID_FMT_STR
				, resource_id(RESOURCE_TYPE_SOUND, name).to_string(name_str, sizeof(name_str))
				);
			CE_UNUSED(name_str);

			stack.push_sound_instance_id(world->play_sound(name, loop, volume, range, flags, pos, group));
			return 1;
		});
	env.add_module_function("World", "stop_sound", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->stop_sound(stack.get_sound_instance_id(2));
			return 0;
		});
	env.add_module_function("World", "link_sound", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->link_sound(stack.get_sound_instance_id(2)
				, stack.get_unit(3)
				, stack.get_int(4)
				);
			return 0;
		});
	env.add_module_function("World", "set_listener_pose", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->set_listener_pose(stack.get_matrix4x4(2));
			return 0;
		});
	env.add_module_function("World", "set_sound_position", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->set_sound_position(stack.get_sound_instance_id(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("World", "set_sound_range", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->set_sound_range(stack.get_sound_instance_id(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "set_sound_volume", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->set_sound_volume(stack.get_sound_instance_id(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "set_sound_pitch", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->set_sound_pitch(stack.get_sound_instance_id(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("World", "create_debug_line", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->create_debug_line(stack.get_bool(2)));
			return 1;
		});
	env.add_module_function("World", "destroy_debug_line", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->destroy_debug_line(*stack.get_debug_line(2));
			return 0;
		});
	env.add_module_function("World", "create_screen_gui", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->create_screen_gui());
			return 1;
		});
	env.add_module_function("World", "create_world_gui", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->create_world_gui());
			return 1;
		});
	env.add_module_function("World", "destroy_gui", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->destroy_gui(*stack.get_gui(2));
			return 0;
		});
	env.add_module_function("World", "load_level", [](lua_State *L) {
			LuaStack stack(L, +1);
			const int nargs = stack.num_args();

			World *world          = stack.get_world(1);
			const StringId64 name = stack.get_resource_name(2);

			u32 flags       = SpawnFlags::NONE;
			Vector3 pos;
			Quaternion rot;

			if (nargs > 2) {
				flags |= SpawnFlags::OVERRIDE_POSITION;
				pos = stack.get_vector3(3);
			}
			if (nargs > 3) {
				flags |= SpawnFlags::OVERRIDE_ROTATION;
				rot = stack.get_quaternion(4);
			}

			char name_str[RESOURCE_ID_BUF_LEN];
			LUA_ASSERT(device()->_resource_manager->can_get(RESOURCE_TYPE_LEVEL, name)
				, stack
				, "Level not loaded: " RESOURCE_ID_FMT_STR
				, resource_id(RESOURCE_TYPE_LEVEL, name).to_string(name_str, sizeof(name_str))
				);
			CE_UNUSED(name_str);

			stack.push_pointer(world->load_level(name, flags, pos, rot));
			return 1;
		});
	env.add_module_function("World", "destroy_level", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->destroy_level(*stack.get_level(2));
			return 0;
		});
	env.add_module_function("World", "scene_graph", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->_scene_graph);
			return 1;
		});
	env.add_module_function("World", "render_world", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->_render_world);
			return 1;
		});
	env.add_module_function("World", "physics_world", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->_physics_world);
			return 1;
		});
	env.add_module_function("World", "sound_world", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->_sound_world);
			return 1;
		});
	env.add_module_function("World", "script_world", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->_script_world);
			return 1;
		});
	env.add_module_function("World", "animation_state_machine", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_world(1)->_animation_state_machine);
			return 1;
		});
	env.add_module_function("World", "disable_unit_callbacks", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_world(1)->disable_unit_callbacks();
			return 0;
		});
	env.add_module_metafunction("World", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			World *w = stack.get_world(1);
			stack.push_fstring("World (%p)", w);
			return 1;
		});

	env.add_module_function("ScriptWorld", "broadcast", [](lua_State *L) {
			LuaStack stack(L);
			ScriptWorld *sw = stack.get_script_world(1);
			const char *function_name = stack.get_string(2);
			const u32 num_args = u32(stack.num_args() - 2);

			script_world::broadcast(*sw, function_name, stack, 3, num_args);
			return 0;
		});

	env.add_module_function("SceneGraph", "create", [](lua_State *L) {
			LuaStack stack(L, +1);
			SceneGraph *sg = stack.get_scene_graph(1);
			UnitId unit = stack.get_unit(2);
			LUA_ASSERT(!sg->has(unit), stack, "Unit already has transform");
			TransformId ti = sg->create(unit
				, stack.get_vector3(3)
				, stack.get_quaternion(4)
				, stack.get_vector3(5)
				);
			stack.push_id(ti.i);
			return 1;
		});
	env.add_module_function("SceneGraph", "destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_scene_graph(1)->destroy(stack.get_transform_instance(2));
			return 0;
		});
	env.add_module_function("SceneGraph", "instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			TransformId inst = stack.get_scene_graph(1)->instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("SceneGraph", "owner", [](lua_State *L) {
			LuaStack stack(L, +1);
			UnitId unit = stack.get_scene_graph(1)->owner(stack.get_transform_instance(2));
			stack.push_unit(unit);
			return 1;
		});
	env.add_module_function("SceneGraph", "local_position", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_scene_graph(1)->local_position(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "local_rotation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(stack.get_scene_graph(1)->local_rotation(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "local_scale", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_scene_graph(1)->local_scale(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "local_pose", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_scene_graph(1)->local_pose(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "world_position", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_scene_graph(1)->world_position(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "world_rotation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(stack.get_scene_graph(1)->world_rotation(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "world_pose", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_scene_graph(1)->world_pose(stack.get_transform_instance(2)));
			return 1;
		});
	env.add_module_function("SceneGraph", "set_local_position", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_scene_graph(1)->set_local_position(stack.get_transform_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("SceneGraph", "set_local_rotation", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_scene_graph(1)->set_local_rotation(stack.get_transform_instance(2), stack.get_quaternion(3));
			return 0;
		});
	env.add_module_function("SceneGraph", "set_local_scale", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_scene_graph(1)->set_local_scale(stack.get_transform_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("SceneGraph", "set_local_pose", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_scene_graph(1)->set_local_pose(stack.get_transform_instance(2), stack.get_matrix4x4(3));
			return 0;
		});
	env.add_module_function("SceneGraph", "link", [](lua_State *L) {
			LuaStack stack(L);
			const int nargs = stack.num_args();

			const TransformId parent_ti = stack.get_transform_instance(2);
			const TransformId child_ti  = stack.get_transform_instance(3);
			const Vector3 &pos                = nargs > 3 ? stack.get_vector3(4)    : VECTOR3_ZERO;
			const Quaternion &rot             = nargs > 4 ? stack.get_quaternion(5) : QUATERNION_IDENTITY;
			const Vector3 &scl                = nargs > 5 ? stack.get_vector3(6)    : VECTOR3_ONE;

			stack.get_scene_graph(1)->link(parent_ti, child_ti, pos, rot, scl);
			return 0;
		});
	env.add_module_function("SceneGraph", "unlink", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_scene_graph(1)->unlink(stack.get_transform_instance(2));
			return 0;
		});
	env.add_module_function("SceneGraph", "parent", [](lua_State *L) {
			LuaStack stack(L, +1);
			TransformId inst = stack.get_scene_graph(1)->parent(stack.get_transform_instance(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("SceneGraph", "first_child", [](lua_State *L) {
			LuaStack stack(L, +1);
			TransformId inst = stack.get_scene_graph(1)->first_child(stack.get_transform_instance(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("SceneGraph", "next_sibling", [](lua_State *L) {
			LuaStack stack(L, +1);
			TransformId inst = stack.get_scene_graph(1)->next_sibling(stack.get_transform_instance(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});

	env.add_module_function("UnitManager", "create", [](lua_State *L) {
			LuaStack stack(L, +1);

			if (stack.num_args() == 1)
				stack.push_unit(device()->_unit_manager->create(*stack.get_world(1)));
			else
				stack.push_unit(device()->_unit_manager->create());

			return 1;
		});
	env.add_module_function("UnitManager", "alive", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(device()->_unit_manager->alive(stack.get_unit(1)));
			return 1;
		});

	env.add_module_function("RenderWorld", "mesh_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			RenderWorld *rw = stack.get_render_world(1);
			UnitId unit = stack.get_unit(2);

			struct
			{
				MeshRendererDesc desc;
				MeshRendererDesc::MaterialDesc material;
			} data;
			data.desc.mesh_resource = stack.get_resource_name(3);
			data.desc.geometry_name = stack.get_string_id_32(4);
			data.desc.flags = RenderableFlags::SHADOW_CASTER;
			data.desc.flags |= stack.get_bool(6) ? RenderableFlags::VISIBLE : 0u;
			data.desc.num_materials = 1;
			data.desc.render_layer = 1u;
			data.material.material_resource = stack.get_resource_name(5);
			data.material.slot = STRING_ID_32("default", UINT32_C(0x5974b5ec));
			data.material._pad = 0;

			stack.push_id(rw->mesh_create(unit, data.desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "mesh_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->mesh_destroy(stack.get_mesh_instance(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "mesh_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			MeshId inst = stack.get_render_world(1)->mesh_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();

			return 1;
		});
	env.add_module_function("RenderWorld", "mesh_obb", [](lua_State *L) {
			LuaStack stack(L, +2);
			OBB obb = stack.get_render_world(1)->mesh_obb(stack.get_mesh_instance(2));
			stack.push_matrix4x4(obb.tm);
			stack.push_vector3(obb.half_extents);
			return 2;
		});
	env.add_module_function("RenderWorld", "mesh_cast_ray", [](lua_State *L) {
			LuaStack stack(L, +1);
			RenderWorld *rw = stack.get_render_world(1);
			float t = rw->mesh_cast_ray(stack.get_mesh_instance(2)
				, stack.get_vector3(3)
				, stack.get_vector3(4)
				);
			stack.push_float(t);
			return 1;
		});
	env.add_module_function("RenderWorld", "mesh_set_geometry", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->mesh_set_geometry(stack.get_mesh_instance(2), stack.get_resource_name(3), stack.get_string_id_32(4));
			return 0;
		});
	env.add_module_function("RenderWorld", "mesh_material", [](lua_State *L) {
			LuaStack stack(L, +1);
			RenderWorld *rw = stack.get_render_world(1);
			const MeshId mesh = stack.get_mesh_instance(2);
			StringId32 slot(0u);
			if (stack.num_args() > 2 && !stack.is_nil(3))
				slot = stack.get_string_id_32(3);
			stack.push_pointer(rw->mesh_material(mesh, slot));
			return 1;
		});
	env.add_module_function("RenderWorld", "mesh_set_material", [](lua_State *L) {
			LuaStack stack(L);
			RenderWorld *rw = stack.get_render_world(1);
			const MeshId mesh = stack.get_mesh_instance(2);
			if (stack.num_args() == 3)
				rw->mesh_set_material(mesh, STRING_ID_32("default", UINT32_C(0x5974b5ec)), stack.get_resource_name(3));
			else
				rw->mesh_set_material(mesh, stack.get_string_id_32(3), stack.get_resource_name(4));
			return 0;
		});
	env.add_module_function("RenderWorld", "mesh_has_material", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_render_world(1)->mesh_has_material(stack.get_mesh_instance(2), stack.get_string_id_32(3)));
			return 1;
		});
	env.add_module_function("RenderWorld", "mesh_set_visible", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->mesh_set_visible(stack.get_mesh_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "mesh_set_cast_shadows", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->mesh_set_cast_shadows(stack.get_mesh_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "mesh_set_render_layer", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->mesh_set_render_layer(stack.get_mesh_instance(2), get_u32(L, 3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			RenderWorld *rw = stack.get_render_world(1);
			UnitId unit = stack.get_unit(2);

			SpriteRendererDesc desc;
			desc.sprite_resource = stack.get_resource_name(3);
			desc.material_resource = stack.get_resource_name(4);
			desc.layer = stack.get_int(5);
			desc.depth = stack.get_int(6);
			desc.flags = 0u;
			desc.flags |= stack.get_bool(7) ? RenderableFlags::VISIBLE : 0u;

			stack.push_id(rw->sprite_create(unit, desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "sprite_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_destroy(stack.get_sprite_instance(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			SpriteId inst = stack.get_render_world(1)->sprite_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "sprite_set_sprite", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_set_sprite(stack.get_sprite_instance(2), stack.get_string_id_64(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_material", [](lua_State *L) {
			LuaStack stack(L, +1);
			Material *material = stack.get_render_world(1)->sprite_material(stack.get_sprite_instance(2));
			stack.push_pointer(material);
			return 1;
		});
	env.add_module_function("RenderWorld", "sprite_set_material", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_set_material(stack.get_sprite_instance(2), stack.get_string_id_64(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_set_frame", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_set_frame(stack.get_sprite_instance(2), stack.get_int(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_set_visible", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_set_visible(stack.get_sprite_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_flip_x", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_flip_x(stack.get_sprite_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_flip_y", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_flip_y(stack.get_sprite_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_set_layer", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_set_layer(stack.get_sprite_instance(2), stack.get_int(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_set_depth", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->sprite_set_depth(stack.get_sprite_instance(2), stack.get_int(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "sprite_obb", [](lua_State *L) {
			LuaStack stack(L, +2);
			OBB obb = stack.get_render_world(1)->sprite_obb(stack.get_sprite_instance(2));
			stack.push_matrix4x4(obb.tm);
			stack.push_vector3(obb.half_extents);
			return 2;
		});
	env.add_module_function("RenderWorld", "sprite_cast_ray", [](lua_State *L) {
			LuaStack stack(L, +3);
			RenderWorld *rw = stack.get_render_world(1);
			u32 layer;
			u32 depth;
			float t = rw->sprite_cast_ray(stack.get_sprite_instance(2)
				, stack.get_vector3(3)
				, stack.get_vector3(4)
				, layer
				, depth
				);
			stack.push_float(t);
			stack.push_int(layer);
			stack.push_int(depth);
			return 3;
		});
	env.add_module_function("RenderWorld", "lod_group_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			LodGroupId inst = stack.get_render_world(1)->lod_group_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();

			return 1;
		});
	env.add_module_function("RenderWorld", "lod_group_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			LUA_ASSERT(stack.is_table(5), stack, "Table expected");
			LUA_ASSERT(stack.is_table(6), stack, "Table expected");

			const char *name = stack.get_string(4);
			const LodFadeMode::Enum mode = name_to_lod_fade_mode(name);
			LUA_ASSERT(mode != LodFadeMode::COUNT, stack, "Unknown LOD fade mode: '%s'", name);

			const u32 num_levels = (u32)lua_objlen(L, 5);
			LUA_ASSERT(lua_objlen(L, 6) == num_levels, stack, "Mismatched LOD group array size");

			TempAllocator4096 ta;
			Array<UnitId> mesh_units(ta);
			Array<f32> screen_sizes(ta);
			array::resize(mesh_units, num_levels);
			array::resize(screen_sizes, num_levels);

			for (u32 i = 0; i < num_levels; ++i) {
				lua_rawgeti(L, 5, i + 1);
				mesh_units[i] = lua_toboolean(L, -1) ? stack.get_unit(-1) : UNIT_INVALID;
				stack.pop(1);

				lua_rawgeti(L, 6, i + 1);
				screen_sizes[i] = stack.get_float(-1);
				stack.pop(1);
			}

			stack.push_id(stack.get_render_world(1)->lod_group_create(stack.get_unit(2)
				, stack.get_int(3)
				, mode
				, array::begin(mesh_units)
				, array::begin(screen_sizes)
				, num_levels
				).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "lod_group_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->lod_group_destroy(stack.get_lod_group_instance(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "lod_group_obb", [](lua_State *L) {
			LuaStack stack(L, +2);
			OBB obb = stack.get_render_world(1)->lod_group_obb(stack.get_lod_group_instance(2));
			stack.push_matrix4x4(obb.tm);
			stack.push_vector3(obb.half_extents);
			return 2;
		});
	env.add_module_function("RenderWorld", "lod_group_set_obb", [](lua_State *L) {
			LuaStack stack(L);
			OBB obb = { stack.get_matrix4x4(3), stack.get_vector3(4) };
			stack.get_render_world(1)->lod_group_set_obb(stack.get_lod_group_instance(2), obb);
			return 0;
		});
	env.add_module_function("RenderWorld", "lod_group_set_level", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->lod_group_set_level(stack.get_lod_group_instance(2), stack.get_int(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "lod_group_set_mode", [](lua_State *L) {
			LuaStack stack(L);
			const char *name = stack.get_string(3);
			const LodFadeMode::Enum mode = name_to_lod_fade_mode(name);
			LUA_ASSERT(mode != LodFadeMode::COUNT, stack, "Unknown LOD fade mode: '%s'", name);
			stack.get_render_world(1)->lod_group_set_mode(stack.get_lod_group_instance(2), mode);
			return 0;
		});
	env.add_module_function("RenderWorld", "light_create", [](lua_State *L) {
			LuaStack stack(L, +1);

			const char *name = stack.get_string(3);
			const LightType::Enum lt = name_to_light_type(name);
			LUA_ASSERT(lt != LightType::COUNT, stack, "Unknown light type: '%s'", name);

			LightDesc ld;
			ld.type       = lt;
			ld.range      = stack.get_float(4);
			ld.intensity  = stack.get_float(5);
			ld.spot_angle = stack.get_float(6);
			ld.color      = stack.get_vector3(7);
			ld.shadow_bias        = 0.0004f;
			ld.shadow_bias_normal = 1.0f;
			ld.flags       = RenderableFlags::SHADOW_CASTER;
			ld.cookie           = StringId64();
			ld.cookie_transform = { 1.0f, 0.0f, 0.0f };
			ld._pad             = 0u;

			stack.push_id(stack.get_render_world(1)->light_create(stack.get_unit(2), ld).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "light_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_destroy(stack.get_light_instance(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			LightId inst = stack.get_render_world(1)->light_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "light_type", [](lua_State *L) {
			LuaStack stack(L, +1);
			LightType::Enum type = stack.get_render_world(1)->light_type(stack.get_light_instance(2));
			stack.push_string(s_light[type].name);
			return 1;
		});
	env.add_module_function("RenderWorld", "light_color", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_color4(stack.get_render_world(1)->light_color(stack.get_light_instance(2)));
			return 1;
		});
	env.add_module_function("RenderWorld", "light_range", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_render_world(1)->light_range(stack.get_light_instance(2)));
			return 1;
		});
	env.add_module_function("RenderWorld", "light_intensity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_render_world(1)->light_intensity(stack.get_light_instance(2)));
			return 1;
		});
	env.add_module_function("RenderWorld", "light_spot_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_render_world(1)->light_spot_angle(stack.get_light_instance(2)));
			return 1;
		});
	env.add_module_function("RenderWorld", "light_shadow_bias", [](lua_State *L) {
			LuaStack stack(L, +2);
			f32 normal_bias;
			f32 depth_bias = stack.get_render_world(1)->light_shadow_bias(normal_bias, stack.get_light_instance(2));
			stack.push_float(depth_bias);
			stack.push_float(normal_bias);
			return 2;
		});
	env.add_module_function("RenderWorld", "light_set_type", [](lua_State *L) {
			LuaStack stack(L);

			const char *name = stack.get_string(3);
			const LightType::Enum lt = name_to_light_type(name);
			LUA_ASSERT(lt != LightType::COUNT, stack, "Unknown light type: '%s'", name);

			stack.get_render_world(1)->light_set_type(stack.get_light_instance(2), lt);
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_color", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_color(stack.get_light_instance(2), stack.get_color4(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_range", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_range(stack.get_light_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_intensity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_intensity(stack.get_light_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_spot_angle", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_spot_angle(stack.get_light_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_shadow_bias", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_shadow_bias(stack.get_light_instance(2), stack.get_float(3), stack.get_float(4));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_cookie", [](lua_State *L) {
			LuaStack stack(L);
			RenderWorld *rw = stack.get_render_world(1);
			const LightId light = stack.get_light_instance(2);
			if (stack.is_nil(3))
				rw->light_remove_cookie(light);
			else
				rw->light_set_cookie(light, stack.get_resource_name(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_cookie_scale_and_offset", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_cookie_scale_and_offset(stack.get_light_instance(2), stack.get_float(3), stack.get_vector2(4));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_set_cast_shadows", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_set_cast_shadows(stack.get_light_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "light_debug_draw", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->light_debug_draw(stack.get_light_instance(2)
				, *stack.get_debug_line(3)
				, stack.num_args() > 3 ? stack.get_bool(4) : true
				);
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			RenderWorld *rw = stack.get_render_world(1);
			const UnitId unit = stack.get_unit(2);
			LUA_ASSERT(is_valid(rw->_scene_graph->instance(unit)), stack, "Decal requires a transform");
			LUA_ASSERT(!is_valid(rw->decal_instance(unit)), stack, "Unit already has a decal");

			const int nargs = stack.num_args();
			DecalDesc dd;
			dd.texture = nargs > 2 && !stack.is_nil(3) ? stack.get_resource_name(3) : RESOURCE_NAME_INVALID;
			dd.color = nargs > 3 && !stack.is_nil(4) ? stack.get_vector3(4) : VECTOR3_ONE;
			dd.opacity = nargs > 4 && !stack.is_nil(5) ? clamp(stack.get_float(5), 0.0f, 1.0f) : 1.0f;
			dd.sort_order = nargs > 5 && !stack.is_nil(6) ? get_u32(L, 6) : 0u;
			dd.flags = nargs > 6 && !stack.is_nil(7) && !stack.get_bool(7) ? 0u : RenderableFlags::VISIBLE;
			dd.cull_mask = UINT32_MAX;
			dd._pad = 0u;
			stack.push_id(rw->decal_create(unit, dd).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "decal_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->decal_destroy(stack.get_decal_instance(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			DecalId inst = stack.get_render_world(1)->decal_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "decal_set_texture", [](lua_State *L) {
			LuaStack stack(L);
			const StringId64 texture = stack.is_nil(3) ? RESOURCE_NAME_INVALID : stack.get_resource_name(3);
			stack.get_render_world(1)->decal_set_texture(stack.get_decal_instance(2), texture);
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_set_color", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->decal_set_color(stack.get_decal_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_set_opacity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->decal_set_opacity(stack.get_decal_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_set_sort_order", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->decal_set_sort_order(stack.get_decal_instance(2), get_u32(L, 3));
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_set_visible", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->decal_set_visible(stack.get_decal_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_set_cull_mask", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->decal_set_cull_mask(stack.get_decal_instance(2), get_u32(L, 3));
			return 0;
		});
	env.add_module_function("RenderWorld", "decal_obb", [](lua_State *L) {
			LuaStack stack(L, +2);
			const OBB obb = stack.get_render_world(1)->decal_obb(stack.get_decal_instance(2));
			stack.push_matrix4x4(obb.tm);
			stack.push_vector3(obb.half_extents);
			return 2;
		});
	env.add_module_function("RenderWorld", "fog_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			FogDesc fd;
			stack.push_id(stack.get_render_world(1)->fog_create(stack.get_unit(2), fd).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "fog_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_destroy(stack.get_fog_instance(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "fog_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			FogId inst = stack.get_render_world(1)->fog_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "fog_set_enabled", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_set_enabled(stack.get_fog_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "fog_set_range_min", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_set_range_min(stack.get_fog_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "fog_set_range_max", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_set_range_max(stack.get_fog_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "fog_set_density", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_set_density(stack.get_fog_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "fog_set_color", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_set_color(stack.get_fog_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "fog_set_sun_blend", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->fog_set_sun_blend(stack.get_fog_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("RenderWorld", "global_lighting_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			GlobalLightingDesc desc = {};
			desc.shadow_distance = GLOBAL_LIGHTING_DEFAULT_SHADOW_DISTANCE;
			stack.push_id(stack.get_render_world(1)->global_lighting_create(stack.get_unit(2), desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "global_lighting_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->global_lighting_destroy(stack.get_id(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "global_lighting_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			GlobalLightingId inst = stack.get_render_world(1)->global_lighting_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "global_lighting_set_skydome_map", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->global_lighting_set_skydome_map(stack.get_resource_name(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "global_lighting_set_skydome_intensity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->global_lighting_set_skydome_intensity(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "global_lighting_set_ambient_color", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->global_lighting_set_ambient_color(stack.get_color4(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "global_lighting_set_shadow_distance", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->global_lighting_set_shadow_distance(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "bloom_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			BloomDesc desc;
			stack.push_id(stack.get_render_world(1)->bloom_create(stack.get_unit(2), desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "bloom_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->bloom_destroy(stack.get_id(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "bloom_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			BloomId inst = stack.get_render_world(1)->bloom_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "bloom_set_enabled", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->bloom_set_enabled(stack.get_bool(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "bloom_set_weight", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->bloom_set_weight(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "bloom_set_intensity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->bloom_set_intensity(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "bloom_set_threshold", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->bloom_set_threshold(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "color_grading_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			ColorGradingDesc desc = {};
			desc.contrast = 1.0f;
			desc.saturation = 1.0f;
			desc.color_filter = COLOR4_WHITE;
			stack.push_id(stack.get_render_world(1)->color_grading_create(stack.get_unit(2), desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "color_grading_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->color_grading_destroy(stack.get_id(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "color_grading_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			ColorGradingId inst = stack.get_render_world(1)->color_grading_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "color_grading_set_enabled", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->color_grading_set_enabled(stack.get_bool(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "color_grading_set_exposure_bias", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->color_grading_set_exposure_bias(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "color_grading_set_contrast", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->color_grading_set_contrast(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "color_grading_set_saturation", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->color_grading_set_saturation(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "color_grading_set_color_filter", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->color_grading_set_color_filter(stack.get_color4(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "tonemap_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			TonemapDesc desc;
			stack.push_id(stack.get_render_world(1)->tonemap_create(stack.get_unit(2), desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "tonemap_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->tonemap_destroy(stack.get_id(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "tonemap_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			TonemapId inst = stack.get_render_world(1)->tonemap_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "tonemap_set_type", [](lua_State *L) {
			LuaStack stack(L);

			const char *name = stack.get_string(2);
			const TonemapType::Enum type = name_to_tonemap_type(name);
			LUA_ASSERT(type != TonemapType::COUNT, stack, "Unknown tonemap type: '%s'", name);

			stack.get_render_world(1)->tonemap_set_type(type);
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_create", [](lua_State *L){
			LuaStack stack(L, +1);
			VignetteDesc desc;
			stack.push_id(stack.get_render_world(1)->vignette_create(stack.get_unit(2), desc).i);
			return 1;
		});
	env.add_module_function("RenderWorld", "vignette_destroy", [](lua_State *L){
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_destroy(stack.get_id(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_instance", [](lua_State *L){
			LuaStack stack(L, +1);
			VignetteId inst = stack.get_render_world(1)->vignette_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("RenderWorld", "vignette_set_enabled", [](lua_State *L){
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_set_enabled(stack.get_bool(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_set_radius", [](lua_State *L){
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_set_radius(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_set_softness", [](lua_State *L){
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_set_softness(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_set_roundness", [](lua_State *L){
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_set_roundness(stack.get_float(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_set_color", [](lua_State *L){
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_set_color(stack.get_color4(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "vignette_set_center", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->vignette_set_center({ stack.get_float(2), stack.get_float(3) });
			return 0;
		});
	env.add_module_function("RenderWorld", "enable_debug_drawing", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->enable_debug_drawing(stack.get_bool(2));
			return 0;
		});
	env.add_module_function("RenderWorld", "selection", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_render_world(1)->selection(stack.get_unit(2), stack.get_bool(3));
			return 0;
		});

	env.add_module_function("PhysicsWorld", "actor_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			ActorId inst = stack.get_physics_world(1)->actor(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_destroy(stack.get_actor_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_world_position", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->actor_world_position(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_world_rotation", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_quaternion(stack.get_physics_world(1)->actor_world_rotation(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_world_pose", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_matrix4x4(stack.get_physics_world(1)->actor_world_pose(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_teleport_world_position", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_teleport_world_position(stack.get_actor_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_teleport_world_rotation", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_teleport_world_rotation(stack.get_actor_instance(2), stack.get_quaternion(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_teleport_world_pose", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_teleport_world_pose(stack.get_actor_instance(2), stack.get_matrix4x4(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_center_of_mass", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->actor_center_of_mass(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_enable_gravity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_enable_gravity(stack.get_actor_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_disable_gravity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_disable_gravity(stack.get_actor_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_enable_collision", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_enable_collision(stack.get_actor_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_disable_collision", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_disable_collision(stack.get_actor_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_set_collision_filter", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_set_collision_filter(stack.get_actor_instance(2), stack.get_string_id_32(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_set_kinematic", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_set_kinematic(stack.get_actor_instance(2), stack.get_bool(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_is_static", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->actor_is_static(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_is_dynamic", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->actor_is_dynamic(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_is_kinematic", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->actor_is_kinematic(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_is_nonkinematic", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->actor_is_nonkinematic(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_linear_damping", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->actor_linear_damping(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_set_linear_damping", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_set_linear_damping(stack.get_actor_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_angular_damping", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->actor_angular_damping(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_set_angular_damping", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_set_angular_damping(stack.get_actor_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_linear_velocity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->actor_linear_velocity(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_set_linear_velocity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_set_linear_velocity(stack.get_actor_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_angular_velocity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->actor_angular_velocity(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_set_angular_velocity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_set_angular_velocity(stack.get_actor_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_add_impulse", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_add_impulse(stack.get_actor_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_add_impulse_at", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_add_impulse_at(stack.get_actor_instance(2), stack.get_vector3(3), stack.get_vector3(4));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_add_torque_impulse", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_add_torque_impulse(stack.get_actor_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_push", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_push(stack.get_actor_instance(2), stack.get_vector3(3), stack.get_float(4));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_push_at", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_push_at(stack.get_actor_instance(2), stack.get_vector3(3), stack.get_float(4), stack.get_vector3(5));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_is_sleeping", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->actor_is_sleeping(stack.get_actor_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_wake_up", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_wake_up(stack.get_actor_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_debug_draw", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->actor_debug_draw(stack.get_actor_instance(2)
				, stack.get_debug_line(3)
				, stack.num_args() > 3 ? stack.get_color4(4) : COLOR4_ORANGE
				);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "actor_create_sphere", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Matrix4x4 local_tm = from_quaternion_translation(stack.get_quaternion(5), stack.get_vector3(4));
			stack.push_id(stack.get_physics_world(1)->actor_create_sphere(stack.get_unit(2), stack.get_float(3), local_tm).i);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_create_capsule", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Matrix4x4 local_tm = from_quaternion_translation(stack.get_quaternion(6), stack.get_vector3(5));
			stack.push_id(stack.get_physics_world(1)->actor_create_capsule(stack.get_unit(2), stack.get_float(3), stack.get_float(4), local_tm).i);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_create_box", [](lua_State *L) {
			LuaStack stack(L, +1);
			const Matrix4x4 local_tm = from_quaternion_translation(stack.get_quaternion(5), stack.get_vector3(4));
			stack.push_id(stack.get_physics_world(1)->actor_create_box(stack.get_unit(2), stack.get_vector3(3), local_tm).i);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "actor_set_collider_params", [](lua_State *L) {
			LuaStack stack(L);
			PhysicsWorld *pw = stack.get_physics_world(1);
			const ActorId actor = stack.get_actor_instance(2);
			LUA_ASSERT(stack.is_table(3), stack, "Expected table, got %s", lua_typename(L, stack.value_type(3)));

			lua_getfield(L, 3, "shape");
			const char *shape = stack.get_string(-1);
			lua_getfield(L, 3, "position");
			const Vector3 position = stack.get_vector3(-1);
			lua_getfield(L, 3, "rotation");
			const Quaternion rotation = stack.get_quaternion(-1);
			const Matrix4x4 local_tm = from_quaternion_translation(rotation, position);
			ColliderType::Enum shape_type = ColliderType::COUNT;
			Vector3 half_extents = VECTOR3_ZERO;
			f32 radius = 0.0f;
			f32 height = 0.0f;
			StringId64 mesh_resource;
			StringId32 geometry;

			if (strcmp(shape, "sphere") == 0) {
				shape_type = ColliderType::SPHERE;
				lua_getfield(L, 3, "radius");
				radius = stack.get_float(-1);
				stack.pop(1);
			} else if (strcmp(shape, "capsule") == 0) {
				shape_type = ColliderType::CAPSULE;
				lua_getfield(L, 3, "radius");
				radius = stack.get_float(-1);
				lua_getfield(L, 3, "height");
				height = stack.get_float(-1);
				stack.pop(2);
			} else if (strcmp(shape, "box") == 0) {
				shape_type = ColliderType::BOX;
				lua_getfield(L, 3, "half_extents");
				half_extents = stack.get_vector3(-1);
				stack.pop(1);
			} else if (strcmp(shape, "convex_hull") == 0 || strcmp(shape, "mesh") == 0) {
				shape_type = strcmp(shape, "convex_hull") == 0
					? ColliderType::CONVEX_HULL
					: ColliderType::MESH
					;
				lua_getfield(L, 3, "mesh_resource");
				mesh_resource = stack.get_resource_name(-1);
				lua_getfield(L, 3, "geometry");
				geometry = stack.get_string_id_32(-1);
				stack.pop(2);
			} else {
				luaL_error(L, "Unknown collider shape: '%s'", shape);
			}

			pw->actor_set_collider_params(actor
				, shape_type
				, half_extents
				, radius
				, height
				, mesh_resource
				, geometry
				, local_tm
				);
			stack.pop(3);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			MoverId inst = stack.get_physics_world(1)->mover(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			PhysicsWorld *pw = stack.get_physics_world(1);
			UnitId unit = stack.get_unit(2);

			MoverDesc desc;
			desc.capsule.height = stack.get_float(3);
			desc.capsule.radius = stack.get_float(4);
			desc.max_slope_angle = stack.get_float(5);
			desc.step_height = 0.5f;
			desc.collision_filter = stack.get_string_id_32(6);
			desc.center = VECTOR3_ZERO;

			stack.push_id(pw->mover_create(unit, &desc).i);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_destroy(stack.get_mover_instance(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_set_height", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_height(stack.get_mover_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_radius", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->mover_radius(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_set_radius", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_radius(stack.get_mover_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_max_slope_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->mover_max_slope_angle(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_set_max_slope_angle", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_max_slope_angle(stack.get_mover_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_step_height", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->mover_step_height(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_set_step_height", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_step_height(stack.get_mover_instance(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_set_collision_filter", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_collision_filter(stack.get_mover_instance(2), stack.get_string_id_32(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_position", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->mover_position(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_set_position", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_position(stack.get_mover_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_center", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->mover_center(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_set_center", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_set_center(stack.get_mover_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_move", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_move(stack.get_mover_instance(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "mover_collides_sides", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->mover_collides_sides(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_collides_up", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->mover_collides_up(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_collides_down", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_physics_world(1)->mover_collides_down(stack.get_mover_instance(2)));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_actor_colliding_down", [](lua_State *L) {
			LuaStack stack(L, +1);
			ActorId actor = stack.get_physics_world(1)->mover_actor_colliding_down(stack.get_mover_instance(2));
			if (is_valid(actor))
				stack.push_id(actor.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("PhysicsWorld", "mover_debug_draw", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->mover_debug_draw(stack.get_mover_instance(2)
				, stack.get_debug_line(3)
				, stack.num_args() > 3 ? stack.get_color4(4) : COLOR4_ORANGE
				);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			JointId inst = stack.get_physics_world(1)->joint_instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_destroy({ stack.get_id(2) });
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_create", [](lua_State *L) {
			LuaStack stack(L, +1);
			const JointType::Enum type = (JointType::Enum)stack.get_int(2);
			LUA_ASSERT(type < JointType::COUNT, stack, "Unknown joint type: %d", type);

			ActorId actor = { UINT32_MAX };
			ActorId other_actor = { UINT32_MAX };
			if (!stack.is_nil(3))
				actor = stack.get_actor_instance(3);
			const Matrix4x4 &pose = stack.get_matrix4x4(4);
			if (!stack.is_nil(5))
				other_actor = stack.get_actor_instance(5);
			const Matrix4x4 &other_pose = stack.get_matrix4x4(6);
			const bool enable_collisions = stack.get_bool(7);
			LUA_ASSERT(is_valid(actor) || is_valid(other_actor), stack, "Joint must have at least one actor");

			JointId joint = stack.get_physics_world(1)->joint_create(type, actor, pose, other_actor, other_pose, enable_collisions);
			if (is_valid(joint))
				stack.push_id(joint.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_set_break_force", [](lua_State *L) {
			LuaStack stack(L);
			const f32 force = stack.get_float(3);
			stack.get_physics_world(1)->joint_set_break_force({ stack.get_id(2) }, force == HUGE_VAL ? FLT_MAX : force);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_spring_params", [](lua_State *L) {
			LuaStack stack(L, +2);
			f32 stiffness;
			f32 damping;
			stack.get_physics_world(1)->joint_spring_params(stiffness, damping, { stack.get_id(2) });
			stack.push_float(stiffness);
			stack.push_float(damping);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_spring_set_params", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_spring_set_params({ stack.get_id(2) }, stack.get_float(3), stack.get_float(4));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->joint_hinge_angle({ stack.get_id(2) }));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_motor", [](lua_State *L) {
			LuaStack stack(L, +2);
			bool enabled;
			f32 max_motor_impulse;
			stack.get_physics_world(1)->joint_hinge_motor(enabled, max_motor_impulse, { stack.get_id(2) });
			stack.push_bool(enabled);
			stack.push_float(max_motor_impulse);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_set_motor", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_hinge_set_motor({ stack.get_id(2) }, stack.get_bool(3), stack.get_float(4));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_target_velocity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->joint_hinge_target_velocity({ stack.get_id(2) }));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_set_target_velocity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_hinge_set_target_velocity({ stack.get_id(2) }, stack.get_float(3));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_limits", [](lua_State *L) {
			LuaStack stack(L, +4);
			bool enabled;
			f32 lower_limit;
			f32 upper_limit;
			f32 bounciness;
			stack.get_physics_world(1)->joint_hinge_limits(enabled, lower_limit, upper_limit, bounciness, { stack.get_id(2) });
			stack.push_bool(enabled);
			stack.push_float(lower_limit);
			stack.push_float(upper_limit);
			stack.push_float(bounciness);
			return 4;
		});
	env.add_module_function("PhysicsWorld", "joint_hinge_set_limits", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_hinge_set_limits({ stack.get_id(2) }
				, stack.get_bool(3)
				, stack.get_float(4)
				, stack.get_float(5)
				, stack.get_float(6)
				);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_twist_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->joint_limb_twist_angle({ stack.get_id(2) }));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_swing_y_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->joint_limb_swing_y_angle({ stack.get_id(2) }));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_swing_z_angle", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(stack.get_physics_world(1)->joint_limb_swing_z_angle({ stack.get_id(2) }));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_motion", [](lua_State *L) {
			LuaStack stack(L, +3);
			D6Motion::Enum twist_motion;
			D6Motion::Enum swing_y_motion;
			D6Motion::Enum swing_z_motion;
			stack.get_physics_world(1)->joint_limb_motion(twist_motion, swing_y_motion, swing_z_motion, { stack.get_id(2) });
			stack.push_int(twist_motion);
			stack.push_int(swing_y_motion);
			stack.push_int(swing_z_motion);
			return 3;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_set_motion", [](lua_State *L) {
			LuaStack stack(L);
			const D6Motion::Enum twist_motion = (D6Motion::Enum)stack.get_int(3);
			const D6Motion::Enum swing_y_motion = (D6Motion::Enum)stack.get_int(4);
			const D6Motion::Enum swing_z_motion = (D6Motion::Enum)stack.get_int(5);
			LUA_ASSERT(twist_motion < D6Motion::COUNT, stack, "Unknown D6 motion: %d", twist_motion);
			LUA_ASSERT(swing_y_motion < D6Motion::COUNT, stack, "Unknown D6 motion: %d", swing_y_motion);
			LUA_ASSERT(swing_z_motion < D6Motion::COUNT, stack, "Unknown D6 motion: %d", swing_z_motion);
			stack.get_physics_world(1)->joint_limb_set_motion({ stack.get_id(2) }
				, twist_motion
				, swing_y_motion
				, swing_z_motion
				);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_twist_limit", [](lua_State *L) {
			LuaStack stack(L, +2);
			f32 lower_limit;
			f32 upper_limit;
			stack.get_physics_world(1)->joint_limb_twist_limit(lower_limit, upper_limit, { stack.get_id(2) });
			stack.push_float(lower_limit);
			stack.push_float(upper_limit);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_set_twist_limit", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_limb_set_twist_limit({ stack.get_id(2) }, stack.get_float(3), stack.get_float(4));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_swing_limit", [](lua_State *L) {
			LuaStack stack(L, +2);
			f32 y_limit;
			f32 z_limit;
			stack.get_physics_world(1)->joint_limb_swing_limit(y_limit, z_limit, { stack.get_id(2) });
			stack.push_float(y_limit);
			stack.push_float(z_limit);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_limb_set_swing_limit", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->joint_limb_set_swing_limit({ stack.get_id(2) }, stack.get_float(3), stack.get_float(4));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_linear_motion", [](lua_State *L) {
			LuaStack stack(L, +1);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			stack.push_int(stack.get_physics_world(1)->joint_d6_linear_motion({ stack.get_id(2) }, axis));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_linear_motion", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			const D6Motion::Enum motion = (D6Motion::Enum)stack.get_int(4);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			LUA_ASSERT(motion < D6Motion::COUNT, stack, "Unknown D6 motion: %d", motion);
			stack.get_physics_world(1)->joint_d6_set_linear_motion({ stack.get_id(2) }, axis, motion);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_angular_motion", [](lua_State *L) {
			LuaStack stack(L, +1);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			stack.push_int(stack.get_physics_world(1)->joint_d6_angular_motion({ stack.get_id(2) }, axis));
			return 1;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_angular_motion", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			const D6Motion::Enum motion = (D6Motion::Enum)stack.get_int(4);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			LUA_ASSERT(motion < D6Motion::COUNT, stack, "Unknown D6 motion: %d", motion);
			stack.get_physics_world(1)->joint_d6_set_angular_motion({ stack.get_id(2) }, axis, motion);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_linear_limit", [](lua_State *L) {
			LuaStack stack(L, +2);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			f32 lower;
			f32 upper;
			stack.get_physics_world(1)->joint_d6_linear_limit(lower, upper, { stack.get_id(2) }, axis);
			stack.push_float(lower);
			stack.push_float(upper);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_linear_limit", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			stack.get_physics_world(1)->joint_d6_set_linear_limit({ stack.get_id(2) }, axis, stack.get_float(4), stack.get_float(5));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_angular_limit", [](lua_State *L) {
			LuaStack stack(L, +2);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			f32 lower;
			f32 upper;
			stack.get_physics_world(1)->joint_d6_angular_limit(lower, upper, { stack.get_id(2) }, axis);
			stack.push_float(lower);
			stack.push_float(upper);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_angular_limit", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			stack.get_physics_world(1)->joint_d6_set_angular_limit({ stack.get_id(2) }, axis, stack.get_float(4), stack.get_float(5));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_motor", [](lua_State *L) {
			LuaStack stack(L, +4);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			D6MotorMode::Enum linear_motor;
			D6MotorMode::Enum angular_motor;
			f32 linear_max_force;
			f32 angular_max_force;
			stack.get_physics_world(1)->joint_d6_motor(linear_motor, linear_max_force, angular_motor, angular_max_force, { stack.get_id(2) }, axis);
			stack.push_int(linear_motor);
			stack.push_float(linear_max_force);
			stack.push_int(angular_motor);
			stack.push_float(angular_max_force);
			return 4;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_motor", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			const D6MotorMode::Enum linear_motor = (D6MotorMode::Enum)stack.get_int(4);
			const D6MotorMode::Enum angular_motor = (D6MotorMode::Enum)stack.get_int(6);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			LUA_ASSERT(linear_motor < D6MotorMode::COUNT, stack, "Unknown D6 motor: %d", linear_motor);
			LUA_ASSERT(angular_motor < D6MotorMode::COUNT, stack, "Unknown D6 motor: %d", angular_motor);
			stack.get_physics_world(1)->joint_d6_set_motor({ stack.get_id(2) }
				, axis
				, linear_motor
				, stack.get_float(5)
				, angular_motor
				, stack.get_float(7)
				);
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_target_velocity", [](lua_State *L) {
			LuaStack stack(L, +2);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			f32 linear;
			f32 angular;
			stack.get_physics_world(1)->joint_d6_target_velocity(linear, angular, { stack.get_id(2) }, axis);
			stack.push_float(linear);
			stack.push_float(angular);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_target_velocity", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			stack.get_physics_world(1)->joint_d6_set_target_velocity({ stack.get_id(2) }, axis, stack.get_float(4), stack.get_float(5));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_target_position", [](lua_State *L) {
			LuaStack stack(L, +2);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			f32 linear;
			f32 angular;
			stack.get_physics_world(1)->joint_d6_target_position(linear, angular, { stack.get_id(2) }, axis);
			stack.push_float(linear);
			stack.push_float(angular);
			return 2;
		});
	env.add_module_function("PhysicsWorld", "joint_d6_set_target_position", [](lua_State *L) {
			LuaStack stack(L);
			const D6Axis::Enum axis = (D6Axis::Enum)stack.get_int(3);
			LUA_ASSERT(axis < D6Axis::COUNT, stack, "Unknown D6 axis: %d", axis);
			stack.get_physics_world(1)->joint_d6_set_target_position({ stack.get_id(2) }, axis, stack.get_float(4), stack.get_float(5));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "gravity", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_vector3(stack.get_physics_world(1)->gravity());
			return 1;
		});
	env.add_module_function("PhysicsWorld", "set_gravity", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->set_gravity(stack.get_vector3(2));
			return 0;
		});
	env.add_module_function("PhysicsWorld", "cast_ray", [](lua_State *L) {
			LuaStack stack(L, INT_MAX);

			RaycastHit hit;
			if (stack.get_physics_world(1)->cast_ray(hit
				, stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_float(4)
				)) {
				stack.push_bool(true);
				stack.push_vector3(hit.position);
				stack.push_vector3(hit.normal);
				stack.push_float(hit.time);
				stack.push_unit(hit.unit);
				stack.push_id(hit.actor.i);
				return 6;
			}

			stack.push_bool(false);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "cast_ray_all", [](lua_State *L) {
			LuaStack stack(L, +1);

			TempAllocator1024 ta;
			Array<RaycastHit> hits(ta);
			if (stack.get_physics_world(1)->cast_ray_all(hits
				, stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_float(4)
				)) {
				const u32 num_hits = array::size(hits);

				stack.push_table(num_hits);
				for (u32 i = 0; i < num_hits; ++i) {
					stack.push_key_begin(i + 1);
					stack.push_table();
					{
						stack.push_key_begin(1);
						stack.push_vector3(hits[i].position);
						stack.push_key_end();

						stack.push_key_begin(2);
						stack.push_vector3(hits[i].normal);
						stack.push_key_end();

						stack.push_key_begin(3);
						stack.push_float(hits[i].time);
						stack.push_key_end();

						stack.push_key_begin(4);
						stack.push_unit(hits[i].unit);
						stack.push_key_end();

						stack.push_key_begin(5);
						stack.push_id(hits[i].actor.i);
						stack.push_key_end();
					}
					stack.push_key_end();
				}
			}

			return 1;
		});
	env.add_module_function("PhysicsWorld", "cast_sphere", [](lua_State *L) {
			LuaStack stack(L, INT_MAX);

			RaycastHit hit;
			if (stack.get_physics_world(1)->cast_sphere(hit
				, stack.get_vector3(2)
				, stack.get_float(3)
				, stack.get_vector3(4)
				, stack.get_float(5)
				)) {
				stack.push_bool(true);
				stack.push_vector3(hit.position);
				stack.push_vector3(hit.normal);
				stack.push_float(hit.time);
				stack.push_unit(hit.unit);
				stack.push_id(hit.actor.i);
				return 6;
			}

			stack.push_bool(false);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "cast_box", [](lua_State *L) {
			LuaStack stack(L, INT_MAX);

			RaycastHit hit;
			if (stack.get_physics_world(1)->cast_box(hit
				, stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_vector3(4)
				, stack.get_float(5)
				)) {
				stack.push_bool(true);
				stack.push_vector3(hit.position);
				stack.push_vector3(hit.normal);
				stack.push_float(hit.time);
				stack.push_unit(hit.unit);
				stack.push_id(hit.actor.i);
				return 6;
			}

			stack.push_bool(false);
			return 1;
		});
	env.add_module_function("PhysicsWorld", "enable_debug_drawing", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_physics_world(1)->enable_debug_drawing(stack.get_bool(2));
			return 0;
		});
	env.add_module_metafunction("PhysicsWorld", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			PhysicsWorld *pw = stack.get_physics_world(1);
			stack.push_fstring("PhysicsWorld (%p)", pw);
			return 1;
		});

	env.add_module_function("SoundWorld", "stop_all", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_sound_world(1)->stop_all();
			return 0;
		});
	env.add_module_function("SoundWorld", "pause_all", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_sound_world(1)->pause_all();
			return 0;
		});
	env.add_module_function("SoundWorld", "resume_all", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_sound_world(1)->resume_all();
			return 0;
		});
	env.add_module_function("SoundWorld", "is_playing", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_sound_world(1)->is_playing(stack.get_sound_instance_id(2)));
			return 1;
		});
	env.add_module_function("SoundWorld", "set_group_volume", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_sound_world(1)->set_group_volume(stack.get_string_id_32(2), stack.get_float(3));
			return 0;
		});
	env.add_module_metafunction("SoundWorld", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			SoundWorld *sw = stack.get_sound_world(1);
			stack.push_fstring("SoundWorld (%p)", sw);
			return 1;
		});

	env.add_module_function("AnimationStateMachine", "create", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_id(stack.get_animation_state_machine(1)->create(stack.get_unit(2), { stack.get_resource_name(3) }).i);
			return 1;
		});
	env.add_module_function("AnimationStateMachine", "destroy", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_animation_state_machine(1)->destroy(stack.get_state_machine_instance(2));
			return 0;
		});
	env.add_module_function("AnimationStateMachine", "instance", [](lua_State *L) {
			LuaStack stack(L, +1);
			StateMachineId inst = stack.get_animation_state_machine(1)->instance(stack.get_unit(2));
			if (is_valid(inst))
				stack.push_id(inst.i);
			else
				stack.push_nil();
			return 1;
		});
	env.add_module_function("AnimationStateMachine", "trigger", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_animation_state_machine(1)->trigger(stack.get_state_machine_instance(2)
				, stack.get_string_id_32(3)
				);
			return 0;
		});
	env.add_module_function("AnimationStateMachine", "variable_id", [](lua_State *L) {
			LuaStack stack(L, +1);
			u32 variable_id = stack.get_animation_state_machine(1)->variable_id(stack.get_state_machine_instance(2)
				, stack.get_string_id_32(3)
				);
			if (variable_id == UINT32_MAX)
				stack.push_nil();
			else
				stack.push_id(variable_id);
			return 1;
		});
	env.add_module_function("AnimationStateMachine", "variable", [](lua_State *L) {
			LuaStack stack(L, +1);
			const float v = stack.get_animation_state_machine(1)->variable(stack.get_state_machine_instance(2)
				, stack.get_id(3)
				);
			stack.push_float(v);
			return 1;
		});
	env.add_module_function("AnimationStateMachine", "set_variable", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_animation_state_machine(1)->set_variable(stack.get_state_machine_instance(2)
				, stack.get_id(3)
				, stack.get_float(4)
				);
			return 0;
		});
	env.add_module_function("AnimationStateMachine", "set_state_machine", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_animation_state_machine(1)->set_state_machine(stack.get_state_machine_instance(2)
				, stack.get_resource_name(3)
				);
			return 0;
		});

	env.add_module_function("Device", "argv", [](lua_State *L) {
			LuaStack stack(L, +1);
			const int argc = device()->argc();
			const char **argv = device()->argv();
			stack.push_table(argc);
			for (int i = 0; i < argc; ++i) {
				stack.push_key_begin(i + 1);
				stack.push_string(argv[i]);
				stack.push_key_end();
			}
			return 1;
		});
	env.add_module_function("Device", "platform", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string(CROWN_PLATFORM_NAME);
			return 1;
		});
	env.add_module_function("Device", "architecture", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string(CROWN_ARCH_NAME);
			return 1;
		});
	env.add_module_function("Device", "version", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string(CROWN_VERSION);
			return 1;
		});
	env.add_module_function("Device", "build", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string(CROWN_BUILD_NAME);
			return 1;
		});
	env.add_module_function("Device", "quit", [](lua_State * L) {
			LuaStack stack(L);
			if (stack.num_args() > 0)
				device()->quit(stack.get_int(1));
			else
				device()->quit();
			return 0;
		});
	env.add_module_function("Device", "open_uri", [](lua_State *L) {
			LuaStack stack(L);
			device()->open_uri(stack.get_string(1));
			return 0;
		});
	env.add_module_function("Device", "resolution", [](lua_State *L) {
			LuaStack stack(L, +2);
			u16 w, h;
			device()->resolution(w, h);
			stack.push_int(w);
			stack.push_int(h);
			return 2;
		});
	env.add_module_function("Device", "target_frame_rate", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_int(device()->target_frame_rate());
			return 1;
		});
	env.add_module_function("Device", "frame_delta_time", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_float(device()->frame_delta_time());
			return 1;
		});
	env.add_module_function("Device", "set_render_scale", [](lua_State *L) {
			const f64 scale = luaL_checknumber(L, 1);
			luaL_argcheck(L, scale >= 0.25 && scale <= 1.0, 1, "render scale must be between 0.25 and 1");
			device()->set_render_scale(f32(scale));
			return 0;
		});
	env.add_module_function("Device", "create_world", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(device()->create_world());
			return 1;
		});
	env.add_module_function("Device", "destroy_world", [](lua_State *L) {
			LuaStack stack(L);
			device()->destroy_world(*stack.get_world(1));
			return 0;
		});
	env.add_module_function("Device", "render", [](lua_State *L) {
			LuaStack stack(L);
			device()->render(*stack.get_world(1), stack.get_unit(2));
			return 0;
		});
	env.add_module_function("Device", "create_resource_package", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(device()->create_resource_package(stack.get_resource_name(1)));
			return 1;
		});
	env.add_module_function("Device", "destroy_resource_package", [](lua_State *L) {
			LuaStack stack(L);
			device()->destroy_resource_package(*stack.get_resource_package(1));
			return 0;
		});
	env.add_module_function("Device", "console_send", [](lua_State *L) {
			LuaStack stack(L);
			LUA_ASSERT(stack.is_table(1), stack, "Table expected");

			StringStream json(default_allocator());
			lua_dump_table(L, 1, json);

			console_server()->broadcast(string_stream::c_str(json));
			return 0;
		});
	env.add_module_function("Device", "execute_console_command", [](lua_State *L) {
			const int argc = lua_gettop(L);

			// Validate before allocating as Lua errors can bypass destructors.
			luaL_checktype(L, 1, LUA_TSTRING);
			luaL_argcheck(L, lua_objlen(L, 1) != 0, 1, "empty command name");
			for (int i = 1; i <= argc; ++i) {
				size_t len;
				const char *str = luaL_checklstring(L, i, &len);
				luaL_argcheck(L, memchr(str, '\0', len) == NULL, i, "embedded NUL");
			}

			TempAllocator1024 ta;
			Array<const char *> argv(ta);
			array::resize(argv, argc);
			for (int i = 0; i < argc; ++i)
				argv[i] = lua_tostring(L, i + 1);

			const char *err = console_server()->execute_command(argc, array::begin(argv));
			if (err != NULL)
				loge(LUA, "%s", err);
			return 0;
		});
	env.add_module_function("Device", "can_get", [](lua_State *L) {
			LuaStack stack(L, +1);
			const StringId64 type(stack.get_string(1));
			stack.push_bool(device()->_resource_manager->can_get(type, stack.get_resource_name(2)));
			return 1;
		});
	env.add_module_function("Device", "enable_resource_autoload", [](lua_State *L) {
			LuaStack stack(L);
			device()->_resource_manager->enable_autoload(stack.get_bool(1));
			return 0;
		});
	env.add_module_function("Device", "scoped_autoload_begin", [](lua_State *L) {
			CE_UNUSED(L);
			device()->_resource_manager->scoped_autoload_begin();
			return 0;
		});
	env.add_module_function("Device", "scoped_autoload_end", [](lua_State *L) {
			CE_UNUSED(L);
			device()->_resource_manager->scoped_autoload_end();
			return 0;
		});
	env.add_module_function("Device", "temp_count", [](lua_State *L) {
			LuaStack stack(L, +3);
			u32 nv;
			u32 nq;
			u32 nm;
			device()->_lua_environment->temp_count(nv, nq, nm);
			stack.push_int(nv);
			stack.push_int(nq);
			stack.push_int(nm);
			return 3;
		});
	env.add_module_function("Device", "set_temp_count", [](lua_State *L) {
			LuaStack stack(L);
			u32 nv = stack.get_int(1);
			u32 nq = stack.get_int(2);
			u32 nm = stack.get_int(3);
			device()->_lua_environment->set_temp_count(nv, nq, nm);
			return 0;
		});
	env.add_module_function("Device", "guid", [](lua_State *L) {
			LuaStack stack(L, +1);
			Guid guid = guid::new_guid();
			char buf[37];
			guid::to_string(buf, sizeof(buf), guid);
			stack.push_string(buf);
			return 1;
		});
#if CROWN_DEBUG || CROWN_DEVELOPMENT
	env.add_module_function("Device", "screenshot", [](lua_State *L) {
			LuaStack stack(L);
			device()->screenshot(stack.get_string(1));
			return 0;
		});
#endif
	env.add_module_function("Device", "set_timestep_policy", [](lua_State *L) {
			LuaStack stack(L);
			StringId32 policy_name = stack.get_string_id_32(1);
			TimestepPolicy::Enum policy = name_to_timestep_policy(policy_name);
			LUA_ASSERT(policy != TimestepPolicy::COUNT, stack, "Unknown timestep policy");
			device()->set_timestep_policy(policy);
			return 0;
		});
	env.add_module_function("Device", "set_timestep_smoothing", [](lua_State *L) {
			LuaStack stack(L);
			device()->set_timestep_smoothing(stack.get_int(1)
				, stack.get_int(2)
				, stack.get_float(3)
				);
			return 0;
		});
	env.add_module_function("Device", "string_id", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string_id(StringId32(stack.get_string(1)));
			return 1;
		});
	env.add_module_function("Device", "user_agent", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string(device()->user_agent());
			return 1;
		});

	env.add_module_function("Http", "get", [](lua_State *L) {
			LuaStack stack(L, +1);
			const f32 timeout = stack.num_args() > 1 && !stack.is_nil(2) ? stack.get_float(2) : 10.0f;
			stack.push_id(http::get(stack.get_string(1), (u32)fceil(timeout * 1000.0f)));
			return 1;
		});
	env.add_module_function("Http", "post", [](lua_State *L) {
			LuaStack stack(L, +1);
			const char *url = stack.get_string(1);
			const char *content_type = stack.get_string(2);
			const f32 timeout = stack.num_args() > 3 && !stack.is_nil(4) ? stack.get_float(4) : 10.0f;
			size_t size;
			const char *bytes = luaL_checklstring(L, 3, &size);
			LUA_ASSERT(size <= UINT32_MAX / 2, stack, "HTTP body is too large");

			stack.push_id(http::post(url
				, content_type
				, StringView(bytes, (u32)size)
				, (u32)fceil(timeout * 1000.0f)
				));
			return 1;
		});
	env.add_module_function("Http", "close", [](lua_State *L) {
			LuaStack stack(L);
			http::close(stack.get_id(1));
			return 0;
		});
	env.add_module_function("Http", "status", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_int(http::status(stack.get_id(1)));
			return 1;
		});
	env.add_module_function("Http", "error", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_string(http::error(stack.get_id(1)));
			return 1;
		});
	env.add_module_function("Http", "response", [](lua_State *L) {
			LuaStack stack(L, +1);
			u32 code;
			StringView reason;
			const HttpHeader *headers;
			u32 num_headers;
			StringView body;
			if (!http::response(code, reason, headers, num_headers, body, stack.get_id(1))) {
				stack.push_nil();
				return 1;
			}

			stack.push_table(0, 4);
			stack.push_key_begin("status_code");
			stack.push_int(code);
			stack.push_key_end();
			stack.push_key_begin("reason_phrase");
			stack.push_lstring(reason.length() == 0 ? "" : reason.data(), reason.length());
			stack.push_key_end();
			stack.push_key_begin("headers");
			stack.push_table(num_headers, 0);
			for (u32 ii = 0; ii < num_headers; ++ii) {
				stack.push_key_begin(ii + 1);
				stack.push_table(0, 2);
				stack.push_key_begin("name");
				stack.push_lstring(headers[ii].name.data(), headers[ii].name.length());
				stack.push_key_end();
				stack.push_key_begin("value");
				stack.push_lstring(headers[ii].value.data(), headers[ii].value.length());
				stack.push_key_end();
				stack.push_key_end();
			}
			stack.push_key_end();
			stack.push_key_begin("body");
			stack.push_lstring(body.length() == 0 ? "" : body.data(), body.length());
			stack.push_key_end();
			return 1;
		});

	env.add_module_function("SaveGame", "save", [](lua_State *L) {
			LuaStack stack(L, +1);
			LUA_ASSERT(stack.is_table(2), stack, "Table expected");

			StringStream sjson(default_allocator());
			lua_save_data_write_root_table(L, 2, sjson);

			stack.push_id(save_game::save(stack.get_string(1), array::begin(sjson), array::size(sjson)));
			return 1;
		});
	env.add_module_function("SaveGame", "load", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_id(save_game::load(stack.get_string(1)));
			return 1;
		});
	env.add_module_function("SaveGame", "status", [](lua_State *L) {
			LuaStack stack(L, +1);
			const u32 request = stack.get_id(1);
			const SaveStatus st = save_game::status(request);
			s32 error = st.done ? st.error : SaveError::SUCCESS;

			stack.push_table(0, 4);
			const int status_table = lua_gettop(L);

			stack.push_key_begin("done");
			stack.push_bool(st.done);
			stack.push_key_end();

			stack.push_key_begin("progress");
			stack.push_float(st.progress);
			stack.push_key_end();

			if (st.done && error == SaveError::SUCCESS && st.data != NULL) {
				stack.push_key_begin("data");
				if (lua_save_data_push_table(L, st.data))
					stack.push_key_end();
				else {
					lua_settop(L, status_table);
					error = SaveError::CORRUPTED;
				}
			}

			if (st.done && error != SaveError::SUCCESS) {
				stack.push_key_begin("error");
				stack.push_int(error);
				stack.push_key_end();
			}

			return 1;
		});
	env.add_module_function("SaveGame", "free", [](lua_State *L) {
			LuaStack stack(L);
			const u32 request = stack.get_id(1);
			const SaveStatus st = save_game::status(request);
			if (!st.done)
				return 0;

			save_game::free(request);
			return 0;
		});

	env.add_module_function("Profiler", "enter_scope", [](lua_State *L) {
			LuaStack stack(L);
			profiler::enter_profile_scope(stack.get_string(1));
			return 0;
		});
	env.add_module_function("Profiler", "leave_scope", [](lua_State *L) {
			LuaStack stack(L);
			profiler::leave_profile_scope();
			return 0;
		});
	env.add_module_function("Profiler", "record", [](lua_State *L) {
			LuaStack stack(L);

			const char *name = stack.get_string(1);

			if (stack.is_number(2))
				profiler::record_float(name, stack.get_float(2));
			else
				profiler::record_vector3(name, stack.get_vector3(2));

			return 0;
		});

	env.add_module_function("DebugLine", "add_line", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_debug_line(1)->add_line(stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_color4(4)
				);
			return 0;
		});
	env.add_module_function("DebugLine", "add_axes", [](lua_State *L) {
			LuaStack stack(L);
			const f32 len = stack.num_args() == 3
				? stack.get_float(3)
				: 1.0f
				;
			stack.get_debug_line(1)->add_axes(stack.get_matrix4x4(2), len);
			return 0;
		});
	env.add_module_function("DebugLine", "add_arc", [](lua_State *L) {
			LuaStack stack(L);
			const u32 segments = stack.num_args() >= 7
				? stack.get_int(7)
				: DebugLine::NUM_SEGMENTS
				;
			stack.get_debug_line(1)->add_arc(stack.get_vector3(2)
				, stack.get_float(3)
				, stack.get_vector3(4)
				, stack.get_vector3(5)
				, stack.get_color4(6)
				, segments
				);
			return 0;
		});
	env.add_module_function("DebugLine", "add_circle", [](lua_State *L) {
			LuaStack stack(L);
			const u32 segments = stack.num_args() >= 6
				? stack.get_int(6)
				: DebugLine::NUM_SEGMENTS
				;
			stack.get_debug_line(1)->add_circle(stack.get_vector3(2)
				, stack.get_float(3)
				, stack.get_vector3(4)
				, stack.get_color4(5)
				, segments
				);
			return 0;
		});
	env.add_module_function("DebugLine", "add_cone", [](lua_State *L) {
			LuaStack stack(L);
			const u32 segments = stack.num_args() >= 6
				? stack.get_int(6)
				: DebugLine::NUM_SEGMENTS
				;
			const u32 rays = stack.num_args() >= 7
				? stack.get_int(7)
				: DebugLine::NUM_SEGMENTS
				;
			stack.get_debug_line(1)->add_cone(stack.get_vector3(2)
				, stack.get_vector3(3)
				, stack.get_float(4)
				, stack.get_color4(5)
				, segments
				, rays
				);
			return 0;
		});
	env.add_module_function("DebugLine", "add_sphere", [](lua_State *L) {
			LuaStack stack(L);
			const u32 segments = stack.num_args() >= 5
				? stack.get_int(5)
				: DebugLine::NUM_SEGMENTS
				;
			stack.get_debug_line(1)->add_sphere(stack.get_vector3(2)
				, stack.get_float(3)
				, stack.get_color4(4)
				, segments
				);
			return 0;
		});
	env.add_module_function("DebugLine", "add_obb", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_debug_line(1)->add_obb(stack.get_matrix4x4(2)
				, stack.get_vector3(3)
				, stack.get_color4(4)
				);
			return 0;
		});
	env.add_module_function("DebugLine", "add_frustum", [](lua_State *L) {
			LuaStack stack(L);
			Frustum f;
			frustum::from_matrix(f, stack.get_matrix4x4(2));
			stack.get_debug_line(1)->add_frustum(f, stack.get_color4(3));
			return 0;
		});
	env.add_module_function("DebugLine", "reset", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_debug_line(1)->reset();
			return 0;
		});
	env.add_module_function("DebugLine", "submit", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_debug_line(1)->submit();
			return 0;
		});
	env.add_module_metafunction("DebugLine", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_fstring("DebugLine (%p)", stack.get_debug_line(1));
			return 1;
		});

	env.add_module_function("ResourcePackage", "load", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_resource_package(1)->load();
			return 0;
		});
	env.add_module_function("ResourcePackage", "unload", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_resource_package(1)->unload();
			return 0;
		});
	env.add_module_function("ResourcePackage", "flush", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_resource_package(1)->flush();
			return 0;
		});
	env.add_module_function("ResourcePackage", "has_loaded", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_bool(stack.get_resource_package(1)->has_loaded());
			return 1;
		});
	env.add_module_metafunction("ResourcePackage", "__tostring", [](lua_State *L) {
			LuaStack stack(L, +1);
			ResourcePackage *package = stack.get_resource_package(1);
			stack.push_fstring("ResourcePackage (%p)", package);
			return 1;
		});

	env.add_module_function("Material", "set_float", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_material(1)->set_float(stack.get_string_id_32(2), stack.get_float(3));
			return 0;
		});
	env.add_module_function("Material", "set_vector2", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_material(1)->set_vector2(stack.get_string_id_32(2), stack.get_vector2(3));
			return 0;
		});
	env.add_module_function("Material", "set_vector3", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_material(1)->set_vector3(stack.get_string_id_32(2), stack.get_vector3(3));
			return 0;
		});
	env.add_module_function("Material", "set_vector4", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_material(1)->set_vector4(stack.get_string_id_32(2), stack.get_vector4(3));
			return 0;
		});
	env.add_module_function("Material", "set_matrix4x4", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_material(1)->set_matrix4x4(stack.get_string_id_32(2), stack.get_matrix4x4(3));
			return 0;
		});
	env.add_module_function("Material", "set_texture", material_set_texture);

	env.add_module_function("Gui", "move", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->move(stack.get_vector2(2));
			return 0;
		});
	env.add_module_function("Gui", "triangle", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->triangle(stack.get_vector2(2)
				, stack.get_vector2(3)
				, stack.get_vector2(4)
				, stack.num_args() > 4 ? stack.get_color4(5) : COLOR4_WHITE
				, stack.num_args() > 5 ? stack.get_float(6) : 0.0f
				);
			return 0;
		});
	env.add_module_function("Gui", "triangle_3d", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->triangle_3d(stack.get_matrix4x4(2)
				, stack.get_vector3(3)
				, stack.get_vector3(4)
				, stack.get_vector3(5)
				, stack.num_args() > 5 ? stack.get_color4(6) : COLOR4_WHITE
				, stack.num_args() > 6 ? stack.get_float(7) : 0.0f
				);
			return 0;
		});
	env.add_module_function("Gui", "rect", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->rect(stack.get_vector3(2)
				, stack.get_vector2(3)
				, stack.num_args() > 3 ? stack.get_color4(4) : COLOR4_WHITE
				);
			return 0;
		});
	env.add_module_function("Gui", "rect_3d", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->rect_3d(stack.get_matrix4x4(2)
				, stack.get_vector3(3)
				, stack.get_vector2(4)
				, stack.num_args() > 4 ? stack.get_color4(5) : COLOR4_WHITE
				, stack.num_args() > 5 ? stack.get_float(6) : 0.0f
				);
			return 0;
		});
	env.add_module_function("Gui", "image", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->image(stack.get_vector3(2)
				, stack.get_vector2(3)
				, stack.get_resource_name(4)
				, stack.num_args() > 4 ? stack.get_color4(5) : COLOR4_WHITE
				);
			return 0;
		});
	env.add_module_function("Gui", "image_3d", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->image_3d(stack.get_matrix4x4(2)
				, stack.get_vector3(3)
				, stack.get_vector2(4)
				, stack.get_resource_name(5)
				, stack.num_args() > 5 ? stack.get_color4(6) : COLOR4_WHITE
				, stack.num_args() > 6 ? stack.get_float(7) : 0.0f
				);
			return 0;
		});
	env.add_module_function("Gui", "image_uv", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->image_uv(stack.get_vector3(2)
				, stack.get_vector2(3)
				, stack.get_vector2(4)
				, stack.get_vector2(5)
				, stack.get_resource_name(6)
				, stack.num_args() > 6 ? stack.get_color4(7) : COLOR4_WHITE
				);
			return 0;
		});
	env.add_module_function("Gui", "image_3d_uv", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->image_3d_uv(stack.get_matrix4x4(2)
				, stack.get_vector3(3)
				, stack.get_vector2(4)
				, stack.get_vector2(5)
				, stack.get_vector2(6)
				, stack.get_resource_name(7)
				, stack.num_args() > 7 ? stack.get_color4(8) : COLOR4_WHITE
				, stack.num_args() > 8 ? stack.get_float(9) : 0.0f
				);
			return 0;
		});
	env.add_module_function("Gui", "text", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->text(stack.get_vector3(2)
				, stack.get_int(3)
				, stack.get_string(4)
				, stack.get_resource_name(5)
				, stack.num_args() > 5 ? stack.get_resource_name(6) : stack.get_resource_name(5)
				, stack.num_args() > 6 ? stack.get_color4(7) : COLOR4_WHITE
				);
			return 0;
		});
	env.add_module_function("Gui", "text_extents", [](lua_State *L) {
			LuaStack stack(L, +3);
			Vector2 box_min;
			Vector2 box_max;
			Vector2 e = stack.get_gui(1)->text_extents(box_min
				, box_max
				, stack.get_int(2)
				, stack.get_string(3)
				, stack.get_resource_name(4)
				);
			stack.push_vector2(e);
			stack.push_vector2(box_min);
			stack.push_vector2(box_max);
			return 3;
		});
	env.add_module_function("Gui", "text_3d", [](lua_State *L) {
			LuaStack stack(L);
			stack.get_gui(1)->text_3d(stack.get_matrix4x4(2)
				, stack.get_vector3(3)
				, stack.get_int(4)
				, stack.get_string(5)
				, stack.get_resource_name(6)
				, stack.num_args() > 6 ? stack.get_resource_name(7) : stack.get_resource_name(6)
				, stack.num_args() > 7 ? stack.get_color4(8) : COLOR4_WHITE
				, stack.num_args() > 8 ? stack.get_float(9) : 0.0f
				);
			return 0;
		});
	env.add_module_function("Gui", "material", [](lua_State *L) {
			LuaStack stack(L, +1);
			stack.push_pointer(stack.get_gui(1)->material(stack.get_resource_name(2)));
			return 1;
		});

	if (!device()->_options._headless) {
		env.add_module_function("Display", "modes", [](lua_State *L) {
				LuaStack stack(L, +1);
				TempAllocator1024 ta;
				Array<DisplayMode> modes(ta);
				device()->_display->modes(modes);
				stack.push_table(array::size(modes));
				for (u32 i = 0; i < array::size(modes); ++i) {
					stack.push_key_begin(i + 1);
					stack.push_table(3);
					{
						stack.push_key_begin("id");
						stack.push_int(modes[i].id);
						stack.push_key_end();

						stack.push_key_begin("width");
						stack.push_int(modes[i].width);
						stack.push_key_end();

						stack.push_key_begin("height");
						stack.push_int(modes[i].height);
						stack.push_key_end();
					}
					stack.push_key_end();
				}
				return 1;
			});
		env.add_module_function("Display", "set_mode", [](lua_State *L) {
				LuaStack stack(L);
				device()->_display->set_mode(stack.get_int(1));
				return 0;
			});
	}

	if (!device()->_options._headless) {
		env.add_module_function("Window", "show", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->show();
				return 0;
			});
		env.add_module_function("Window", "hide", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->hide();
				return 0;
			});
		env.add_module_function("Window", "resize", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->resize(stack.get_int(1), stack.get_int(2));
				return 0;
			});
		env.add_module_function("Window", "move", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->move(stack.get_int(1), stack.get_int(2));
				return 0;
			});
		env.add_module_function("Window", "minimize", [](lua_State * /*L*/) {
				device()->_window->minimize();
				return 0;
			});
		env.add_module_function("Window", "maximize", [](lua_State * /*L*/) {
				device()->_window->maximize();
				return 0;
			});
		env.add_module_function("Window", "restore", [](lua_State * /*L*/) {
				device()->_window->restore();
				return 0;
			});
		env.add_module_function("Window", "title", [](lua_State *L) {
				LuaStack stack(L, +1);
				stack.push_string(device()->_window->title());
				return 1;
			});
		env.add_module_function("Window", "set_title", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->set_title(stack.get_string(1));
				return 0;
			});
		env.add_module_function("Window", "show_cursor", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->show_cursor(stack.get_bool(1));
				return 0;
			});
		env.add_module_function("Window", "pixel_density", [](lua_State *L) {
				LuaStack stack(L, +1);
				stack.push_float(device()->_window->pixel_density());
				return 1;
			});
		env.add_module_function("Window", "is_fullscreen", [](lua_State *L) {
				LuaStack stack(L, +1);
				stack.push_bool(device()->_window->is_fullscreen());
				return 1;
			});
		env.add_module_function("Window", "has_focus", [](lua_State *L) {
				LuaStack stack(L, +1);
				stack.push_bool(device()->_window->has_focus());
				return 1;
			});
		env.add_module_function("Window", "set_fullscreen", [](lua_State *L) {
				LuaStack stack(L);
				device()->_window->set_fullscreen(stack.get_bool(1));
				return 0;
			});
		env.add_module_function("Window", "set_cursor", [](lua_State *L) {
				LuaStack stack(L);
				const char *name = stack.get_string(1);
				const MouseCursor::Enum mc = name_to_mouse_cursor(name);
				LUA_ASSERT(mc != MouseCursor::COUNT, stack, "Unknown mouse cursor: '%s'", name);
				device()->_window->set_cursor(mc);
				return 0;
			});
		env.add_module_function("Window", "cursor_mode", [](lua_State *L) {
				LuaStack stack(L, +1);
				stack.push_string(s_mode[device()->_window->cursor_mode()].name);
				return 1;
			});
		env.add_module_function("Window", "set_cursor_mode", [](lua_State *L) {
				LuaStack stack(L, +1);
				const char *name = stack.get_string(1);
				const CursorMode::Enum cm = name_to_cursor_mode(name);
				LUA_ASSERT(cm != CursorMode::COUNT, stack, "Unknown cursor mode: '%s'", name);
				stack.push_bool(device()->_window->set_cursor_mode(cm));
				return 1;
			});
	}

	if (device()->_input_manager != NULL) {
		env.add_module_function("Input", "events", [](lua_State *L) {
				LuaStack stack(L, +1);
				InputEvent *events = array::begin(device()->_input_manager->_events);
				u32 num_events = array::size(device()->_input_manager->_events);

				stack.push_table(num_events);
				for (u32 i = 0; i < num_events; ++i) {
					stack.push_key_begin(i + 1);
					stack.push_table(4);
					{
						stack.push_key_begin("id");
						stack.push_int(events[i].id);
						stack.push_key_end();

						stack.push_key_begin("type");
						stack.push_int(events[i].type);
						stack.push_key_end();

						if (events[i].type == InputEventType::AXIS_CHANGED) {
							stack.push_key_begin("value");
							stack.push_vector3(events[i].value);
							stack.push_key_end();
						}

						stack.push_key_begin("device");
						lua_rawgeti(L, LUA_REGISTRYINDEX, events[i].device->_lua_object);
						stack.push_key_end();
					}
					stack.push_key_end();
				}
				return 1;
			});

		env.set_module_number("InputEventType", "BUTTON_PRESSED", InputEventType::BUTTON_PRESSED);
		env.set_module_number("InputEventType", "BUTTON_RELEASED", InputEventType::BUTTON_RELEASED);
		env.set_module_number("InputEventType", "AXIS_CHANGED", InputEventType::AXIS_CHANGED);
	}

	env.set_module_number("JointType", "FIXED", JointType::FIXED);
	env.set_module_number("JointType", "HINGE", JointType::HINGE);
	env.set_module_number("JointType", "SPHERICAL", JointType::SPHERICAL);
	env.set_module_number("JointType", "LIMB", JointType::LIMB);
	env.set_module_number("JointType", "SPRING", JointType::SPRING);
	env.set_module_number("JointType", "D6", JointType::D6);
	env.set_module_number("D6Axis", "X", D6Axis::X);
	env.set_module_number("D6Axis", "Y", D6Axis::Y);
	env.set_module_number("D6Axis", "Z", D6Axis::Z);
	env.set_module_number("D6Motion", "LOCKED", D6Motion::LOCKED);
	env.set_module_number("D6Motion", "LIMITED", D6Motion::LIMITED);
	env.set_module_number("D6Motion", "FREE", D6Motion::FREE);
	env.set_module_number("D6Motor", "OFF", D6MotorMode::OFF);
	env.set_module_number("D6Motor", "VELOCITY", D6MotorMode::VELOCITY);
	env.set_module_number("D6Motor", "POSITION", D6MotorMode::POSITION);
	env.set_module_number("SaveError", "INVALID_REQUEST", SaveError::INVALID_REQUEST);
	env.set_module_number("SaveError", "SAVE_DIR_UNSET", SaveError::SAVE_DIR_UNSET);
	env.set_module_number("SaveError", "MISSING", SaveError::MISSING);
	env.set_module_number("SaveError", "INVALID_FILENAME", SaveError::INVALID_FILENAME);
	env.set_module_number("SaveError", "IO_ERROR", SaveError::IO_ERROR);
	env.set_module_number("SaveError", "CORRUPTED", SaveError::CORRUPTED);
	env.set_module_number("SaveError", "UNKNOWN", SaveError::UNKNOWN);
	env.set_module_number("HttpStatus", "FINISHED", HttpStatus::FINISHED);
	env.set_module_number("HttpStatus", "ERROR", HttpStatus::ERROR);
	env.set_module_number("HttpStatus", "DOWNLOADING", HttpStatus::DOWNLOADING);
	env.set_module_number("HttpStatus", "CLOSED", HttpStatus::CLOSED);
	// code-format on
}

} // namespace crown
