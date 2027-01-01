.. meta::
    :description: Prerequisites and build instructions for compiling Crown Engine from source.

========
Building
========

Getting Source
==============

.. code::

	git clone https://github.com/crownengine/crown.git

Prerequisites
=============

Android
-------

1. Install Android NDK (>= r21e LTS):

	* https://developer.android.com/ndk/downloads

2. Set NDK path and ABI version:

.. code::

	export ANDROID_NDK_ROOT=<android_ndk>
	export ANDROID_NDK_ABI=23

3. Install LuaJIT dependencies:

.. tabs::

	.. group-tab:: Ubuntu >= 20.04

		.. code::

			sudo apt-get install libc6-dev-i386

	.. group-tab:: Arch Linux

		.. code::

			sudo pacman -S lib32-glibc

4. :ref:`Build for Android<build_android>`.

HTML5
-----

1. Install emsdk:

   * https://emscripten.org/docs/getting_started/downloads.html

2. Set emsdk path:

.. code::

	export EMSCRIPTEN=<emsdk>/upstream/emscripten

3. :ref:`Build for HTML5<build_html5>`.

Linux
-----

1. Install dependencies:

.. tabs::

	.. group-tab:: Ubuntu >= 20.04

		.. code::

			sudo apt install build-essential mesa-common-dev libgl1-mesa-dev \
			libpulse-dev libxrandr-dev libdecor-0-dev libcurl4-openssl-dev libc6-dev-i386 libgtk-3-dev gettext

			sudo add-apt-repository ppa:vala-team
			sudo apt install valac

			# Optionally, to build docs:
			sudo apt-get install python3-sphinx

		.. note::

			If you encounter any errors while adding the Vala PPA, please update
			``ca-certificates`` first:

			.. code::

				sudo apt update
				sudo apt install ca-certificates

	.. group-tab:: Arch Linux

		.. code::

			sudo pacman -S base-devel libglvnd libpulse libx11 libxrandr \
			libdecor lib32-glibc gtk3 gettext vala

			# Optionally, to build docs:
			sudo pacman -S python-sphinx

2. :ref:`Build for Linux<build_linux>`.

.. _pre_windows_msys2:

Windows (MSYS2)
---------------

1. Install MSYS2:

	* https://www.msys2.org/

2. Add MSYS2 bin to your PATH; for a default install this would be:

.. code::

	C:\msys64\usr\bin

3. In an MSYS2 shell, install the MINGW64 compiler for the engine and the
   UCRT64 dependencies for the editor and launcher.

.. code::

	pacman -S --needed make gettext mingw-w64-x86_64-{gcc,pkgconf} \
		mingw-w64-ucrt-x86_64-{gcc,pkgconf,gtk3,sassc,vala}

	# Optional documentation
	pacman -S --needed mingw-w64-ucrt-x86_64-python-sphinx

4. :ref:`Build for Windows (MSYS2)<build_msys2>`.

Windows (VS Code)
-----------------

1. Install Visual Studio Code:

	* https://code.visualstudio.com

2. Install C/C++ extension for VS Code:

   * https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools

3. :ref:`Install MSYS2 <pre_windows_msys2>`.

4. :ref:`Build for Windows (VS Code) <build_vs_code>`.

Windows (Visual Studio)
-----------------------

1. Install Visual Studio 2022 or Visual Studio 2026 with the
   **Desktop development with C++** workload and a Windows SDK.

	* https://visualstudio.microsoft.com/downloads

2. Install :ref:`MSYS2 <pre_windows_msys2>` and add ``C:\msys64\usr\bin`` to
   your PATH.

3. In an MSYS2 shell, install GNU Make and Coreutils:

.. code::

	pacman -S --needed make coreutils

4. :ref:`Build for Windows (Visual Studio) <build_msvc>`.

Build
=====

.. _build_android:

Android
-------

.. code::

	make android-arm-release MAKE_JOBS=4

.. _build_html5:

HTML5
-----

.. code::

	make wasm-release MAKE_JOBS=4
	make wasm64-release MAKE_JOBS=4

.. _build_linux:

Linux
-----

Build the development runtime and the release editor.

.. code::

	make linux-development64 MAKE_JOBS=4
	make editor-linux-release64 MAKE_JOBS=4

.. _build_msys2:

Windows (MSYS2)
---------------

Build the development runtime in an MSYS2 MINGW64 shell.

.. code::

	export MINGW="$MINGW_PREFIX"
	make mingw-development64 MAKE_JOBS=4

Then open an MSYS2 UCRT64 shell in the same checkout to build the editor
and launcher.

.. code::

	export MINGW="$MINGW_PREFIX"
	make editor-mingw-release64 MAKE_JOBS=4
	make crown-launcher-mingw-release64 MAKE_JOBS=4

.. _build_vs_code:

Windows (VS Code)
-----------------

Use the MSYS2 shells in the integrated terminal and follow the
:ref:`MSYS2 build instructions <build_msys2>`.

.. _build_vs_2022:
.. _build_vs_2026:
.. _build_msvc:

Windows (Visual Studio)
-----------------------

1. Open the **x64 Native Tools Command Prompt** for your Visual Studio
   version in the repository root.

.. code::

	# Visual Studio 2022
	make vs2022-development64 MAKE_JOBS=4

	# Visual Studio 2026
	make vs2026-development64 MAKE_JOBS=4

2. To build the editor and launcher, follow the UCRT64 steps in the
   :ref:`MSYS2 build instructions <build_msys2>`.
