--
-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT
--

function crown_project(_name, _kind, _defines)

	project ("crown" .. _name)
		kind (_kind)

		flags {
			"FatalWarnings"
		}

		includedirs {
			CROWN_DIR .. "src",
			CROWN_DIR .. "3rdparty/bgfx/include",
			CROWN_DIR .. "3rdparty/bgfx/src",
			CROWN_DIR .. "3rdparty/bimg/include",
			CROWN_DIR .. "3rdparty/bx/include",
			CROWN_DIR .. "3rdparty/stb",
			CROWN_DIR .. "3rdparty/bullet3/src",
			CROWN_DIR .. "3rdparty/dr_libs",
			CROWN_DIR .. "3rdparty/openal/include",
			CROWN_DIR .. "3rdparty/lz4/lib",
		}

		defines {
			_defines,
		}

		links {
			"bgfx",
			"bimg",
			"bx",
			"bullet",
		}

		if not _OPTIONS["no-lua"] then
			if not _OPTIONS["no-luajit"] then
				includedirs {
					CROWN_DIR .. "3rdparty/luajit/src",
				}

				configuration { "not vs*" }
					links {
						"luajit"
					}

				configuration { "vs*" }
					links {
						"lua51"
					}

				configuration {}
			else
				includedirs {
					CROWN_DIR .. "3rdparty/lua/src",
				}

				links { "lua" }

				defines {
					"CROWN_USE_LUAJIT=0",
				}
			end
		end

		configuration { "debug" }
			defines {
				"BX_CONFIG_DEBUG=1",
			}

		configuration { "debug or development" }
			defines {
				"CROWN_DEBUG=1"
			}

		configuration { "development" }
			defines {
				"CROWN_DEVELOPMENT=1"
			}

		configuration { "release or development" }
			defines {
				"BX_CONFIG_DEBUG=0",
			}

		configuration { "android*" }
			kind "ConsoleApp"
			targetextension ".so"
			linkoptions {
				"-shared"
			}
			links {
				"EGL",
				"GLESv2",
				"OpenSLES",
				"openal",
			}
			includedirs {
				CROWN_DIR .. "3rdparty/android",
			}

		configuration { "linux-*" }
			links {
				"pthread",
				"openal",
			}
			includedirs {
				CROWN_DIR .. "3rdparty/wayland/include",
			}

		configuration { "wasm or wasm64" }
			kind "ConsoleApp"
			targetextension ".js"
			linkoptions {
				"-pthread",               -- https://emscripten.org/docs/porting/pthreads.html#compiling-with-pthreads-enabled
				"-lidbfs.js",
				"-lopenal",
				"-s ABORTING_MALLOC=0",
				"-s PTHREAD_POOL_SIZE=navigator.hardwareConcurrency",
				"-s OFFSCREENCANVAS_SUPPORT=1",
				"-s ALLOW_BLOCKING_ON_MAIN_THREAD=0",
				"-s EXIT_RUNTIME=1",
				"-s FORCE_FILESYSTEM",    -- https://github.com/emscripten-core/emscripten/blob/f5a1faa6c8d84fd5365a178013ce982d9168f6df/tools/file_packager.py#L17
				"-s MAX_WEBGL_VERSION=2",
				"-s TOTAL_MEMORY=256MB",
				"-s ALLOW_MEMORY_GROWTH=1",
				"-s STACK_SIZE=256KB",
				"-s GL_ENABLE_GET_PROC_ADDRESS",
				"--pre-js \"" .. CROWN_DIR .. "scripts/wasm/pre.js\"",
				-- "-s SAFE_HEAP=1",
			}

		configuration { "wasm64" }
			linkoptions {
				"-s MAXIMUM_MEMORY=8GB",
			}

		configuration { "vs* or mingw*" }
			links {
				"openal",
				"dbghelp",
				"psapi",
				"ws2_32",
				"ole32",
				"gdi32",
				"shell32",
				"winhttp",
				"dxguid",
			}

		configuration { "vs*" }
			flags {
				"NoManifest", -- app.rc already embeds app.manifest.
			}

		configuration { "linux-* or mingw* or vs*" }
			includedirs {
				CROWN_DIR .. "3rdparty/cgltf",
				CROWN_DIR .. "3rdparty/ufbx",
				CROWN_DIR .. "3rdparty/mikktspace",
			}
			files {
				CROWN_DIR .. "3rdparty/cgltf/cgltf.c",
				CROWN_DIR .. "3rdparty/ufbx/ufbx.c",
				CROWN_DIR .. "3rdparty/mikktspace/mikktspace.c",
			}
			buildoptions_c {
				"-Wno-unused-but-set-variable", -- mikktspace.c
			}

		configuration {}

		files {
			CROWN_DIR .. "src/**.h",
			CROWN_DIR .. "src/**.cpp",
			CROWN_DIR .. "3rdparty/lz4/lib/*.c",
			CROWN_DIR .. "scripts/win32/app.rc",
			CROWN_DIR .. "src/device/export_transport.c",
			CROWN_DIR .. "src/device/splash_logo.c",
		}

		configuration { "not vs*", "not mingw*" }
			removefiles {
				CROWN_DIR .. "scripts/win32/app.rc",
			}

		strip()

		configuration {} -- reset configuration
end
