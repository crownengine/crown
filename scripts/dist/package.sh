#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2012-2026 Daniele Bartolini et al.

set -eu

. scripts/dist/version.sh

NOCONFIRM=0
BRANCH=""
TARGET_SUFFIX=""
ARGS=()

while [ $# -gt 0 ]; do
	case "$1" in
	-h|--help)
		echo "Usage: $0 [options] <platform> <arch>"
		echo ""
		echo "Options:"
		echo "  --noconfirm  Skip any user confirmations."
		echo "  --gtk4       Build the editor with GTK4."
		echo ""
		echo "Examples:"
		echo "$0 android arm64    # Create android-arm64 package. Version is inferred from config.h."
		echo "$0 linux x64 master # Create linux-x64 package. Append \"-master-<commit>\" to version name."
		echo ""
		exit 0
		;;
	--noconfirm)
		NOCONFIRM=1
		shift
		;;
	--branch)
		BRANCH="$2"
		shift 2
		;;
	--gtk4)
		TARGET_SUFFIX="-gtk4"
		shift
		;;
	-*)
		echo "Unknown option $1"
		exit 1
		;;
	*)
		ARGS+=("$1")
		shift
		;;
	esac
done

set -- "${ARGS[@]}"

PLATFORM=${1-}
ARCH=${2-}

# Validate platform/arch combination.
if [ "${PLATFORM}" = "android" ]; then
	if [ "${ARCH}" != "arm" ] && [ "${ARCH}" != "arm64" ]; then
		echo "Invalid architecture ${ARCH}"
		exit 1
	fi
elif [ "${PLATFORM}" = "html5" ]; then
	if [ "${ARCH}" != "wasm" ] && [ "${ARCH}" != "wasm64" ]; then
		echo "Invalid architecture ${ARCH}"
		exit 1
	fi
elif [ "${PLATFORM}" = "linux" ]; then
	if [ "${ARCH}" != "x64" ]; then
		echo "Invalid architecture ${ARCH}"
		exit 1
	fi
elif [ "${PLATFORM}" = "windows" ]; then
	if [ "${ARCH}" != "x64" ] && [ "${ARCH}" != "x32" ]; then
		echo "Invalid architecture ${ARCH}"
		exit 1
	fi
else
	echo "Invalid platform ${PLATFORM}"
	exit 1
fi

VERSION=$(crown_version)
BUILD_JOBS=$(nproc)

if [ "${BRANCH}" != "" ]; then
	VERSION_SUFFIX="-${BRANCH}-"$(git rev-parse --short HEAD)
else
	VERSION_SUFFIX=
fi

# Destination folder.
TARGETNAME=${PLATFORM}-${ARCH}
VERSIONNAME=crown-"${VERSION}""${VERSION_SUFFIX}"
PACKAGENAME="${VERSIONNAME}"-"${TARGETNAME}"

if [ "${NOCONFIRM}" -eq 0 ]; then
	echo "Crown '${VERSION}' will be packaged as '${PACKAGENAME}'"
	echo "Continue? [y/N]"
	read -r answer
	if [ "${answer}" != "y" ] && [ "${answer}" != "Y" ]; then
		echo "Bye."
		exit;
	fi
fi

# Build engine and tools.
if [ "${PLATFORM}" = "android" ]; then
	make android-"${ARCH}"-development MAKE_JOBS="${BUILD_JOBS}"
	make android-"${ARCH}"-release MAKE_JOBS="${BUILD_JOBS}"
elif [ "${PLATFORM}" = "html5" ]; then
	make "${ARCH}"-development MAKE_JOBS="${BUILD_JOBS}"
	make "${ARCH}"-release MAKE_JOBS="${BUILD_JOBS}"
elif [ "${PLATFORM}" = "linux" ]; then
	make docs
	make linux-development32 MAKE_JOBS="${BUILD_JOBS}"
	make linux-development64 MAKE_JOBS="${BUILD_JOBS}"
	make "crown-editor-theme${TARGET_SUFFIX}"
	make "editor-linux-release64${TARGET_SUFFIX}" MAKE_JOBS="${BUILD_JOBS}"
	if [ "${BRANCH}" != "" ]; then
		make linux-debug32 MAKE_JOBS="${BUILD_JOBS}"
		make linux-debug64 MAKE_JOBS="${BUILD_JOBS}"
		make "editor-linux-debug64${TARGET_SUFFIX}" MAKE_JOBS="${BUILD_JOBS}"
	fi
	make crown-launcher-linux-release64 MAKE_JOBS="${BUILD_JOBS}"
	make linux-release64 MAKE_JOBS="${BUILD_JOBS}"
elif [ "${PLATFORM}" = "windows" ]; then
	if [ "${ARCH}" = "x64" ]; then
		export MINGW=/mingw64
		export PATH="${MINGW}/bin:${PATH}"
		make mingw-development64 MAKE_JOBS="${BUILD_JOBS}"
		make mingw-release64 MAKE_JOBS="${BUILD_JOBS}"

		# Build the editor and launcher and collect their dependencies in UCRT64.
		MSYSTEM=UCRT64 CHERE_INVOKING=1 bash --login -s -- "${BUILD_JOBS}" "${TARGET_SUFFIX}" <<-'UCRT64'
			set -euo pipefail

			BUILD_JOBS=$1
			TARGET_SUFFIX=$2
			export MINGW="${MINGW_PREFIX}"
			DEST=build/mingw64

			make docs
			make "crown-editor-theme${TARGET_SUFFIX}"
			make "editor-mingw-release64${TARGET_SUFFIX}" MAKE_JOBS="${BUILD_JOBS}"
			make crown-launcher-mingw-release64 MAKE_JOBS="${BUILD_JOBS}"

			# Copy the editor's runtime DLLs from the active MSYS2 environment.
			ldd "${DEST}/bin/crown-editor-release.exe" \
				| grep -o "${MINGW}/bin/.*\.dll" \
				| xargs -I{} cp "{}" "${DEST}/bin"

			# GTK helpers and additional DLLs.
			cp "${MINGW}"/bin/fc-{cache,cat,list,match,pattern,query,scan,validate}.exe \
				"${MINGW}"/bin/gdbus.exe \
				"${MINGW}"/bin/gdk-pixbuf-query-loaders.exe \
				"${MINGW}"/bin/gspawn-win64-helper{,-console}.exe \
				"${MINGW}"/bin/gtk-update-icon-cache.exe \
				"${MINGW}"/bin/liblzma-5.dll \
				"${MINGW}"/bin/librsvg-2-2.dll \
				"${MINGW}"/bin/libxml2-16.dll \
				"${DEST}/bin"

			if [ "${TARGET_SUFFIX}" = "" ]; then
				cp "${MINGW}"/bin/gtk-query-immodules-3.0.exe "${DEST}/bin"
			fi

			# GDK pixbuf loaders.
			PIXBUF=lib/gdk-pixbuf-2.0/2.10.0
			mkdir -p "${DEST}/${PIXBUF}/loaders"
			cp "${MINGW}/${PIXBUF}"/loaders/*pixbufloader*.dll "${DEST}/${PIXBUF}/loaders"
			cp "${MINGW}/${PIXBUF}/loaders.cache" "${DEST}/${PIXBUF}"

			# GLib schemas and icon themes.
			mkdir -p "${DEST}/share/glib-2.0/schemas" "${DEST}/share/icons/Adwaita"
			cp "${MINGW}/share/glib-2.0/schemas/gschemas.compiled" "${DEST}/share/glib-2.0/schemas"
			cp -r "${MINGW}"/share/icons/Adwaita/{icon-theme.cache,index.theme,scalable,symbolic,cursors} "${DEST}/share/icons/Adwaita"
			cp -r "${MINGW}/share/icons/hicolor" "${DEST}/share/icons"
		UCRT64

		mv build/mingw64 build/windows64 # Rename mingw* to windows*.
	else
		export MINGW=/mingw32
		export PATH="${MINGW}/bin:${PATH}"
		make -B mingw-development32 MAKE_JOBS="${BUILD_JOBS}"

		mv build/mingw32 build/windows32 # Rename mingw* to windows*.
	fi
fi

# Strip unnecessary files from build dir.
find build -iname 'obj'               \
	-o -iname     'projects'          \
	-o -wholename 'android-*/bin/jit' \
	-o -iname     '*.a'               \
	-o -iname     '*.exp'             \
	-o -iname     '*.ilk'             \
	-o -iname     '*.lib'             \
	-o -iname     'bgfx-*'            \
	-o -iname     'bimg_decode-*'     \
	-o -iname     'bimg_encode-*'     \
	-o -iname     'bimg-*'            \
	-o -iname     'bullet-*'          \
	-o -iname     'bx-*'              \
	| tr '\n' '\0'                    \
	| xargs -0 -n1 rm -rf

# Create release package from build dir.
DISTDIR=dist
PARTIALSDIR="${DISTDIR}"/"${VERSIONNAME}"/partials
PARTIALPACKAGE="${PARTIALSDIR}"/"${PACKAGENAME}"
mkdir -p "${PARTIALPACKAGE}"
mv build "${PARTIALPACKAGE}"/platforms

if [ "${PLATFORM}" = "linux" ] || [ "${PLATFORM}" = "windows" ]; then
	if [ "${ARCH}" = "x64" ]; then
		# Copy exporters, samples etc. to package dir.
		cp    LICENSE   "${PARTIALPACKAGE}"
		cp -r exporters "${PARTIALPACKAGE}"
		cp -r samples   "${PARTIALPACKAGE}"
		mv    "${PARTIALPACKAGE}"/samples/core "${PARTIALPACKAGE}"
		if [ "${PLATFORM}" = "linux" ] && [ -d "${PARTIALPACKAGE}"/platforms/linux64/bin/po ]; then
			mv "${PARTIALPACKAGE}"/platforms/linux64/bin/po "${PARTIALPACKAGE}"
		elif [ "${PLATFORM}" = "windows" ] && [ -d "${PARTIALPACKAGE}"/platforms/windows64/bin/po ]; then
			mv "${PARTIALPACKAGE}"/platforms/windows64/bin/po "${PARTIALPACKAGE}"
		fi

		# 'docs/html' is the new 'docs' folder.
		mv    "${PARTIALPACKAGE}"/platforms/docs "${PARTIALPACKAGE}" # Move docs outside of 'platforms'.
		mv    "${PARTIALPACKAGE}"/docs/html "${PARTIALPACKAGE}"/html
		rm -r "${PARTIALPACKAGE}"/docs
		mv    "${PARTIALPACKAGE}"/html "${PARTIALPACKAGE}"/docs

		if [ "${PLATFORM}" = "linux" ]; then
			# Copy crown-launcher.
			mv "${PARTIALPACKAGE}"/platforms/linux64/bin/crown-launcher-release "${PARTIALPACKAGE}"/crown-launcher

			# Copy app icon and .desktop file.
			cp tools/level_editor/resources/org.crownengine.Crown.desktop "${PARTIALPACKAGE}"
			cp tools/level_editor/resources/icons/hicolor/scalable/apps/org.crownengine.Crown.svg "${PARTIALPACKAGE}"
		elif [ "${PLATFORM}" = "windows" ]; then
			# Copy crown-launcher.
			mv "${PARTIALPACKAGE}"/platforms/windows64/bin/crown-launcher-release.exe "${PARTIALPACKAGE}"/crown-launcher.exe
		fi
	fi
fi

# Compress dist directory preserving file attributes.
tar -czf "${DISTDIR}"-"${TARGETNAME}".tar.gz "${DISTDIR}"
