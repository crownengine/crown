/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"

#if CROWN_CAN_COMPILE
#include "core/containers/array.inl"
#include "core/containers/hash_set.inl"
#include "core/filesystem/file.h"
#include "core/memory/temp_allocator.inl"
#include "core/process.h"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string_stream.inl"
#include "core/strings/string_view.inl"
#include "device/log.h"
#include "resource/compile_options.inl"
#include "resource/lua_resource.h"
#include <stb_sprintf.h>

LOG_SYSTEM(LUA_RESOURCE, "lua_resource")

namespace crown
{
namespace lua_resource_internal
{
	static const char *skip_blanks(const char *lua)
	{
		lua = skip_spaces(lua);

		if (*lua == '-') {
			++lua;
			if (*lua++ == '-' && *lua++ == '[' && *lua++ == '[') {
				// Multi-line comment.
				const char *mlc_end = strstr(lua, "--]]");
				if (mlc_end != NULL)
					lua = mlc_end + 4;
				else
					lua += strlen(lua);
			} else {
				// Single-line comment.
				while (*lua && *lua != '\n')
					++lua;
			}
		}

		return skip_spaces(lua);
	}

	void find_requirements(HashSet<StringView> &requirements, const char *lua)
	{
		while (*lua) {
			lua = skip_blanks(lua);

			if (*lua == 'r') { // Find require()s.
				const char *require = strstr(lua, "require");
				if (!require) {
					++lua;
					continue;
				}

				lua = skip_blanks(require + 7);

				if (*lua == '(')
					++lua;

				lua = skip_blanks(lua);

				if (*lua == '\'' || *lua == '"') {
					const char *param_begin = lua + 1;
					const char *param_end   = strchr(param_begin, *lua);
					if (param_end != NULL) {
						hash_set::insert(requirements
							, StringView(param_begin, u32(param_end - param_begin))
							);
						lua = param_end + 1;
					}
				}
			} else if (*lua == '-' || isspace(*lua)) {
				lua = skip_blanks(lua);
			} else if (*lua) {
				++lua;
			}
		}
	}

	s32 compile(CompileOptions &opts)
	{
		TempAllocator1024 ta;
		DynamicString lua_src(ta);
		DynamicString lua_out(ta);
		opts.absolute_path(lua_src, opts.source_path());
		opts.temporary_path(lua_out, "lua");

	#if CROWN_PLATFORM_LINUX
		#define CROWN_32BIT_BIN_DIR "linux32"
	#elif CROWN_PLATFORM_WINDOWS
		#define CROWN_32BIT_BIN_DIR "windows32"
	#else
		#error "Unsupported platform"
	#endif

		const bool strip = opts.option("strip");

		char chunk_name[32];
		stbsp_snprintf(chunk_name, sizeof(chunk_name), "@" RESOURCE_ID_FMT, opts._resource_id._id);

		const char *argv[16];

		if (opts._platform == Platform::HTML5 || opts._platform == Platform::HTML5_WASM64) {
			const char *luac = EXE_PATH("luac");
			if (opts._platform == Platform::HTML5)
				luac = EXE_PATH("../../" CROWN_32BIT_BIN_DIR "/bin/luac");

			u32 argc = 0;
			argv[argc++] = luac;
			argv[argc++] = "-n";
			argv[argc++] = chunk_name;
			argv[argc++] = "-o";
			argv[argc++] = lua_out.c_str();
			if (strip)
				argv[argc++] = "-s";
			argv[argc++] = lua_src.c_str();
			argv[argc] = NULL;
		} else {
			const char *luajit = EXE_PATH("luajit");
			if (opts._platform == Platform::ANDROID)
				luajit = EXE_PATH("../../" CROWN_32BIT_BIN_DIR "/bin/luajit");

			argv[0] = luajit;
			argv[1] = "-e";
			argv[2] =
				"local input = assert(io.open(arg[0], 'rb'))\n"
				"local chunk, err = loadstring(assert(input:read('*a')), arg[1])\n"
				"input:close()\n"
				"if not chunk then\n"
				"    io.stderr:write('luajit: ', err, '\\n')\n"
				"    os.exit(1)\n"
				"end\n"
				"local output = assert(io.open(arg[2], 'wb'))\n"
				"assert(output:write(string.dump(chunk, arg[3] == '-s')))\n"
				"assert(output:close())\n"
				"os.exit(0)"
				;
			argv[3] = "--";
			argv[4] = lua_src.c_str();
			argv[5] = chunk_name;
			argv[6] = lua_out.c_str();
			argv[7] = strip ? "-s" : "-g";
			argv[8] = NULL;
		}

		Process pr;
		s32 sc;
		sc = pr.spawn(argv, CROWN_PROCESS_STDOUT_PIPE | CROWN_PROCESS_STDERR_MERGE);
		RETURN_IF_FALSE(LUA_RESOURCE, sc == 0
			, opts
			, "Failed to spawn `%s`"
			, argv[0]
			);

		// Scan the .lua code for requirements.
		Buffer lua_code = opts.read();
		HashSet<StringView> requirements(default_allocator());
		lua_resource_internal::find_requirements(requirements, array::begin(lua_code));

		auto cur = hash_set::begin(requirements);
		auto end = hash_set::end(requirements);
		for (; cur != end; ++cur) {
			HASH_SET_SKIP_HOLE(requirements, cur);

			TempAllocator256 ta;
			DynamicString name(ta);
			name = *cur;
			opts.add_requirement("lua", name.c_str());
		}

		StringStream output(ta);
		opts.read_output(output, pr);
		s32 ec = pr.wait();
		if (ec != 0) {
			const char *msg = string_stream::c_str(output);
			const char *id = strstr(msg, chunk_name + 1);
			if (id) {
				opts.error(LUA_RESOURCE, "Failed to compile lua:\n%.*s%s%s"
					, (s32)(id - msg), msg
					, opts.source_path()
					, id + strlen32(chunk_name + 1)
					);
			} else {
				opts.error(LUA_RESOURCE, "Failed to compile lua:\n%s", msg);
			}
			return -1;
		}

		Buffer blob = opts.read_temporary(lua_out.c_str());
		opts.delete_file(lua_out.c_str());

		LuaResource lr;
		lr.version = RESOURCE_HEADER(RESOURCE_VERSION_SCRIPT);
		lr.size = array::size(blob);

		opts.write(lr.version);
		opts.write(lr.size);
		opts.write(blob);

		return 0;
	}

} // namespace lua_resource_internal

} // namespace crown
#endif // if CROWN_CAN_COMPILE
