#
# Copyright (c) 2012-2026 Daniele Bartolini et al.
# SPDX-License-Identifier: MIT
#

UNAME := $(shell uname)
ifeq ($(UNAME),Linux)
	OS=linux
	EXE_PREFIX=./
	EXE_SUFFIX=
else
	OS=windows
	EXE_PREFIX=
	EXE_SUFFIX=.exe
endif

GENIE=scripts/genie/bin/$(OS)/genie
MAKE_JOBS=1

# LuaJIT
NDKABI=$(ANDROID_NDK_ABI)
NDKDIR=$(ANDROID_NDK_ROOT)
NDKBIN=$(NDKDIR)/toolchains/llvm/prebuilt/linux-x86_64/bin
NDKCROSS=$(NDKBIN)/arm-linux-androideabi-
NDKCC=$(NDKBIN)/armv7a-linux-androideabi$(NDKABI)-clang
NDKCROSS64=$(NDKBIN)/aarch64-linux-android-
NDKCC64=$(NDKBIN)/aarch64-linux-android$(NDKABI)-clang

build/android-arm/bin/libluajit.a:
	"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/luajit/src \
		HOST_CC="gcc -m32"                             \
		CROSS=$(NDKCROSS)                              \
		STATIC_CC=$(NDKCC)                             \
		DYNAMIC_CC="$(NDKCC) -fPIC"                    \
		TARGET_LD=$(NDKCC)                             \
		TARGET_STRIP=$(NDKBIN)/llvm-strip              \
		TARGET_AR="$(NDKBIN)/llvm-ar rcus"
	-@install -m775 -D 3rdparty/luajit/src/libluajit.a $@
	-@"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/luajit/src clean

build/android-arm64/bin/libluajit.a:
	"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/luajit/src \
		CROSS=$(NDKCROSS64)                            \
		STATIC_CC=$(NDKCC64)                           \
		DYNAMIC_CC="$(NDKCC64) -fPIC"                  \
		TARGET_LD=$(NDKCC64)                           \
		TARGET_STRIP=$(NDKBIN)/llvm-strip              \
		TARGET_AR="$(NDKBIN)/llvm-ar rcus"
	-@install -m775 -D 3rdparty/luajit/src/libluajit.a $@
	-@"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/luajit/src clean

# LuaJIT builds in place. Give each desktop target a private source tree.
define prepare_luajit
	@mkdir -p build/$(1)/obj/luajit
	@cp -R 3rdparty/luajit/src 3rdparty/luajit/dynasm build/$(1)/obj/luajit/
endef

define build_luajit
	$(call prepare_luajit,$(1))
	"$(MAKE)" -j$(MAKE_JOBS) -B -R -C build/$(1)/obj/luajit/src \
		CC="$(2)"                                               \
		CCOPT="-O2 -fomit-frame-pointer -msse4.2"               \
		BUILDMODE=static
	@install -m775 -D build/$(1)/obj/luajit/src/$(@F) $@
endef

build/linux32/bin/luajit: makefile 3rdparty/luajit/src/Makefile
	$(call build_luajit,linux32,gcc -m32)
build/linux64/bin/luajit: makefile 3rdparty/luajit/src/Makefile
	$(call build_luajit,linux64,gcc -m64)
	@install -m664 -D build/linux64/obj/luajit/src/libluajit.a $(@D)/libluajit.a

build/mingw64/bin/luajit.exe: makefile 3rdparty/luajit/src/Makefile
	$(call build_luajit,mingw64,$(MINGW)/bin/x86_64-w64-mingw32-gcc -m64)
	@install -m664 -D build/mingw64/obj/luajit/src/libluajit.a $(@D)/libluajit.a

build/linux32/bin/luac: \
	build/projects/linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux luac config=release32
	-@install -m775 -D $@-release $@

build/linux64/bin/luac: \
	build/projects/linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux luac config=release64
	install -m775 -D $@-release $@

build/mingw32/bin/luac: \
	build/projects/mingw32
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw luac config=release32
	-@install -m775 -D $@-release $@

build/mingw64/bin/luac.exe: \
	build/projects/mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw luac config=release64
	install -m775 -D build/mingw64/bin/luac-release.exe $@

build/linux64/bin/texturec: \
	build/projects/linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/bimg/.build/projects/gmake-linux-gcc config=release64 texturec
	-@install -m775 -D 3rdparty/bimg/.build/linux64_gcc/bin/texturecRelease $@
build/linux64/bin/shaderc: \
	build/projects/linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/bgfx/.build/projects/gmake-linux-gcc config=release64 shaderc
	-@install -m775 -D 3rdparty/bgfx/.build/linux64_gcc/bin/shadercRelease $@

build/mingw64/bin/texturec.exe: \
	build/projects/mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/bimg/.build/projects/gmake-mingw-gcc config=release64 texturec
	-@install -m775 -D 3rdparty/bimg/.build/win64_mingw-gcc/bin/texturecRelease.exe $@
build/mingw64/bin/shaderc.exe: \
	build/projects/mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C 3rdparty/bgfx/.build/projects/gmake-mingw-gcc config=release64 shaderc
	-@install -m775 -D 3rdparty/bgfx/.build/win64_mingw-gcc/bin/shadercRelease.exe $@

build/projects/android-arm:
	"$(GENIE)" --gfxapi=gles3 --compiler=android-arm gmake
android-arm-debug:             \
	build/projects/android-arm \
	build/android-arm/bin/libluajit.a
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/android-arm crown config=debug
android-arm-development:       \
	build/projects/android-arm \
	build/android-arm/bin/libluajit.a
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/android-arm crown config=development
android-arm-release:           \
	build/projects/android-arm \
	build/android-arm/bin/libluajit.a
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/android-arm crown config=release
android-arm:                \
	android-arm-debug       \
	android-arm-development \
	android-arm-release

build/projects/android-arm64:
	"$(GENIE)" --gfxapi=gles3 --file=scripts/genie.lua --compiler=android-arm64 gmake
android-arm64-debug:             \
	build/projects/android-arm64 \
	build/android-arm64/bin/libluajit.a
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/android-arm64 crown config=debug
android-arm64-development:       \
	build/projects/android-arm64 \
	build/android-arm64/bin/libluajit.a
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/android-arm64 crown config=development
android-arm64-release:           \
	build/projects/android-arm64 \
	build/android-arm64/bin/libluajit.a
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/android-arm64 crown config=release
android-arm64:                \
	android-arm64-debug       \
	android-arm64-development \
	android-arm64-release

build/projects/linux:
	"$(GENIE)" --file=3rdparty/bgfx/scripts/genie.lua --with-tools --gcc=linux-gcc gmake
	"$(GENIE)" --file=3rdparty/bimg/scripts/genie.lua --with-tools --gcc=linux-gcc gmake
	"$(GENIE)" --gfxapi=vulkan-gl32 --with-tools --compiler=linux-gcc gmake
linux-debug32:               \
	build/projects/linux     \
	build/linux32/bin/luajit \
	build/linux32/bin/luac
linux-development32:         \
	build/projects/linux     \
	build/linux32/bin/luajit \
	build/linux32/bin/luac
linux-debug64:                 \
	build/projects/linux       \
	build/linux64/bin/luajit   \
	build/linux64/bin/luac     \
	build/linux64/bin/texturec \
	build/linux64/bin/shaderc
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown config=debug64
linux-development64:           \
	build/projects/linux       \
	build/linux64/bin/luajit   \
	build/linux64/bin/luac     \
	build/linux64/bin/texturec \
	build/linux64/bin/shaderc
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown config=development64
linux-release64:         \
	build/projects/linux \
	build/linux64/bin/luajit \
	build/linux64/bin/luac
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown config=release64
linux:                  \
	linux-debug64       \
	linux-development64 \
	linux-release64

build/projects/wasm:
	"$(GENIE)" --no-luajit --gfxapi=gles3 --compiler=wasm gmake
wasm-debug: \
	build/projects/wasm
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/wasm crown config=debug
wasm-development: \
	build/projects/wasm
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/wasm crown config=development
wasm-release: \
	build/projects/wasm
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/wasm crown config=release
wasm:                \
	wasm-debug       \
	wasm-development \
	wasm-release

build/projects/wasm64:
	"$(GENIE)" --no-luajit --gfxapi=gles3 --compiler=wasm64 gmake
wasm64-debug: \
	build/projects/wasm64
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/wasm64 crown config=debug
wasm64-development: \
	build/projects/wasm64
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/wasm64 crown config=development
wasm64-release: \
	build/projects/wasm64
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/wasm64 crown config=release
wasm64:                  \
	wasm64-debug       \
	wasm64-development \
	wasm64-release

build/projects/mingw32:
	"$(GENIE)" --gfxapi=d3d11 --with-tools --compiler=mingw-gcc --with-32bit-compiler gmake
build/projects/mingw:
	"$(GENIE)" --file=3rdparty/bgfx/scripts/genie.lua --with-tools --gcc=mingw-gcc gmake
	"$(GENIE)" --file=3rdparty/bimg/scripts/genie.lua --with-tools --gcc=mingw-gcc gmake
	"$(GENIE)" --gfxapi=d3d11 --with-tools --compiler=mingw-gcc gmake
mingw-debug32:             \
	build/projects/mingw32 \
	build/mingw32/bin/luac
mingw-development32:       \
	build/projects/mingw32 \
	build/mingw32/bin/luac
mingw-debug64:                     \
	build/projects/mingw           \
	build/mingw64/bin/luajit.exe   \
	build/mingw64/bin/luac.exe     \
	build/mingw64/bin/texturec.exe \
	build/mingw64/bin/shaderc.exe
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown config=debug64
mingw-development64:               \
	build/projects/mingw           \
	build/mingw64/bin/luajit.exe   \
	build/mingw64/bin/luac.exe     \
	build/mingw64/bin/texturec.exe \
	build/mingw64/bin/shaderc.exe
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown config=development64
mingw-release64:         \
	build/projects/mingw \
	build/mingw64/bin/luajit.exe \
	build/mingw64/bin/luac.exe
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown config=release64
mingw:                  \
	mingw-debug64       \
	mingw-development64 \
	mingw-release64

# Visual Studio
MSVC_17.0 = vs2022
MSVC_18.0 = vs2026
MSVC = $(MSVC_$(VisualStudioVersion))
MSVC_TARGETS = $(MSVC_17.0) $(MSVC_18.0)
MSBUILD = MSBuild.exe -nologo -v:minimal -m:$(MAKE_JOBS) -p:Platform=x64

define msvc_rules
# Require the matching toolchain before using any cached artifacts.
.PHONY: $(1)-check
$(1)-check:
	$$(if $$(filter $(1)-x64,$$(MSVC)-$$(VSCMD_ARG_TGT_ARCH)),,$$(error Open the x64 Native Tools Command Prompt for $(1)))

build/projects/$(1): \
	build/projects/$(1)/crown.vcxproj \
	3rdparty/bimg/.build/projects/$(1)/texturec.vcxproj \
	3rdparty/bgfx/.build/projects/$(1)/shaderc.vcxproj

build/projects/$(1)/crown.vcxproj: makefile $(wildcard scripts/*.lua) | $(1)-check
	"$(GENIE)" --gfxapi=d3d11 --with-tools --no-editor $(1)

build/$(1)/bin/luac.exe: build/projects/$(1)/crown.vcxproj
	$(MSBUILD) build/projects/$(1)/luac.vcxproj -p:Configuration=release
	@install -m775 -D $$(@D)/luac-release.exe $$@

build/$(1)/bin/luajit.exe: export CL += /arch:SSE4.2
build/$(1)/bin/luajit.exe: makefile 3rdparty/luajit/src/msvcbuild.bat | $(1)-check
	$(call prepare_luajit,$(1))
	cd "build/$(1)/obj/luajit/src" && .\\msvcbuild.bat
	@build/$(1)/obj/luajit/src/luajit.exe -e "assert(jit.arch == 'x64', jit.arch)"
	@install -m664 -D build/$(1)/obj/luajit/src/lua51.dll $$(@D)/lua51.dll
	@install -m664 -D build/$(1)/obj/luajit/src/lua51.lib $$(@D)/lua51.lib
	@install -m775 -D build/$(1)/obj/luajit/src/luajit.exe $$@

3rdparty/bimg/.build/projects/$(1)/texturec.vcxproj: \
	makefile 3rdparty/bimg/scripts/genie.lua 3rdparty/bx/scripts/toolchain.lua | $(1)-check
	"$(GENIE)" --file=3rdparty/bimg/scripts/genie.lua --with-tools $(1)

build/$(1)/bin/texturec.exe: 3rdparty/bimg/.build/projects/$(1)/texturec.vcxproj
	$(MSBUILD) $$< -p:Configuration=Release
	@install -m775 -D 3rdparty/bimg/.build/win64_$(1)/bin/texturecRelease.exe $$@

3rdparty/bgfx/.build/projects/$(1)/shaderc.vcxproj: \
	makefile 3rdparty/bgfx/scripts/genie.lua 3rdparty/bx/scripts/toolchain.lua | $(1)-check
	"$(GENIE)" --file=3rdparty/bgfx/scripts/genie.lua --with-tools $(1)

build/$(1)/bin/shaderc.exe: 3rdparty/bgfx/.build/projects/$(1)/shaderc.vcxproj
	$(MSBUILD) $$< -p:Configuration=Release
	@install -m775 -D 3rdparty/bgfx/.build/win64_$(1)/bin/shadercRelease.exe $$@

.PHONY: $(1) $(1)-debug64 $(1)-development64 $(1)-release64
$(1): \
	$(1)-debug64 \
	$(1)-development64 \
	$(1)-release64

$(1)-debug64 $(1)-development64: \
	build/$(1)/bin/texturec.exe \
	build/$(1)/bin/shaderc.exe
$(1)-debug64 $(1)-development64 $(1)-release64: \
	build/projects/$(1)/crown.vcxproj \
	build/$(1)/bin/luajit.exe \
	build/$(1)/bin/luac.exe
	$(MSBUILD) build/projects/$(1)/crown.vcxproj -p:Configuration=$$(patsubst $(1)-%64,%,$$@)
endef

$(foreach vs,$(MSVC_TARGETS),$(eval $(call msvc_rules,$(vs))))

.PHONY: splash-logo
splash-logo:
	scripts/generate-logo.sh tools/level_editor/resources/icons/hicolor/scalable/apps/org.crownengine.Crown.svg splash_logo tools/deploy/splash_logo.c svg
	scripts/generate-logo.sh tools/level_editor/resources/icons/hicolor/scalable/apps/org.crownengine.Crown.svg splash_logo src/device/splash_logo.c bgra 64 64 pma

.PHONY: crown-editor-theme crown-editor-theme-gtk4
crown-editor-theme:
	cd tools/level_editor/resources/theme/Adwaita && ./parse-sass.sh
	cd tools/level_editor/resources && ./generate-resources.sh > org.crownengine.Crown.gresource.xml
crown-editor-theme-gtk4:
	cd tools/level_editor/resources/theme/Default && ./parse-sass.sh
	cd tools/level_editor/resources && ./generate-resources.sh gtk4 > org.crownengine.Crown.gresource.xml

.PHONY: crown-editor-projects-linux crown-editor-projects-linux-gtk4
crown-editor-projects-linux: build/projects/linux
	"$(GENIE)" --gfxapi=vulkan-gl32 --with-tools --compiler=linux-gcc gmake
crown-editor-projects-linux-gtk4: build/projects/linux
	"$(GENIE)" --gfxapi=vulkan-gl32 --with-tools --compiler=linux-gcc --with-gtk4 gmake

.PHONY: crown-editor-projects-mingw crown-editor-projects-mingw-gtk4
crown-editor-projects-mingw: build/projects/mingw
	"$(GENIE)" --gfxapi=d3d11 --with-tools --compiler=mingw-gcc gmake
crown-editor-projects-mingw-gtk4: build/projects/mingw
	"$(GENIE)" --gfxapi=d3d11 --with-tools --compiler=mingw-gcc --with-gtk4 gmake

editor-linux-debug64: \
	crown-editor-projects-linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown-editor config=debug64
editor-linux-release64: \
	crown-editor-projects-linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown-editor config=release64
editor-linux-debug64-gtk4: \
	crown-editor-projects-linux-gtk4
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown-editor config=debug64
editor-linux-release64-gtk4: \
	crown-editor-projects-linux-gtk4
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown-editor config=release64

editor-mingw-debug64: \
	crown-editor-projects-mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown-editor config=debug64
editor-mingw-release64: \
	crown-editor-projects-mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown-editor config=release64
editor-mingw-debug64-gtk4: \
	crown-editor-projects-mingw-gtk4
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown-editor config=debug64
editor-mingw-release64-gtk4: \
	crown-editor-projects-mingw-gtk4
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown-editor config=release64

crown-launcher-linux-debug64: \
	build/projects/linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown-launcher config=debug64
crown-launcher-linux-release64: \
	build/projects/linux
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/linux crown-launcher config=release64

crown-launcher-mingw-debug64: \
	build/projects/mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown-launcher config=debug64
crown-launcher-mingw-release64: \
	build/projects/mingw
	"$(MAKE)" -j$(MAKE_JOBS) -R -C build/projects/mingw crown-launcher config=release64

.PHONY: docs
docs:
	"$(MAKE)" -C docs/ html

SAMPLES_OS=$(OS)
SAMPLES_PLATFORM=$(OS)
ifneq (,$(filter MSYS% MINGW%,$(UNAME)))
ifneq (,$(or $(MINGW),$(MINGW_PREFIX)))
	MINGW ?= $(MINGW_PREFIX)
	SAMPLES_OS=mingw
	SAMPLES_PLATFORM=windows
	EXE_PREFIX=./
endif
endif

ifeq ($(SAMPLES_OS),windows)
	SAMPLES_OS=$(or $(MSVC),vs2026)
endif

ifneq (,$(filter $(MSVC_TARGETS),$(SAMPLES_OS)))
	SAMPLES_BIN=build/$(SAMPLES_OS)/bin
	EXE_PREFIX=./
else
	SAMPLES_BIN=build/$(SAMPLES_OS)64/bin
endif

.PHONY: 00-empty
00-empty: $(SAMPLES_OS)-development64
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --source-dir "$(realpath samples/$@)" --map-source-dir core "$(realpath samples)" --compile --platform $(SAMPLES_PLATFORM)
.PHONY: 01-physics
01-physics: $(SAMPLES_OS)-development64
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --source-dir "$(realpath samples/$@)" --map-source-dir core "$(realpath samples)" --compile --platform $(SAMPLES_PLATFORM)
.PHONY: 02-animation
02-animation: $(SAMPLES_OS)-development64
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --source-dir "$(realpath samples/$@)" --map-source-dir core "$(realpath samples)" --compile --platform $(SAMPLES_PLATFORM)
.PHONY: 03-joypad
03-joypad: $(SAMPLES_OS)-development64
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --source-dir "$(realpath samples/$@)" --map-source-dir core "$(realpath samples)" --compile --platform $(SAMPLES_PLATFORM)

.PHONY: 04-vehicle
04-vehicle: $(SAMPLES_OS)-development64
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --source-dir "$(realpath samples/$@)" --map-source-dir core "$(realpath samples)" --compile --platform $(SAMPLES_PLATFORM)

.PHONY: samples
samples: 00-empty 01-physics 02-animation 03-joypad 04-vehicle

.PHONY: run-00-empty
run-00-empty: 00-empty
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --data-dir "$(realpath samples/$<_$(SAMPLES_PLATFORM))" $(RUN_ARGS)
.PHONY: run-01-physics
run-01-physics: 01-physics
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --data-dir "$(realpath samples/$<_$(SAMPLES_PLATFORM))" $(RUN_ARGS)
.PHONY: run-02-animation
run-02-animation: 02-animation
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --data-dir "$(realpath samples/$<_$(SAMPLES_PLATFORM))" $(RUN_ARGS)
.PHONY: run-03-joypad
run-03-joypad: 03-joypad
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --data-dir "$(realpath samples/$<_$(SAMPLES_PLATFORM))" $(RUN_ARGS)
.PHONY: run-04-vehicle
run-04-vehicle: 04-vehicle
	cd $(SAMPLES_BIN) && $(EXE_PREFIX)crown-development$(EXE_SUFFIX) --data-dir "$(realpath samples/$<_$(SAMPLES_PLATFORM))" $(RUN_ARGS)

.PHONY: clean-samples
clean-samples:
	-@rm -rf samples/00-empty_*
	-@rm -rf samples/01-physics_*
	-@rm -rf samples/02-animation_*
	-@rm -rf samples/03-joypad_*
	-@rm -rf samples/04-vehicle_*

.PHONY: clean-docs
clean-docs:
	-@rm -rf build/docs

.PHONY: codespell
codespell:
	@codespell docs src tools \
		--ignore-words=scripts/codespell-dictionary.txt \
		--skip "*.ttf.h,*.css,*.jpg,*.png,*.svg,*.xcf,docs/_themes,tools/level_editor/resources/theme/Adwaita,tools/level_editor/resources/theme/Default,tools/po" \
		-q4 # 4: omit warnings about automatic fixes that were disabled in the dictionary.

.PHONY: cppcheck
cppcheck:
	@cppcheck src \
		--includes-file=scripts/cppcheck/includes.txt \
		--suppressions-list=scripts/cppcheck/suppressions.txt \
		--enable=all \
		--quiet \
		--force # Check all configurations.

.PHONY: format-sources
format-sources:
	@scripts/uncrustify/format-all.sh -j $(MAKE_JOBS) --enable-tools

.PHONY: clean
clean: clean-samples
	@echo Cleaning...
ifeq ($(OS), linux)
	-@"$(MAKE)" -R -C 3rdparty/luajit/src clean -s
endif
	-@rm -rf 3rdparty/bgfx/.build
	-@rm -rf 3rdparty/bimg/.build
	-@rm -rf build
