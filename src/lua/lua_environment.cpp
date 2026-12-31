/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"
#include "core/error/error.h"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/math/random.inl"
#include "core/memory/temp_allocator.inl"
#include "core/profiler.h"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string.inl"
#include "core/strings/string_id.inl"
#include "core/strings/string_stream.inl"
#include "device/device.h"
#include "device/log.h"
#include "lua/lua_environment.h"
#include "lua/lua_stack.inl"
#include "resource/lua_resource.inl"
#include "resource/resource_manager.h"
#include <stdarg.h>

LOG_SYSTEM(LUA, "lua")

namespace crown
{
extern void load_api(LuaEnvironment &env);

static int luaB_print(lua_State *L)
{
	TempAllocator2048 ta;
	StringStream ss(ta);

	int n = lua_gettop(L); /* number of arguments */
	lua_getglobal(L, "tostring");

	if (n == 0) {
		logi(LUA, "");
		return 0;
	}

	bool have_line = false;
	for (int i = 1; i <= n; ++i) {
		const char *s;
		if (lua_istable(L, i)) {
			if (have_line) {
				logi(LUA, string_stream::c_str(ss));
				array::clear(ss);
				have_line = false;
			}
			size_t max_key_len = 0;
			lua_pushnil(L);
			while (lua_next(L, i) != 0) {
				size_t key_len;
				lua_pushvalue(L, n + 1); /* function to be called */
				lua_pushvalue(L, -3);    /* key to print */
				lua_call(L, 1, 1);
				s = lua_tolstring(L, -1, &key_len); /* get result */
				if (s == NULL)
					return luaL_error(L, LUA_QL("tostring") " must return a string to " LUA_QL("print"));
				if (key_len > max_key_len)
					max_key_len = key_len;
				lua_pop(L, 2); /* pop result and value, keep key */
			}
			lua_pushnil(L);
			while (lua_next(L, i) != 0) {
				size_t key_len;
				lua_pushvalue(L, n + 1); /* function to be called */
				lua_pushvalue(L, -3);    /* key to print */
				lua_call(L, 1, 1);
				s = lua_tolstring(L, -1, &key_len); /* get result */
				if (s == NULL)
					return luaL_error(L, LUA_QL("tostring") " must return a string to " LUA_QL("print"));
				ss << s;
				for (size_t column = key_len; column < max_key_len + 4; ++column)
					ss << " ";
				lua_pushvalue(L, n + 1); /* function to be called */
				lua_pushvalue(L, -3);    /* value to print */
				lua_call(L, 1, 1);
				s = lua_tostring(L, -1); /* get result */
				if (s == NULL)
					return luaL_error(L, LUA_QL("tostring") " must return a string to " LUA_QL("print"));
				ss << s;
				lua_pop(L, 3); /* pop result, key string and value, keep key */
				logi(LUA, string_stream::c_str(ss));
				array::clear(ss);
			}
		} else {
			if (have_line)
				ss << "\t";
			lua_pushvalue(L, n + 1); /* function to be called */
			lua_pushvalue(L, i);     /* value to print */
			lua_call(L, 1, 1);
			s = lua_tostring(L, -1); /* get result */
			if (s == NULL)
				return luaL_error(L, LUA_QL("tostring") " must return a string to " LUA_QL("print"));
			ss << s;
			have_line = true;
			lua_pop(L, 1); /* pop result */
		}
	}
	if (have_line)
		logi(LUA, string_stream::c_str(ss));
	return 0;
}

static int msghandler(lua_State *L)
{
	const char *msg = lua_tostring(L, 1);
	if (msg == NULL) {  /* is error object not a string? */
		if (luaL_callmeta(L, 1, "__tostring") &&  /* does it have a metamethod */
			lua_type(L, -1) == LUA_TSTRING) /* that produces a string? */
			return 1; /* that is the message */
		else
			msg = lua_pushfstring(L, "(error object is a %s value)",
				luaL_typename(L, 1));
	}
#if CROWN_USE_LUAJIT
	luaL_traceback(L, L, msg, 1);  /* append a standard traceback */
#else
	lua_getglobal(L, LUA_DBLIBNAME);
	lua_getfield(L, -1, "traceback");
	lua_pushstring(L, msg);
	lua_pushinteger(L, 2);
	lua_call(L, 2, 1);
#endif
	return 1;  /* return the traceback */
}

/*
** Prints (calling the Lua 'print' function) any values on the stack
*/
static void l_print(lua_State *L)
{
	int n = lua_gettop(L);
	if (n > 0) {  /* any result to be printed? */
		luaL_checkstack(L, LUA_MINSTACK, "too many results to print");
		lua_getglobal(L, "print");
		lua_insert(L, 1);
		if (lua_pcall(L, n, 0, 0) != LUA_OK)
			loge(LUA, lua_pushfstring(L, "error calling 'print' (%s)", lua_tostring(L, -1)));
	}
}

/*
** Try to compile line on the stack as 'return <line>;'; on return, stack
** has either compiled chunk or original line (if compilation failed).
*/
static int addreturn(lua_State *L)
{
	const char *line = lua_tostring(L, -1);  /* original line */
	const char *retline = lua_pushfstring(L, "return %s;", line);
	int status = luaL_loadbuffer(L, retline, strlen(retline), "=stdin");
	if (status == LUA_OK)
		lua_remove(L, -2); /* remove modified line */
	else
		lua_pop(L, 2); /* pop result from 'luaL_loadbuffer' and modified line */
	return status;
}

/*
** Read a line and try to load (compile) it first as an expression (by
** adding "return " in front of it) and second as a statement. Return
** the final status of load/call with the resulting function (if any)
** in the top of the stack.
*/
static int loadline(lua_State *L)
{
	int status;
	if ((status = addreturn(L)) != LUA_OK) { /* 'return ...' did not work? */
		// status = multiline(L);  /* try as command, maybe with continuation lines */
		size_t len;
		const char *line = lua_tolstring(L, 1, &len);  /* get what it has */
		status = luaL_loadbuffer(L, line, len, "=stdin");  /* try it */
	}
	lua_remove(L, 1);  /* remove line from the stack */
	lua_assert(lua_gettop(L) == 1);
	return status;
}

/*
** Check whether 'status' is not OK and, if so, prints the error
** message on the top of the stack. It assumes that the error object
** is a string, as it was either generated by Lua or by 'msghandler'.
*/
int report(lua_State *L, int status)
{
	if (status != LUA_OK) {
		const char *msg = lua_tostring(L, -1);
		loge(LUA, msg);
		lua_pop(L, 1);  /* remove message */
	}
	return status;
}

static int loader(lua_State *L)
{
	LuaStack stack(L, +1);
	int status;

	const LuaResource *lr = (LuaResource *)device()->_resource_manager->get(RESOURCE_TYPE_SCRIPT, stack.get_resource_name(1));
	status = luaL_loadbuffer(L, lua_resource::program(lr), lr->size, "");
	if (status != LUA_OK) {
		report(L, status);
		device()->pause();
	}
	return 1;
}

#if CROWN_DEBUG
static int require_internal(lua_State *L)
{
	bool already_loaded = false;
	const char *module_name = lua_tostring(L, 1);
	lua_settop(L, 1);

	lua_getfield(L, LUA_REGISTRYINDEX, "_LOADED");
	lua_getfield(L, -1, module_name);
	already_loaded = lua_toboolean(L, -1);
	lua_pop(L, 2);

	lua_getglobal(L, "original_require");
	lua_pushvalue(L, 1);
	lua_call(L, 1, 1);

	lua_getfield(L, LUA_REGISTRYINDEX, "_LOADED");
	lua_getfield(L, -1, module_name);
	if (lua_toboolean(L, -1) && !already_loaded) {
		lua_pop(L, 2);
		lua_getglobal(L, "package");
		lua_getfield(L, -1, "load_order");
		lua_pushstring(L, module_name);
		lua_rawseti(L, -2, int(lua_objlen(L, -2) + 1));
		lua_pop(L, 2); // Pop "package.load_order" and "package"
	} else {
		lua_pop(L, 2); // Pop "_LOADED" and "_LOADED[module]"
	}

	lua_remove(L, 1);
	return 1;
}
#endif // if CROWN_DEBUG

LuaEnvironment::LuaEnvironment()
	: L(NULL)
	, _num_vec3(0)
	, _num_quat(0)
	, _num_mat4(0)
#if CROWN_DEBUG
	, _vec3_marker(0)
	, _quat_marker(0)
	, _mat4_marker(0)
	, _random(0)
#endif
{
#if CROWN_DEBUG
	// Initialize temporaries markers with random values.
	_random._seed = (s32)guid::new_guid().data1;
	reset_temporaries();
#endif

	L = luaL_newstate();
	CE_ASSERT(L, "Unable to create lua state");
}

LuaEnvironment::~LuaEnvironment()
{
	lua_close(L);
}

void LuaEnvironment::load_libs()
{
	lua_gc(L, LUA_GCSTOP, 0);

	// Open default libraries
	lua_pushcfunction(L, luaopen_base);
	lua_pushstring(L, "");
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_package);
	lua_pushstring(L, LUA_LOADLIBNAME);
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_table);
	lua_pushstring(L, LUA_TABLIBNAME);
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_string);
	lua_pushstring(L, LUA_STRLIBNAME);
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_math);
	lua_pushstring(L, LUA_MATHLIBNAME);
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_debug);
	lua_pushstring(L, LUA_DBLIBNAME);
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_os);
	lua_pushstring(L, LUA_OSLIBNAME);
	lua_call(L, 1, 0);
#if CROWN_USE_LUAJIT
	lua_pushcfunction(L, luaopen_bit);
	lua_pushstring(L, LUA_BITLIBNAME);
	lua_call(L, 1, 0);
	lua_pushcfunction(L, luaopen_jit);
	lua_pushstring(L, LUA_JITLIBNAME);
	lua_call(L, 1, 0);
#endif

	// Override print to redirect output to logging system
	add_module_function("_G", "print", luaB_print);

	// Register crown libraries
	load_api(*this);

	// Register custom loader
	lua_getglobal(L, "package");
	lua_getfield(L, -1, "loaders");
	lua_pushcfunction(L, loader);
	lua_rawseti(L, -2, 1); // package.loaders[1] = loader
	lua_pushnil(L);
	lua_rawseti(L, -2, 2); // package.loaders[2] = nil
	lua_pushnil(L);
	lua_rawseti(L, -2, 3); // package.loaders[3] = nil
	lua_pushnil(L);
	lua_rawseti(L, -2, 4); // package.loaders[4] = nil
	lua_pop(L, 1);         // pop "package.loaders"
#if CROWN_DEBUG
	// Create new empty table to store package load order
	lua_newtable(L);
	lua_setfield(L, -2, "load_order"); // package.load_order = {}

	// Override require() to keep track of libraries' load order
	lua_getglobal(L, "require");
	lua_setglobal(L, "original_require");
	lua_pushcclosure(L, require_internal, 0); // pass original require() to new require as upvalue
	lua_setglobal(L, "require");
#endif
	lua_pop(L, 1);         // pop "package"

	// Create metatable for lightuserdata
	lua_pushlightuserdata(L, 0);
	lua_getfield(L, LUA_REGISTRYINDEX, "Lightuserdata_mt");
	lua_setmetatable(L, -2);
	lua_pop(L, 1);

	// Ensure stack is clean
	CE_ASSERT(lua_gettop(L) == 0, "Stack not clean");

	lua_gc(L, LUA_GCRESTART, 0);
}

void LuaEnvironment::do_file(const char *name)
{
	int status;

	lua_getglobal(L, "dofile");
	lua_pushstring(L, name);
	status = this->call(1, 0);
	if (status != LUA_OK) {
		report(L, status);
		device()->pause();
	}

	CE_ASSERT(lua_gettop(L) == 0, "Stack not clean");
}

LuaStack LuaEnvironment::require(const char *name, int nres)
{
	LuaStack stack(L);
	int status;

	lua_getglobal(L, "require");
	lua_pushstring(L, name);
	status = this->call(1, nres);
	if (status != LUA_OK) {
		report(L, status);
		device()->pause();
	}

	return stack;
}

LuaStack LuaEnvironment::execute(const LuaResource *lr, int nres)
{
	LuaStack stack(L);
	int status;

	status = luaL_loadbuffer(L, lua_resource::program(lr), lr->size, "<unknown>");
	if (status == LUA_OK)
		status = this->call(0, nres);
	if (status != LUA_OK) {
		report(L, status);
		device()->pause();
	}

	return stack;
}

LuaStack LuaEnvironment::execute_string(const char *s)
{
	LuaStack stack(L);
	int status;

	status = luaL_loadstring(L, s);
	if (status == LUA_OK)
		status = this->call(0, 0);
	if (status != LUA_OK) {
		report(L, status);
		device()->pause();
	}

	CE_ASSERT(lua_gettop(L) == 0, "Stack not clean");
	return stack;
}

void LuaEnvironment::add_module_function(const char *module, const char *name, const lua_CFunction func)
{
	luaL_Reg entry[2];
	entry[0].name = name;
	entry[0].func = func;
	entry[1].name = NULL;
	entry[1].func = NULL;

	luaL_register(L, module, entry);
	lua_pop(L, 1);
}

void LuaEnvironment::add_module_function(const char *module, const char *name, const char *func)
{
	// Create module if it does not exist
	luaL_Reg entry;
	entry.name = NULL;
	entry.func = NULL;
	luaL_register(L, module, &entry);
	lua_pop(L, 1);

	lua_getglobal(L, module);
	lua_getglobal(L, func);
	lua_setfield(L, -2, name);
	lua_setglobal(L, module);
}

void LuaEnvironment::add_module_metafunction(const char *module, const char *name, const lua_CFunction func)
{
	// Create module if it does not exist
	luaL_Reg entry[2];
	entry[0].name = NULL;
	entry[0].func = NULL;
	luaL_register(L, module, entry);
	lua_pop(L, 1);

	luaL_newmetatable(L, module);
	if (func) {
		entry[0].name = name;
		entry[0].func = func;
		entry[1].name = NULL;
		entry[1].func = NULL;
		luaL_register(L, NULL, entry);
	} else {
		lua_pushstring(L, name);
		lua_pushvalue(L, -2);
		lua_settable(L, -3);
	}

	lua_getglobal(L, module);
	lua_pushvalue(L, -2);
	lua_setmetatable(L, -2);
	lua_pop(L, 2);
}

void LuaEnvironment::set_module_number(const char *module, const char *name, f64 value)
{
	// Create module if it does not exist
	luaL_Reg entry;
	entry.name = NULL;
	entry.func = NULL;
	luaL_register(L, module, &entry);
	lua_pop(L, 1);

	lua_getglobal(L, module);
	lua_pushnumber(L, value);
	lua_setfield(L, -2, name);
	lua_pop(L, 1);
}

int LuaEnvironment::call(int narg, int nres)
{
	int status;
	int base = lua_gettop(L) - narg;  /* function index */
	lua_pushcfunction(L, msghandler);  /* push message handler */
	lua_insert(L, base);  /* put it under function and args */
	status = lua_pcall(L, narg, nres, base);
	lua_remove(L, base);  /* remove message handler from the stack */
	return status;
}

void LuaEnvironment::call_global(const char *func, ArgType::Enum *arg_types, Arg *args, int narg, int nres)
{
	int status;
	LuaStack stack(L, +nres);
	CE_ENSURE(NULL != func);

	lua_getglobal(L, func);

	stack.push_args(arg_types, args, narg);

	status = call(narg, nres);
	if (status != LUA_OK) {
		report(L, status);
		device()->pause();
	}

	CE_ASSERT(lua_gettop(L) == 0, "Stack not clean");
}

LuaStack LuaEnvironment::get_global(const char *global)
{
	LuaStack stack(L);
	lua_getglobal(L, global);
	return stack;
}

Vector3 *LuaEnvironment::next_vector3(const Vector3 &v)
{
	CE_ASSERT(_num_vec3 < LUA_MAX_VECTOR3, "Maximum number of Vector3 reached");

	Vector3 *vec3 = &(_vec3[_num_vec3++] = v);
	uintptr_t ptr = (uintptr_t)(void *)vec3;
#if CROWN_DEBUG
	ptr |= _vec3_marker;
#endif
	return (Vector3 *)ptr;
}

Quaternion *LuaEnvironment::next_quaternion(const Quaternion &q)
{
	CE_ASSERT(_num_quat < LUA_MAX_QUATERNION, "Maximum number of Quaternion reached");

	Quaternion *quat = &(_quat[_num_quat++] = q);
	uintptr_t ptr = (uintptr_t)(void *)quat;
#if CROWN_DEBUG
	ptr |= _quat_marker;
#endif
	return (Quaternion *)ptr;
}

Matrix4x4 *LuaEnvironment::next_matrix4x4(const Matrix4x4 &m)
{
	CE_ASSERT(_num_mat4 < LUA_MAX_MATRIX4X4, "Maximum number of Matrix4x4 reached");

	Matrix4x4 *mat4 = &(_mat4[_num_mat4++] = m);
	uintptr_t ptr = (uintptr_t)(void *)mat4;
#if CROWN_DEBUG
	ptr |= _mat4_marker;
#endif
	return (Matrix4x4 *)ptr;
}

bool LuaEnvironment::is_vector3(const void *ptr)
{
	return ptr >= &_vec3[0]
		&& ptr <= &_vec3[LUA_MAX_VECTOR3 - 1];
}

bool LuaEnvironment::is_quaternion(const void *ptr)
{
	return ptr >= &_quat[0]
		&& ptr <= &_quat[LUA_MAX_QUATERNION - 1];
}

bool LuaEnvironment::is_matrix4x4(const void *ptr)
{
	return ptr >= &_mat4[0]
		&& ptr <= &_mat4[LUA_MAX_MATRIX4X4 - 1];
}

#if CROWN_DEBUG
Vector3 *LuaEnvironment::check_valid(const Vector3 *ptr)
{
	LUA_ASSERT(((uintptr_t)ptr & LUA_VECTOR3_MARKER_MASK) >> LUA_VECTOR3_MARKER_SHIFT == _vec3_marker
		, LuaStack(L)
		, "Stale Vector3 ptr: %p, expected marker: %p"
		, ptr
		, _vec3_marker
		);
	return (Vector3 *)(uintptr_t(ptr) & ~LUA_VECTOR3_MARKER_MASK);
}

Quaternion *LuaEnvironment::check_valid(const Quaternion *ptr)
{
	LUA_ASSERT(((uintptr_t)ptr & LUA_QUATERNION_MARKER_MASK) >> LUA_QUATERNION_MARKER_SHIFT == _quat_marker
		, LuaStack(L)
		, "Stale Quaternion ptr: %p, expected marker: %p"
		, ptr
		, _quat_marker
		);
	return (Quaternion *)(uintptr_t(ptr) & ~LUA_QUATERNION_MARKER_MASK);
}

Matrix4x4 *LuaEnvironment::check_valid(const Matrix4x4 *ptr)
{
	LUA_ASSERT(((uintptr_t)ptr & LUA_MATRIX4X4_MARKER_MASK) >> LUA_MATRIX4X4_MARKER_SHIFT == _mat4_marker
		, LuaStack(L)
		, "Stale Matrix4x4 ptr: %p, expected marker: %p"
		, ptr
		, _mat4_marker
		);
	return (Matrix4x4 *)(uintptr_t(ptr) & ~LUA_MATRIX4X4_MARKER_MASK);
}
#endif // if CROWN_DEBUG

void LuaEnvironment::reload()
{
	LuaStack stack(L);

	lua_getglobal(L, "package");
	lua_getfield(L, -1, "load_order");
	for (size_t i = 1, n = lua_objlen(L, -1); i < n + 1; ++i) {
		lua_rawgeti(L, -1, (int)i);
		StringId64 name = stack.get_resource_name(-1);
		this->execute((const LuaResource *)device()->_resource_manager->get(RESOURCE_TYPE_SCRIPT, name), 0);
		lua_pop(L, 1);
	}
	lua_pop(L, 2);
}

void LuaEnvironment::temp_count(u32 &num_vec3, u32 &num_quat, u32 &num_mat4)
{
	num_vec3 = _num_vec3;
	num_quat = _num_quat;
	num_mat4 = _num_mat4;
}

void LuaEnvironment::set_temp_count(u32 num_vec3, u32 num_quat, u32 num_mat4)
{
	_num_vec3 = num_vec3;
	_num_quat = num_quat;
	_num_mat4 = num_mat4;
}

void LuaEnvironment::reset_temporaries()
{
	RECORD_FLOAT("lua.temp_vec3", f32(_num_vec3));
	RECORD_FLOAT("lua.temp_quat", f32(_num_quat));
	RECORD_FLOAT("lua.temp_mat4", f32(_num_mat4));

	_num_vec3 = 0;
	_num_quat = 0;
	_num_mat4 = 0;

#if CROWN_DEBUG
	_vec3_marker = (uintptr_t)_random.integer(1 + LUA_VECTOR3_MARKER_MASK);
	_quat_marker = (uintptr_t)_random.integer(1 + LUA_QUATERNION_MARKER_MASK);
	_mat4_marker = (uintptr_t)_random.integer(1 + LUA_MATRIX4X4_MARKER_MASK);
#endif
}

static void console_command_script(ConsoleServer &cs, u32 client_id, char *json, void *user_data)
{
	CE_UNUSED_2(cs, client_id);
	TempAllocator1024 ta;
	JsonObject obj(ta);
	DynamicString script(default_allocator());

	sjson::parse(obj, json);
	sjson::parse_verbatim(script, obj["script"]);

	((LuaEnvironment *)user_data)->execute_string(script.c_str());
}

static void do_REPL(LuaEnvironment *env, const char *lua)
{
	lua_State *L = env->L;
	int status;

	lua_settop(L, 0);
	lua_pushstring(L, lua);
	if ((status = loadline(L)) != -1) { // This is never -1
		if (status == LUA_OK) {
			status = env->call(0, LUA_MULTRET);
		}
		if (status == LUA_OK)
			l_print(L);
		else
			report(L, status);
	}
	lua_settop(L, 0); /* clear stack */
	return;
}

static void console_command_REPL(ConsoleServer &cs, u32 client_id, char *json, void *user_data)
{
	CE_UNUSED_2(cs, client_id);
	TempAllocator1024 ta;
	JsonObject obj(ta);
	DynamicString script(default_allocator());

	sjson::parse(obj, json);
	sjson::parse_verbatim(script, obj["repl"]);

	do_REPL((LuaEnvironment *)user_data, script.c_str());
}

static bool is_lua_identifier(const char *str)
{
	CE_ENSURE(NULL != str);

	if (str[0] == '\0')
		return false;

	if (!(isalpha(str[0]) != 0 || str[0] == '_'))
		return false;

	for (const char *ch = str + 1; *ch; ++ch) {
		if (isalnum(*ch) == 0 && *ch != '_')
			return false;
	}

	return true;
}

static bool is_lua_identifier_char(char ch)
{
	return isalnum(ch) != 0
		|| ch == '_'
		|| ch == '.'
		;
}

static void append_suggestion_item(StringStream &ss, bool &first, lua_State *L, const char *table_prefix, const char *key, const char *child_key)
{
	LuaStack stack(L);
	if (!first)
		ss << ",";
	ss << "{\"name\":\"";
	ss << table_prefix;
	ss << key;
	if (child_key != NULL) {
		ss << ".";
		ss << child_key;
	}
	ss << "\",\"type\":\"" << stack.type_name(-1) << "\"}";
	first = false;
}

static bool resolve_lua_table(DynamicString &table_prefix, lua_State *L, const char *table_path)
{
	lua_getglobal(L, "_G");
	table_prefix = "";
	if (table_path[0] == '\0')
		return true;

	const char *segment = table_path;
	const char *cursor = table_path;
	for (;;) {
		if (*cursor == '.' || *cursor == '\0') {
			if (cursor == segment) {
				lua_pop(L, 1);
				return false;
			}

			char key[128];
			const u32 key_len = u32(cursor - segment);
			const u32 copy_len = key_len < countof(key) - 1 ? key_len : countof(key) - 1;
			memcpy(key, segment, copy_len);
			key[copy_len] = '\0';

			lua_getfield(L, -1, key);
			lua_remove(L, -2);
			if (!lua_istable(L, -1)) {
				lua_pop(L, 1);
				return false;
			}

			table_prefix += key;
			table_prefix += ".";

			if (*cursor == '\0')
				break;

			segment = cursor + 1;
		}
		++cursor;
	}

	return true;
}

static void console_command_suggest(ConsoleServer &cs, u32 client_id, char *json, void *user_data)
{
	TempAllocator4096 ta;
	JsonObject obj(ta);
	DynamicString expr(ta);
	DynamicString token(ta);
	DynamicString table_path(ta);
	DynamicString key_prefix(ta);
	DynamicString table_prefix(ta);
	s32 request_id;
	StringStream ss(ta);

	sjson::parse(obj, json);
	sjson::parse_verbatim(expr, obj["expr"]);
	const s32 requested_limit = json_object::has(obj, "limit")
		? sjson::parse_int(obj["limit"])
		: 1000
		;
	const s32 max_emitted = max(0, requested_limit);
	request_id = sjson::parse_int(obj["id"]);

	// Extract the identifier token at the end of the typed expression.
	const char *str = expr.c_str();
	const u32 len = strlen32(str);
	u32 token_start = len;
	while (token_start > 0 && is_lua_identifier_char(str[token_start - 1]))
		--token_start;

	token = "";
	table_path = "";
	key_prefix = "";
	if (token_start < len)
		token += str + token_start;

	// Split token into table path and key prefix for completion filtering.
	if (token.length() > 0) {
		const char *dot = strrchr(token.c_str(), '.');
		if (dot != NULL) {
			table_path.set(token.c_str(), u32(dot - token.c_str()));
			key_prefix += dot + 1;
		} else {
			key_prefix += token.c_str();
		}
	}

	// Start response and resolve the target table from the dotted path.
	lua_State *L = ((LuaEnvironment *)user_data)->L;
	ss << "{\"type\":\"expr_suggestions\",\"id\":";
	ss << request_id;
	// UTF-8 byte offset into the requested expression.
	ss << ",\"replace_start\":";
	ss << token_start;
	ss << ",\"items\":[";
	if (token.length() == 0 || !resolve_lua_table(table_prefix, L, table_path.c_str())) {
		ss << "]}";
		cs.send(client_id, string_stream::c_str(ss));
		return;
	}

	bool first = true;
	const char *prefix = key_prefix.c_str();
	s32 emitted = 0;

	// Enumerate table keys, keeping only identifier-like keys with requested prefix.
	lua_pushnil(L);
	while (emitted < max_emitted && lua_next(L, -2) != 0) {
		if (lua_type(L, -2) != LUA_TSTRING) {
			lua_pop(L, 1);
			continue;
		}

		const char *key = lua_tostring(L, -2);
		if (!is_lua_identifier(key)) {
			lua_pop(L, 1);
			continue;
		}

		if (!str_has_prefix_case(key, prefix)) {
			lua_pop(L, 1);
			continue;
		}

		if (!lua_istable(L, -1)) {
			append_suggestion_item(ss, first, L, table_prefix.c_str(), key, NULL);
			++emitted;
			lua_pop(L, 1);
			continue;
		}

		bool has_any_key = false;

		// Expand first dotted sub-level for table symbols.
		lua_pushnil(L);
		while (emitted < max_emitted && lua_next(L, -2) != 0) {
			has_any_key = true;
			if (lua_type(L, -2) != LUA_TSTRING) {
				lua_pop(L, 1);
				continue;
			}

			const char *child_key = lua_tostring(L, -2);
			if (!is_lua_identifier(child_key)) {
				lua_pop(L, 1);
				continue;
			}

			append_suggestion_item(ss, first, L, table_prefix.c_str(), key, child_key);
			++emitted;
			lua_pop(L, 1);
		}

		// If table is empty, keep the table symbol itself.
		if (!has_any_key && emitted < max_emitted) {
			append_suggestion_item(ss, first, L, table_prefix.c_str(), key, NULL);
			++emitted;
		}

		lua_pop(L, 1);
	}
	lua_pop(L, 1);
	ss << "]}";

	cs.send(client_id, string_stream::c_str(ss));
}

void LuaEnvironment::register_console_commands(ConsoleServer &cs)
{
	cs.register_message_type("script", console_command_script, this);
	cs.register_message_type("repl", console_command_REPL, this);
	cs.register_message_type("suggest", console_command_suggest, this);
}

} // namespace crown
