Changelog
=========

.. _v0.66.0:

:ref:`0.66.0 --- DD MMM YYYY <v0.66.0>`
---------------------------------------

**New Features and Improvements**

* Tools: color inputs now support editing alpha and previewing transparency.
* Tools: added a shader library property to materials.
* Tools: Lua suggestions in the Command Bar now show their types.
* Tools: moved the Command Bar to the statusbar.
* Tools: removed delays when connecting to runtime and data compiler.
* Tools: added a new Material Editor.
* Tools: release deployments now strip Lua debug symbols.
* Tools: added an option to import materials with packed roughness, metallic and ambient occlusion textures.
* Tools: Android deployments now declare the application as a game.
* Tools: added support for importing transparent materials.
* Tools: added preferences to adjust the viewport camera's FOV, near range and far range.
* Tools: the Deploy dialog now remembers settings and the selected platform for each project.
* Tools: lua paths are now clickable in the Console.
* HTML5: added support to wasm64.
* Runtime: added ``--render-config`` to override the boot config's render configuration.
* Runtime: added ``--headless`` mode.
* Runtime: HTML5: worker pool size now matches the number of logical processors reported by the browser.
* Runtime: reduced frame rate while the main window is unfocused.
* Runtime: x86 builds of the runtime and tools now require SSE4.2 support.
* Runtime: joints can now be configured to enable/disable collisions between connected actors.
* Runtime: HTML5: added support for passing command-line arguments through HTML and URL query parameters.
* Runtime: HTML5: added keyboard locking with a confirmation fallback when leaving the page.
* Runtime: added an asynchronous HTTP(S) client.
* Runtime: added ``--bundle-url`` to load bundles over HTTP(S).
* Runtime: added a splashscreen while the runtime is starting. On Linux and Windows, skip it with ``--no-splash`` or ``splash = false`` in ``boot.config``.
* Runtime: improved rendering performance with cascaded shadows.
* Runtime: improved rendering performance by reusing material lighting calculations.
* Runtime: reduced directional shadow projection overhead.
* Runtime: moved light and ambient color conversion to the CPU.
* Runtime: added support for transparent mesh materials.
* Runtime: reduced OpenAL overhead by caching some data.
* Runtime: HTML5: canvas rendering now uses the browser's device pixel ratio by default.
* Runtime: added the ``target_frame_rate`` boot setting.
* Runtime: exposed game time in seconds since world creation to material shaders as ``u_time``.
* Runtime: added support for decals.
* Data Compiler: added ``--strip`` to remove Lua debug symbols.
* Lua: ``Material.set_texture()`` now accepts ``nil`` to bind the default texture.
* Lua: added ``Window.has_focus()``.
* Lua: added the ``Http`` API.
* Lua: added ``Window.cursor_mode()``.
* Lua: added ``World.set_sound_pitch()`` to change the playback pitch of a sound.
* Lua: added ``Device.user_agent()`` to query the browser's user agent on HTML5.
* Lua: added ``Window.pixel_density()`` to convert window coordinates to backbuffer pixels.
* Lua: added ``Device.target_frame_rate()`` and ``Device.frame_delta_time()`` to query the target frame rate and unsmoothed frame time.
* Lua: added ``Device.set_render_scale()`` to change the scene render scale at runtime.
* Lua: added ``physics_update(world, dt)`` unit script callback, called after each physics substep.
* Lua: added ``Device.execute_console_command()``.
* Samples: added touchscreen controls to the physics and animation samples.
* Samples: reduced shadow map sizes in the HTML5 physics sample.
* Samples: reduced the shadow filtering cost in the HTML5 physics sample.

**Fixes**

* Tools: texture settings now expose ``mip_skip_largest`` to skip the largest mip levels.
* Tools: improved loading performance for large resource files.
* Tools: fixed object properties showing ``General`` instead of the object's type name.
* Tools: fixed numeric inputs displaying unclamped values after leaving edit mode.
* Tools: fixed input widgets clearing text selections when opening their context menus.
* Tools: fixed Escape closing the color picker when cancelling a numeric edit.
* Tools: fixed angle inputs returning unclamped values.
* Tools: fixed Android APKs failing to install on newer Android versions.
* Tools: hide glTF buffer files in the project browser.
* Tools: FBX import now skips area and volume lights and preserves their transforms and children.
* Tools: fixed distorted compass axes when the camera is far from the world origin.
* Tools: Windows: fixed development builds failing to start after deployment.
* Tools: HTML5: fixed missing source maps in debug and development deployments.
* Tools: Windows: fixed ``--deploy`` accepting Android ARMv7-A targets.
* Tools: Windows: fixed AVIF and HEIF image loader errors.
* Tools: fixed compilation errors when re-importing a mesh after removing nodes from the source file.
* Runtime: HTML5: fixed ``Window.show_cursor()`` having no effect.
* Runtime: fixed ``Gui`` drawing depth not being honored in some cases.
* Runtime: Linux: fix a Window-related race at shutdown.
* Runtime: fixed lighting artifacts.
* Runtime: fixed material memory leaks at shutdown.
* Runtime: HTML5: fixed shutdown callbacks and resource cleanup when quitting.
* Runtime: HTML5: fixed blocking the browser's main thread during initialization and shutdown.
* Runtime: HTML5: reduced deployment size.
* Runtime: Linux: fixed missing audio on some systems.
* Runtime: Windows: reduced deployment size.
* Runtime: rolling and spinning friction now default to zero to allow objects to tip naturally.
* Runtime: lowered the default sleeping threshold to let slowly moving bodies settle before sleeping.
* Runtime: HTML5: fixed unhandled pointer-lock errors and repeated retries when raw mouse input is unavailable.
* Runtime: HTML5: fixed mouse look remaining active in the physics sample after the browser releases pointer lock.
* Runtime: HTML5: fixed touching or releasing one finger incorrectly affecting other held fingers.
* Runtime: fixed valid touchscreen contacts being ignored on Android and HTML5.
* Runtime: Android: fixed touch inputs remaining pressed after a gesture is cancelled.
* Runtime: fixed touch inputs remaining pressed after focus loss on Android and HTML5.
* Runtime: Android: fixed ``Device.quit()`` not closing the application.
* Runtime: Android: restored default handling of unmapped keys, including volume and Back.
* Runtime: fixed a crash when streaming mono Ogg Vorbis sounds.
* Runtime: HTML5: fixed audio dropouts when changing the pitch of looping WAV sounds.
* Runtime: HTML5: fixed startup audio staying silent after the player interacts with the page.
* Runtime: fixed child transforms lagging behind physics-driven parents.
* Runtime: fixed a crash when loading levels without units in builds with resource reloading enabled.
* Runtime: fixed smoothed timestep spikes at startup.
* Runtime: the mouse wheel axis now accumulates movement within each frame and resets to zero between frames.
* Runtime: Linux: fixed duplicate mouse wheel events on X11.
* Runtime: fixed skydome distortion when the camera is far from the world origin.
* Data Compiler: texture ``mip_skip_largest`` now skips the largest mip levels; unused ``mip_skip_smallest`` settings produce a warning.
* Data Compiler: fixed a crash when restoring projects with large dependency lists.
* Data Compiler: fixed a buffer overflow when compiling shaders with overly long uniform names.
* Data Compiler: fixed duplicate uniform metadata for uniforms shared across shader stages.
* Data Compiler: fixed shader compilation continuing after shader library parsing errors.
* Data Compiler: fixed crashes when compiling glTF resources.
* Data Compiler: fixed importing meshes and triangle colliders with indices exceeding the 16-bit range.
* Data Compiler: fixed intermittent ``Geometry redefined`` errors when compiling OBJ and FBX meshes.
* Data Compiler: fixed uninitialized bytes in compiled level sound data.
* Data Compiler: fixed compilation errors caused by previously imported area and volume lights.
* Lua: fixed missing error messages and stack traces in builds without LuaJIT.
* Samples: fixed a crash on startup in the joypad sample.
* Docs: added licenses and third-party notices to binary packages.

.. _v0.65.0:

:ref:`0.65.0 --- 28 Sep 2026 <v0.65.0>`
---------------------------------------

**New Features and Improvements**

* Tools: added snapping and precision modes to numeric entries.
* Tools: added thumbnails and icon view to the Resource Chooser.
* Tools: added the ability to create temporary projects from the Projects panel.
* Tools: added the ability to move objects to the camera view with ``Ctrl+Alt+F``.
* Tools: imported models will now assign a default animation to imported state machines.
* Tools: searching large projects in the Project Browser is now much quicker.
* Tools: optimized vertical space usage in the editor windows by moving the menubar into the titlebar. Also, properties in the Inspector are now better packed.
* Tools: increased icons density in the Project Browser by removing excessive padding and margins.
* Tools: property grids' widgets now better adapt when the containing panel is resized horizontally.
* Tools: added an automatic check for new versions. Access to the internet can be disabled in the preferences.
* Tools: improved performance of HSV color picker.
* Tools: added the ability to filter projects in the Projects List.
* Tools: resource inputs for units, textures and materials now show a thumbnail and a tooltip with additional info.
* Tools: add 'New Package...' menu entry in the Project Browser.
* Tools: added the ability do delete resources in the Project Browser via ``Delete`` keyboard shortcut.
* Tools: resources and folders can now be revealed while the Project Browser is in search mode.
* Tools: opening levels now uses the Resource Chooser.
* Tools: added importing and editing of named material slots for meshes.
* Tools: added importing of glTF 2.0 scenes in ``.gltf`` and ``.glb`` formats.
* Tools: files can now be imported from the Project Browser by right-clicking on them and choosing ``Import...``.
* Tools: added actor's collider visualization to the Unit Editor.
* Tools: added the ability to filter resources by type in the Project Browser.
* Runtime: added support for MP3 sound files.
* Runtime: added triplanar mapping support to the mesh shader (``+TRIPLANAR`` and ``+TRIPLANAR_LOCAL``).
* Runtime: added a new Vignette post-processing effect.
* Runtime: animated meshes have now correct pre-computed bounds.
* Runtime: added fog support to unlit materials and a new ``+NO_FOG`` option to the ``mesh`` shader.
* Runtime: HTML5: added fullscreen support.
* Runtime: Windows: added fullscreen support.
* Runtime: added support for multiple materials on a single mesh.
* Runtime: reduced shadow-mapping imperfections with a new configurable normal-offset bias.
* Runtime: improved local lights shadow resolution by better allocating atlas tiles.
* Runtime: added support for light cookies.
* Data Compiler: improved performances by compiling resources in parallel.
* Data Compiler: identical geometries inside meshes are now automatically deduplicated.
* Data Compiler: fixed compiling colliders when unit's prefab misses some properties.
* Lua: added ``Window.is_fullscreen()``.
* Lua: added ``Device.scoped_autoload_begin()`` and ``Device.scoped_autoload_end()``.
* Lua: added ``PhysicsWorld.actor_create_sphere()``, ``actor_create_capsule()``, ``actor_create_box()`` and ``actor_set_collider_params()``.
* Lua: added ``RenderWorld.mesh_has_material()`` and a new ``slot`` parameter to ``mesh_set_material()``.
* Lua: added ``RenderWorld.light_set_cookie()`` and ``light_set_cookie_scale_and_offset()``.
* Lua: added a new ``normal_bias`` parameter to ``RenderWorld.light_set_shadow_bias()`` and a corresponding return value to ``light_shadow_bias()``.

**Fixes**

* Tools: the transform component will now allow negative scaling values.
* Tools: pressing the ESC key on a numeric entry will now exit it from edit mode.
* Tools: numeric entries now use a distinct visual style when not in edit mode.
* Tools: fixed loaded units not honoring the ``cast_shadows`` property in some circumnstances.
* Tools: fixed importing relocated textures from FBX and OBJ models.
* Tools: fixed an issue with numeric entries that generated unwanted undo steps in some cases.
* Tools: fixed launcher calling the wrong runtime.
* Tools: Windows: fixed launcher command line interface.
* Tools: fixed a numeric entries discarding values at the beginning of a drag.
* Tools: fixed resource chooser clearing its search entry when closed.
* Tools: fixed confirming the selected resource with Enter in the resource chooser.
* Tools: fixed case-sensitive searching in the resource chooser.
* Tools: fixed missing or outdated thumbnails in the Project Browser.
* Tools: fixed a crash when generating thumbnails for resources with numeric names.
* Tools: fixed warnings when deleting sounds in the Level Editor.
* Tools: fixed rotation inputs not reading values in some cases.
* Tools: fixed a crash when changing resource properties in some cases.
* Tools: FBX: mult-clip models will now correctly import all animations.
* Tools: fixed the Project Browser hanging when searching projects with many thumbnails.
* Tools: Windows: fixed numeric input drag release.
* Tools: fixed scale/rotate gizmo rings being activated too far from their visible outline.
* Tools: fixed multiple undo steps being generated when picking colors from the screen.
* Tools: fixed inhibited Ctrl key when dragging an object into the Editor View.
* Tools: fixed handling units with deep children hierarchies.
* Tools: fixed rare editor lockups.
* Tools: fixed revealing a resource while the Project Browser was in search mode.
* Tools: fixed search bar not resetting when switching to another new level.
* Tools: fixed new sound sources defaulting to a nonexistent sound resource.
* Tools: FBX: fixed importing embedded textures without file extensions.
* Tools: fixed stale thumbnails being shown for newly added resources.
* Tools: fixed slow thumbnail generation with units containing many mesh renderers.
* Tools: fixed editor freezes when re-importing large scenes.
* Tools: fixed slow loading of large levels/units while the place tool is selected.
* Tools: fixed slow opening and closing of the Unit Editor with large units.
* Tools: fixed resource editors retaining stale state when switching projects.
* Tools: fixed Projects List's viewport turning black when displaying long strings of text.
* Tools: fixed selection synchronization between the Unit Editor's Object Tree and viewport.
* Tools: fixed accidental deletion or duplication of the root object in the Object Tree.
* Tools: fixed physics actors not following moved units in the Level Editor and Unit Editor.
* Runtime: the camera now ignores the scaling component in its transform.
* Runtime: fixed rendering of outlines on skinned meshes.
* Runtime: fixed the resource loader blocking forever in some cases.
* Runtime: HTML5: fixed a crash when loading large packages.
* Runtime: HTML5: fixed decoding of BC4 and BC5 textures.
* Runtime: HTML5: fixed a crash when launching large games.
* Runtime: respect fullscreen setting in boot.config.
* Runtime: HTML5: fixed a number of lighting artifacts.
* Runtime: fixed rendering artifacts when using bloom with high light intensities.
* Runtime: fixed rendering artifacts in objects using the ``mesh`` shader with BC5-encoded normal maps.
* Runtime: fixed albedo texture not being affected by ``u_albedo`` color when using the ``mesh`` shader.
* Runtime: fixed slow package loading on non-html5 platforms.
* Runtime: fixed ``PhysicsWorld.actor_add_impulse_at()`` and ``PhysicsWorld.actor_push_at()`` interpreting their world-space positions as offsets from the actor's center of mass.
* Runtime: fixed ``PhysicsWorld.actor_add_torque_impulse()``, ``PhysicsWorld.actor_push()`` and ``PhysicsWorld.actor_push_at()`` not waking sleeping actors.
* Runtime: fixed physics actors in scaled unit hierarchies not preserving their world scale.
* Runtime: HTML5: fixed low precision issues when sampling normal maps on Chromium browser.
* Runtime: fixed reloading of resources being triggered unconditionally in runtimes with autoload enabled.
* Runtime: fixed drawing with Gui immediately after creating a world.
* Runtime: fixed a crash when deleting a mesh that was attached to a LODGroup.
* Runtime: fixed joint anchors on scaled actors using unscaled local positions.
* Data Compiler: fixed 'type mismatch' errors when compiling materials in some cases.
* Data Compiler: fixed wrong 'required' shader generated for some materials.
* Data Compiler: fixed an error when compiling sound sources with no sound resource.
* Data Compiler: fixed excessive memory usage when compiling units with large meshes and stale meshes being reused across compilation runs.
* Data Compiler: fixed missing mesh dependencies for physics colliders.
* Data Compiler: fixed duplicate mesh cache entries during parallel compilation.
* Data Compiler: fixed warnings when moving or deleting resources.
* Lua: fixed missing ``PhysicsWorld.actor_add_torque_impulse()`` binding.
* Lua: fixed an error when type checking SoundWorld instances.
* Lua: added the documented but missing ``World.destroy_level()`` function.

.. _v0.64.0:

:ref:`0.64.0 --- 10 Aug 2026 <v0.64.0>`
---------------------------------------

**New Features and Improvements**

* Tools: deploy package creation now runs asynchronously to avoid blocking the editor UI.
* Tools: Android: deploy settings now expose configurable min and target SDK versions.
* Tools: Android: deployer now only requires JAVA_HOME, ANDROID_SDK_PATH and ANDROID_NDK_ROOT environment variables.
* Tools: added support for Italian, French and German in the editor UI.
* Tools: added the ability to align the currently selected objects to the editor camera view.
* Tools: added the ability to change the prefab of units.
* Tools: improved performance with large unit trees and improved compatibility with units containing many meshes.
* Tools: sprite importer will now create animation resources only when the sprite has more than one frame.
* Tools: added a new dialog in the Project Browser to explore resource dependencies.
* Tools: added command line support for creating and deploying projects and for importing resources.
* Tools: added ability to move/rename and delete resources from the Project Browser.
* Tools: Lua suggestions in the Command Bar can now be accepted by pressing Tab.
* Tools: the Mover component will no longer push dynamic objects and will also handle intersection with triggers on its own, removing the need for supplemental physics components in a unit.
* Tools: added an option under Preferences -> Viewport to choose the rendering backend used by the editor runtimes.
* Tools: improved rendering performance of selected objects.
* Tools: improved performance when moving many units in the Level Editor.
* Tools: added a new ``stat`` console command to show performance statistics.
* Tools: added a new Color Grading component to adjust the final rendered image.
* Tools: the value in numeric entries can now be changed with a click & drag gesture.
* Tools: adding components to a unit will now open a searchable list organized into component categories.
* Runtime: improved performance when rendering worlds containing many units.
* Runtime: improved performance of sun shadows rendering.
* Runtime: Linux: added a new ``--display-server`` option to select between X11 and Wayland backends. X11 remains the default.
* Runtime: added hot-reloading support for mesh animations.
* Runtime: added configurable shadow distance to the Global Lighting component.
* Runtime: added configurable shadow maps quality to the render settings.
* Runtime: added configurable sun shadow split weight and overlap to the render settings.
* Runtime: sun shadow cascades now blend smoothly across their overlap regions.
* Runtime: fixed units with animated meshes setting other units' transforms to identity.
* Data Compiler/Runtime: identical physics colliders are deduplicated in unit/level resources and shared at runtime to reduce resource size and improve performance.
* Data Compiler: stale unit component overrides are now ignored instead of generating a compile error.
* Lua: added ``Device.open_uri()`` to open URIs with the default program.
* Lua: added ``Device.string_id()`` that returns a 32-bits hash of a string.
* Lua: added ``World.script_world()`` and ``ScriptWorld.broadcast()``.
* Lua: added minimum and maximum corners to the values returned by ``Gui.text_extents()``.

**Fixes**

* Tools: fixed a crash when re-importing resources in some circumnstances.
* Tools: fixed flythrough camera excessive speed when moving diagonally.
* Tools: fixed re-importing existing units sometimes losing component data.
* Tools: fixed imported components not being removed from units when disabled on re-import.
* Tools: Android: packages now set min SDK 24 and target SDK 34 in generated manifests.
* Tools: Android: fixed deploying with debug keystore.
* Tools: fixed excessive resource reloads in some circumnstances.
* Tools: fixed a crash when deleting nested folders in some cases.
* Tools: fixed Project Browser favorites not updating file metadata after resource changes.
* Tools: fixed Project Browser not restoring favorites metadata when the project is loaded.
* Tools: fixed labels not showing for some widgets in the Projects and New Project panels.
* Tools: fixed a warning in the console when interacting with object trees in some cases.
* Tools: fixed unit component sync after adding, removing or undoing components.
* Tools: fixed undo/redo not being restored after a resource failed to load in the database.
* Tools: fixed sprite units being invisible at start inside the Unit Editor.
* Tools: fixed the Preview panel in the Sprite Importer not being updated when reimporting sprites.
* Tools: fixed opening a project via command line.
* Tools: fixed importing empty materials from FBX and OBJ models in some cases.
* Tools: fixed importing roughness and metallic textures from Blender-exported FBX models.
* Tools: fixed Import button in FBX dialog being erroneously disabled in some cases.
* Tools: fixed a number of issues with Lua suggestions in the Command Bar.
* Tools: fixed LOD Group component not being generated when importing models with LODs starting at non-zero indices.
* Tools: fixed a number of issues when duplicating objects and resources.
* Tools: fixed the camera's minimum near and far ranges in the Inspector.
* Tools: fixed excessive Lua temporaries usage when manipulating many objects.
* Tools: fixed a crash when undoing the creation of units containing LODs.
* Tools: fixed a glitch when setting color values in the Inspector.
* Tools: fixed rendering of local light's wireframes.
* Tools: fixed objects lagging behind one frame when manipulated in the viewport.
* Tools: fixed the "Timeout was reached" error when deploying large projects.
* Tools: fixed input in rotation properties.
* Runtime: fixed keyframed physics actors being created with non-zero mass, which made material restitution behave incorrectly.
* Runtime: fixed ``PhysicsWorld.actor_set_kinematic()`` not updating mass/inertia.
* Runtime: fixed ``PhysicsWorld.actor_set_kinematic()`` not restoring body deactivation when switching actors back from kinematic.
* Runtime: fixed rendering artifacts when sun shadows are disabled in render settings.
* Runtime: fixed a crash when reloading the render config in some cases.
* Runtime: fixed inconsistent precision in omni lights shadow maps.
* Runtime: fixed shadow maps filtering.
* Runtime: fixed shadow maps artifacts on HTML5.
* Runtime: fixed shadow map coverage of omni lights.
* Runtime: fixed local shape transforms not being honored.
* Runtime: fixed rendering artifacts when setting roughness to 0 in materials using the mesh shader.
* Runtime: Linux: fixed wrong initial state of gamepads on some systems.
* Runtime: Linux: fixed a crash on some rendering backends.
* Runtime: fixed a crash caused by animation instances not being released by the state machine when destroyed.
* Runtime: HTML5: fixed MSAA not being enabled.
* Data Compiler: fixed parsing of malformed (but valid and very common) WAV sounds.
* Data Compiler: fixed mesh compilers and importers to better detect and avoid empty meshes from reaching the runtime.
* Lua: fixed ``Quaternion.look()`` returning non-orthonormal rotation matrices.
* Docs: updated Android deploying instructions.
* Docs: updated Importing Scenes with additional info on preparing models for export from DCCs.

.. _v0.63.0:

:ref:`0.63.0 --- 03 Jun 2026 <v0.63.0>`
---------------------------------------

**New Features and Improvements**

* Tools: added a new LOD Group component for managing mesh Level Of Detail. The new component can be automatically imported from scene files or setup manually in the Unit Editor.
* Tools: added the ability to import units from Wavefront OBJ files.
* Tools: added a number new of physics joint components.
* Tools: added the ability to navigate history in the Project Browser via dedicated mouse buttons.
* Tools: added the ability to drag & drop resource properties from the Project Browser to object views.
* Tools: while in flythrough camera mode you can now adjust the movement speed using the mouse wheel and temporarily speed up or slow down it by pressing Shift or Alt respectively.
* Tools: added an option to keep the game window above other windows when running the game from the Level Editor.
* Tools: scenes imported from FBX or OBJ will no longer create colliders by default. An option named 'Create Colliders' has been added to the importer dialogs to enable the previous behavior.
* Tools: added a new object selector dialog with searching support for picking objects in reference properties.
* Tools: it is now possible to unset the current object in reference properties by pressing the Delete key.
* Tools: added drag & drop support to the Level Tree and other object trees.
* Tools: added the ability to import external textures from FBX scenes.
* Tools: added an option to calculate mesh tangents when importing scenes.
* Tools: it is now possible to toggle multiple hide/lock controls in the Level Tree via single click + drag gesture.
* Tools: added masked alpha texture support when importing scenes.
* Tools: holding Ctrl while performing a transform will now temporarily invert the current snapping setting. Previously it would only disable it when snapping was enabled.
* Tools: resource editors will now better handle unexisting resources and automatically close them at exit.
* Tools: the Project Browser now handles the Enter key correctly.
* Runtime: added hot-reloading support for meshes, sounds, fonts, sprites and sprite animations.
* Runtime: added the ability to override render settings in :doc:`boot.config <reference/boot_config>`.
* Runtime: added the ability to specify a configuration file with user-specific settings via the ``user_config`` setting in :doc:`boot.config <reference/boot_config>`.
* Runtime: Linux: it is now possible to run with either OpenGL or Vulkan rendering backends.
* Runtime: added ``physics`` console command to control debug visualizations.
* Runtime: added configurable physics `solver_iterations` and `sleep_threshold` via the `physics` property of :doc:`boot.config <reference/boot_config>`.
* Data Compiler: missing resource references no longer stop data compilation and print a warning instead.
* Data Compiler: the data index is now validated at startup to catch missing data blobs and other edge cases.
* Data Compiler: the shader compiler has been optimized with caching, more parallelism, and by skipping unnecessary work, resulting in much faster material compilation times.
* Lua: added ``GameSave`` singleton to save/load savegames.
* Lua: added a comprehensive set of ``PhysicsWorld.joint_*`` functions for creating and manipulating various joint types.
* Lua: ``print()`` now shows tables in a more readable format.

**Fixes**

* Tools: fixed units not spawning correctly when opened in the Unit Editor.
* Tools: the Project Browser will now exit search mode correctly when ESC is pressed in all cases.
* Tools: fixed an issue where the flythrough camera could continue moving after the Shift key was pressed.
* Tools: fixed an issue that caused a new resource to be erratically created when the ESC key was pressed in the specification dialog.
* Tools: fixed re-importing of units from 3D scene files.
* Tools: fixed transforms in unit resource losing the 'name' property if saved in the Unit Editor.
* Tools: Linux: fixed a number of UI theming issues.
* Tools: fixed a minor serialization issue affecting the .importer_settings file when importing FBX scenes.
* Tools: fixed an issue that caused non-skinned FBX scenes to import materials with SKINNED option enabled in some cases.
* Tools: fixed occasional crashes when closing projects.
* Tools: FBX: fixed reading material properties when the imported scene don't have those defined.
* Tools: FBX: texture are now imported with correct settings based on their usage as specified in the materials.
* Tools: FBX: fixed missing textures in some cases.
* Tools: fixed a crash when rendering outlines while MSAA was enabled.
* Tools: the Project Browser will now exit search mode when asked to navigate history.
* Tools: fixed an issue that caused the Level Tree to scroll to the currently selected item while interacting with other rows.
* Tools: fixed hiding trees of units.
* Tools: fixed viewport camera getting stuck in the current mode when other mouse buttons were pressed.
* Tools: fixed flythrough camera rotating by itself in some circumnstances.
* Tools: fixed tree and list view in the Project Browser not selecting the item under the cursor when the right mouse button is clicked.
* Tools: Windows: fixed warnings when opening external URIs or some resource types.
* Runtime: fixed an issue that caused materials to bind textures to the wrong stage.
* Runtime: fixed a race conditions during application exit.
* Runtime: fixed a race condition when loading resources.
* Runtime: fixed a potential buffer overflow when raycasting animated sprites.
* Data Compiler: fixed generation of meshes with high vertex count.
* Data Compiler: fixed slow mesh compilation.
* Data Compiler: fixed an issue that caused empty meshes to be included in compiled data (leading to runtime crashes on some backends).
* Data Compiler: fixed an issue that caused some meshes to become invisible at runtime due to an error when computing sphere bounds.
* Lua: fixed undefined behavior during instantiation of script components.

.. _v0.62.0:

:ref:`0.62.0 --- 09 Apr 2026 <v0.62.0>`
---------------------------------------

**General**

* Full documentation in HTML and RST format is now included in binary packages.

**New Features and Improvements**

* Tools: the command bar in the Console will now suggest completions when typing Lua expressions.
* Tools: added the ability to Duplicate resources from the Project Browser.
* Tools: added the ability to hide and lock objects in the Level Tree.
* Tools: the Mover component now exposes a configurable ``step_height`` field.
* Runtime: the Mover component has been refactored to improve robustness and fix all issues present in the previous implementation.
* Runtime: meshes can now be set to cast shadows while being invisible.
* Runtime: Android: added support for keyboard, mouse and joypad input devices.
* Runtime: HTML5: added support for joypad input device.
* Runtime: added the ability to select which GPU to boot the renderer with using the new ``renderer.device_id`` field of :doc:`boot.config <reference/boot_config>`.
* Runtime: slightly improved the attenuation of spot and omni lights at the edges of the range.
* Lua: added ``PhysicsWorld.mover_actor_colliding_down()``, ``PhysicsWorld.mover_step_height()`` and ``PhysicsWorld.mover_set_step_height()``.
* Lua: added ``mover_actor_collision()`` and ``mover_mover_collision()`` script component callbacks.

**Fixes**

* Tools: fix Delete key being disabled in entries.
* Tools: fixed a crash in projects containing resources with particular filenames.
* Tools: fixed favorites entries disappearing when saved from some external applications.
* Tools: fixed ``Ctrl+O`` keyboard shortcut for opening levels.
* Tools: fixed stutters in flythrough camera mode.
* Tools: fixed framing object when double-clicking it in the Level Tree.
* Tools: fixed thumbnails in the Project Browser not updating sometimes.
* Tools: fixed object trees inside editors unnecessarily expand when modified.
* Runtime: added missing keyboard punctuation and special keys on HTML5, Linux and Windows platforms.
* Runtime: fixed a crash in the Graph subsystem.
* Runtime: fixed ``smoothed`` timestep policy not honoring average_cap during the very first frames.
* Runtime: fixed a crash when managing empty units.
* Runtime: fixed a crash when casting rays or shapes against a Mover.
* Runtime: Linux: fixed joypad D-pad.
* Runtime: Linux: fixed ``caps_lock`` key detected as ``escape`` when released.
* Runtime: HTML5: fixed gray fringe on text.
* Runtime: fixed a crash at startup in release builds.
* Data Compiler: fixed an issue that caused misdetected file changes before compilation.
* Data Compiler: fixed slow shader/material compilation.
* Data Compiler: fixed a crash caused by msaa_quality not being initialized to default.
* Data Compiler: fixed a minor issue that caused the compiler to increment the data revision even when no resource was actually compiled.
* Data Compiler: fixed an issues that caused stale data to be loaded when compiled on different runtime versions under certain circumnstances.
* Lua: fixed "Unbalanced stack!" errors when calling ``PhysicsWorld.mover_set_position()`` or ``PhysicsWorld.cast_sphere()``.

.. _v0.61.0:

:ref:`0.61.0 --- 23 Feb 2026 <v0.61.0>`
---------------------------------------

**New Features and Improvements**

* Tools: added a new HSV color picker.
* Tools: added a new "flythrough" camera mode for navigating viewports.
* Tools: added textual tooltips to main object types and prominent interface elements.
* Tools: crown-launcher can now be executed from any directory.
* Tools: added the ability to show all files (w/ or w/o extension) as well as mapped directories in the Project Browser.
* Tools: added the ability to choose which external tool to use for opening models, sounds and fonts.
* Tools: added the ability to reset properties to default by right-clicking on them.
* Tools: the Level Editor will now automatically open a new temporary project when the Projects List is empty.
* Tools: the game will now be killed if it takes to long to exit when testing it from the Level Editor.
* Tools: added the ability to unselect all objects with ``Shift+Ctrl+A`` keyboard shortcut.
* Runtime: Linux: switched to Vulkan for rendering.
* Runtime: added support to stencil testing in shaders.
* Runtime: changed the semantic of collision filters. See :ref:`Global Physics Config` for details.
* Runtime: added a new ``collides_with_all_except`` field to the ``collision_filters`` object in the :ref:`Global Physics Config`.
* Data Compiler: resource packages are now LZ4-compressed.
* Lua: ``Window.set_cursor_mode()`` will now return a boolean value to indicate if the operation succeeded.

0.60.0 --- 30 Dec 2025
----------------------

**New Features and Improvements**

* Tools: added a new Unit Editor to inspect and modify Unit prefabs.
* Tools: added a new State Machine Editor for editing 3D skeletal mesh and sprite animations.
* Tools: added a new Object Editor to inspect and modify via a generic UI most resource types that were previously opened as text files.
* Tools: added the ability to search any kind of resources in the Project Browser. As a consequence, the old Resource Chooser dialog has been removed.
* Tools: double-clicking an object in the Level Tree will now frame it in the Editor Viewport.
* Tools: units created via the FBX importer will now be named according to their corresponding node's name.
* Tools: added a generic editor to inspect and modify all registered resource types. Previously resources with no dedicated editor were opened in a plain-text editor.
* Tools: Windows: improved UI fonts rendering.
* Runtime: omni lights will now render shadow maps.
* Runtime: added the ability to reload animation state machines.
* Runtime: added an end-of-options marker to stop the runtime from parsing game-specific command line options.
* Runtime: the ``mesh`` shader will now expect normal maps to be encoded in the BC5 texture format.
* Data Compiler: added ``linear`` and ``premultiply_alpha`` options to the texture resource compiler.
* Lua: added ``Device.build()`` to retrieve the runtime's build configuration.
* Lua: added ``PhysicsWorld.actor_debug_draw()`` and ``PhysicsWorld.mover_debug_draw()``.
* Lua: added ``PhysicsWorld.mover_set_height()``, ``PhysicsWorld.mover_set_radius()``, ``PhysicsWorld.mover_center()`` and ``PhysicsWorld.mover_set_center()``.
* Lua: added ``AnimationStateMachine.create()``, ``AnimationStateMachine.destroy()`` and ``AnimationStateMachine.set_state_machine()``.
* Lua: ``AnimationStateMachine.variable_id()`` will now return ``nil`` if the variable does not exist.
* Lua: the ``update()`` script component callback is now optional.

**Fixes**

* Tools: fixed creation of animation state machine resources.
* Tools: the Project Browser will now reject dropped files while showing Favorites.
* Tools: fixed new levels containing GUIDs from their template resource.
* Tools: the Level Tree is now correctly restored after a search.
* Tools: fixed expanders not reflecting their state in some cases.
* Tools: fixed some properties in the Inspector not being set correctly when read the first time.
* Tools: fixed meshes nodes being reset unexpectedly when selecting the corresponding unit in the Inspector.
* Tools: fixed some properties unnecessarily requiring multiple undo steps to be set to their previous value.
* Tools: fixed importing non-animated FBX files in some circumnstances.
* Tools: duplicating objects in the Level Editor will now correctly select the duplicated objects instead of the ones being duplicated.
* Runtime: fixed rendering of local lights with shadows disabled.
* Runtime: fixed shading of meshes with non-uniform scaling.
* Runtime: Windows: fixed a number of misdetected keyboard keys.
* Runtime: Windows: fixed windows firewall popping up at startup.
* Runtime: Windows: fixed rendering of spot lights' shadow maps.
* Runtime: Linux: fixed a crash at startup due to some X11 libraries not being found.
* Runtime: fixed a regression that caused levels with many objects to not load.
* Runtime: fixed a crash when reloading materials.
* Runtime: fixed linking transforms in a SceneGraph not working in some circumnstances.
* Runtime: fixed a crash when reloading non-trivial units.
* Runtime: fixed imperfect spot lights' cone coverage.
* Runtime: fixed interrupted sun shadow map when too close to the viewer.
* Runtime: fixed destroying units with children.
* Runtime: fixed some UnitIDs not being released when destroying units with state machines.
* Runtime: fixed a crash when playing empty mesh animations.
* Runtime: fixed a leak when destroying worlds with animation state machines.
* Data Compiler: fixed a crash when compiling some mesh skeletons.
* Data Compiler: fixed compiling funny FBX animation files.
* Lua: fixed a memory leak when executing some script component callbacks.

0.59.0 --- 02 Oct 2025
----------------------

**New Features and Improvements**

* Samples: improved 01-physics sample with a first-person character mover, kinematic platforms, triggers and more.
* Manual: added a new 'Writing Gameplay' section to the manual.
* Tools: saving a Unit as a prefab now automatically replaces that Unit in the level with the saved prefab.
* Runtime: added a new Mover component for controlling characters that implements a standard collide-and-slide algorithm.
* Runtime: added a new .render_config resource for configuring the renderer, along with a `render_config` property in the boot files to allow selecting the desired config.
* Runtime: added a shadow mapping implementation to spot lights.
* Runtime: added a new Global Lighting component for controlling the skydome's appearance and other global lighting parameters.
* Runtime: added a new Bloom component.
* Runtime: added a new Tonemap component.
* Runtime: added a new dedicated skydome renderer.
* Runtime: added support for emission maps in the `mesh` shader.
* Runtime: added support for UV scale/offset in the `mesh` shader.
* Runtime: added support for MSAA.
* Runtime: added a new `spinning_friction` property to physics materials that you can specify in `global.physics_config`.
* Runtime: added configurable physics `step_frequency` and `max_substeps` via the `physics` property in the boot files.
* Runtime: GUIs are now automatically destroyed when the world that contains them is destroyed.
* Runtime: the sound subsystem now uses a more realistic attenuation model based on inverse distance of sounds from the listener.
* Runtime: added the ability to play mono sounds as 2d sounds (i.e. without attenuation nor spatialization).
* Lua: changed the order of arguments of ``World.play_sound()`` to support 2d sounds playback with a single API.
* Lua: removed 'pose' parameter from the following component creation functions:

	- ``World.camera_create()``
	- ``RenderWorld.mesh_create()``
	- ``RenderWorld.sprite_create()``
	- ``RenderWorld.light_create()``

	The affected components will now read the initial pose from the unit's transform.
* Lua: added ``World.destroy_level``.
* Lua: added ``collision_end()`` script component callback.
* Lua: renamed ``collision()`` script component callback to ``collision_stay()``.
* Lua: added 'world' and 'other_actor' parameters to ``collision_begin()`` and ``collision_stay()``. The first 'unit' argument now refers to the unit receiving the event, other parameters have been changed accordingly.
* Lua: added ``trigger_enter()`` and ``trigger_leave()`` script component callbacks.

**Fixes**

* Tools: fixed setting texture parameters in the texture settings editor.
* Tools: fixed 'Cast Shadows' property displaying the wrong value on old units.
* Runtime: fixed a crash when too many lights were spawned in a level.
* Runtime: fixed cascaded shadows artifacts in some circumnstances.
* Runtime: fixed creating material uniforms of the wrong type in some circumnstances.
* Runtime: fixed camera components not getting destroyed.
* Runtime: fixed range-based culling of sound sources.
* Runtime: fixed collision begin/stay generation.
* Runtime: fixed setting 'disabled' cursor mode on HTML5.
* Compiler: fixed a memory leak when compiling units or levels with deleted components.

0.58.0 --- 01 Aug 2025
----------------------

**New Features and Improvements**

* Tools: added Fog component.
* Tools: the sprite importer will now generate a default sprite_animation and state_machine for all imported sprites.
* Tools: added an option to automatically compute the collider shape when importing sprites.
* Tools: added the ability to set the Sprite Renderer's `flip_x` and `flip_y` properties in the Inspector.
* Tools: the FBX importer will now create a state machine resource and component when 'Unit' and 'New Skeleton' options are selected.
* Tools: resources can now be imported directly by dragging files into the Project Browser.
* Tools: upgraded FBX loader library (ufbx) to v0.20.0.
* Compiler: optimized mesh data compilation times.

**Fixes**

* Tools: fixed hot-reloading of Unit scripts.
* Tools: fixed Editor Viewport lag when using pointing devices with high polling rate.
* Tools: fixed missing sounds in the Level Tree.
* Tools: fixed a number of issues in the Level Tree when adding/removing components to units.
* Tools: fixed inability to select state machines from the "Animation State Machine" component in the Inspector.
* Tools: fixed missing SKINNING define in materials when importing animated FBX meshes.
* Tools: fixed shadows when rendering animated meshes.
* Tools: fixed Level Tree showing previous objects when creating new levels.
* Tools: fixed a crash when sending malformed scripts via Console.
* Runtime: Linux: fixed ``Window.set_fullscreen()`` to put the window fullscreen without delays.
* Compiler: the compiler will now return with an error if any source dir does not exist.
* Compiler: fixed an issue that caused a crash in the runtime when trying to reload a resource after deleting it.
* Compiler: fixed a memory leak when deleting components in a Unit in some cases.

0.57.0 --- 13 Jun 2025
----------------------

**New Features and Improvements**

* Tools: improved the way numerical inputs show decimals.

**Fixes**

* Runtime: Windows: fixed reloading of resources.
* Compiler: fixed lights not generating shadows.
* Compiler: fixed excessive amount of vertex data being generated when compiling meshes.
* Tools: fixed sorting of items in the Level Tree.
* Tools: fixed sprite depth property not being saved when modified in the Inspector.
* Tools: fixed a variety of issues with units-with-children.
* Tools: fixed inability of selecting FBX nodes in the Inspector.
* Tools: fixed misdetected clicks in the Project Browser in some circumnstances.
* Tools: Windows: fixed rendering of selected objects' outlines.

0.56.0 --- 04 Jun 2025
----------------------

**New Features and Improvements**

* Runtime: added cascaded shadow mapping.
* Runtime: added sounds streaming and OGG/Vorbis audio files support.
* Runtime: HTML5: added Touch input device support.
* Tools: added the ability to save level units as prefabs.
* Tools: added mouse-only shortcuts (middle-button/wheel) to tumble/dolly the camera.
* Tools: sped up deployers by enabling incremental data compilation.
* Tools: added support to JPEG image format for textures.
* Lua: added ``Gui.text_extents()``.
* Lua: added ``Light.set_cast_shadows()``.
* Lua: added ``Mesh.set_cast_shadows()``.
* Lua: added ``SoundWorld.set_group_volume()`` and a corresponding group parameter to ``World.play_sound()``.
* Lua: added an optional exit_code parameter to ``Device.quit()``.
* Lua: added an optional rays parameter to ``DebugLine.add_cone()``.
* Lua: the color parameter in all ``Gui`` functions is now optional and defaults to ``Color4.white()``.
* Lua: the material_resource parameter in ``Gui.text()`` and ``Gui.text_3d()`` is now optional.

**Fixes**

* Runtime: fixed spurious activations of physics bodies.
* Runtime: HTML5: fixed GL_INVALID_OPERATION (or missing geometry) when rendering untextured meshes.
* Compiler: fixed 'static_compile' being visible to external shader resources.
* Compiler: fixed shaders not including code in some circumnstances.
* Tools: fixed collider generation when importing sprites.
* Tools: fixed missing outlines on invisible objects.
* Tools: fixed importing sounds.
* Tools: fixed drag & drop of sound resources into the Editor View.
* Lua: fixed several issues when calling ``Gui.text*()`` with utf8-encoded strings.
* Lua: fixed start-of-line character placement and some other rendering issues in ``Gui.text*()``.

0.55.0 --- 03 Apr 2025
----------------------

**Tools**

* Added the ability to import skeletons and animation clips from FBX files.
* Added the ability to skip creating units when importing FBX files.
* Added the ability to create new materials from the Project Browser.
* Fixed a crash when editing many objects simultaneusly.
* Fixed a crash when trying to load levels with many objects.
* Fixed an issue that prevented undo/redo operations to be executed in bulk.
* Fixed an issue that caused large levels to load slowly.
* Fixed an issue that prevented importing DCC data with funny extensions.
* Fixed revealing resources while the Project Browser was hidden.
* Fixed importing FBX files with references to non-existing textures.
* Fixed an issue that caused level's editor camera to be saved incorrectly in some cases.
* The HTML5 deployer will now use EMSCRIPTEN environment variable to locate emsdk.
* Windows: fixed the Android deployer generating bad native library folder.

**Runtime**

* Added physically-based rendering (PBR) pipeline.
* Added support to shaders and materials hot-reloading.
* Increased the maximum number of lines that can be drawn with DebugLine.
* Increased the maximum number of texture samplers per shader to 16.
* Added tangent/bitangent vertex attributes support in .mesh resources.
* Fixed a crash when moving many objects simultaneusly.
* Fixed a crash when reloading unloaded or unsupported resources.
* Fixed setting kinematic actor's position and rotation.
* Fixed an issue that caused all samplers in a material to be set to the same texture.
* Fixed GL_INVALID_OPERATION on HTML5.
* Data Compiler: 'includes' key in shaders can now be specified as an array to include code from multiple locations.
* Data Compiler: shader #defines are now correctly exposed in vs_input_output and fs_input_output.
* Data Compiler: fixed shader compiler ignoring errors when parsing included files.
* Data Compiler: fixed and issue that caused OOM when compiling levels with many units.
* Lua: fixed max temporaries check failing to trigger in some circumnstances.
* Lua API: fixed ``Math.ray_obb_intersection()`` with scaled OBBs.
* Lua API: added ``Math.obb_merge()``.
* Lua API: added ``SceneGraph.parent()``.
* Lua API: implemented ``PhysicsWorld.actor_{enable,disable}_collision()`` and ``PhysicsWorld.actor_set_collision_filter()``.

0.54.0 --- 13 Jan 2025
----------------------

**General**

* Switched to right-handed Z-up coordinate system.

**Tools**

* Items in the Project Browser can now be sorted by name, type, size or last modification time.
* Added a list-view mode to the Project Browser.
* Added a tooltip to the Folder Icon View to show details about the hovered item.
* Added the ability to import scenes from FBX files (meshes, lights, cameras, textures and materials).
* Fixed an issue that caused erratic resources being shown in the Project Brower's folder view.
* Fixed an issue that caused warnings to be printed on the console when a Sound Source was deleted from a level.
* Reduced clutter in the Project Browser by hiding all files with importable extensions.
* Fixed missing/wrong previews and thumbnails in some circumnstances.
* Improved unit previews and thumbnails with better lighting/dimensionality.
* Fixed Project Browser showing stale files in some circumnstances.
* Items in the Level Tree can now be sorted by name or type.
* Fixed an issue in the Project Browser that caused a new Unit to be always created even if the user cancelled the "New Unit..." action.
* Fixed an issue that caused the Level Editor to launch a game with outdated state in some circumnstances.
* Fixed an issue with some core objects not being hidden when spawned in-game.
* Fixed an issue that caused the Project Browser to show deleted content sometimes.
* Fixed several crashes when parsing or writing invalid JSON data.
* The New Project panel will now offer to create the project folder automatically.

**Runtime**

* Lua API: 3D Gui will now place objects on the new XY plane (on the "floor") by default.
* Lua API: added ``SceneGraph.owner()``, ``SceneGraph.first_child()`` and ``SceneGraph.next_sibling()``.
* Data Compiler: .mesh resource can now have shared geometries between nodes.
* Data Compiler: .unit resources have now the ability to add/remove inherited children or to override them by adding, removing or modifying their components.
* Data Compiler: the data compiler will now print an error message instead of crashing when parsing malformed SJSON files.
* Data Compiler: fixed and issue that caused some resources to be always marked as outdated in some circumnstances.
* Fixed destroying units with a script component.
* Added customizable gravity vector in global.physics_config resource.

0.53.0 --- 30 Nov 2024
----------------------

**Tools**

* The Sprite Importer now has dedicated "preview" and "slices" tabs, which can now be zoomed. Plus, it received improvements in settings validation and placement and clearer collider outline rendering.
* The Font Importer can now zoom the generated atlas.
* Snap-to-grid when placing objects in the level is now disabled by default.
* Fixed some dialogs retaining old state when switching between projects.
* Fixed the Project Browser not updating when adding/removing files.
* Fixed the Camera Compass and Gizmos not updating immediately in some circumnstances.
* Fixed opening core folders from Favorites.
* Resource importers will now generate textures with appropriate default settings.
* Added thumbnails to the Project Browser's tree view.

**Runtime**

* Fixed an issue that caused the Runtime to stop sending console messages after a while.
* Fixed texture reloading crashing in some circumnstances.
* Lua API: Added ``World.create_world_gui()`` and 3D variants for all Gui functions.
* Data Compiler: render states in .shader files can now have properties set based on conditional expressions evaluated at compile-time.
* Data Compiler: fixed erratic texture compilation when both legacy properties and the new "output" object were specified in the .texture resource.

0.52.0 --- 11 Nov 2024
----------------------

**Tools**

* Added the ability to add/remove components from units in the Inspector panel.
* Fixed switching between orthographic and perspective camera modes.
* The Editor will now save and restore the camera state per Level.
* Improved compatibility with Hi-DPI screens.
* The Level Tree will now scroll to the last selected object.
* Added a simple camera compass to the Editor View.

**Runtime**

* Animation state machines can now contain empty animation sets.
* Fixed loading resources from bundles.
* Added texture hot-reloading.
* Data Compiler: fixed bundle generation.
* Lua API: Gui drawing primitives can now specify an optional depth value for sorting.
* Lua API: ``World.camera_screen_to_world()`` and ``World.camera_world_to_screen()`` now use a bottom-left screen-space origin to match the coordinate space used by the Gui subsystem. Additionally, ``World.camera_world_to_screen()`` will now return the point's distance from the camera in world-space.

0.51.0 --- 28 Oct 2024
----------------------

**Tools**

* The Editor's main window state (size, maximized, fullscreen etc.) will now be restored across sessions.
* The Inspector is now able to fully edit all the properties of all the components in a Unit.
* Added the ability to add resources to a Favorites list in the Project Browser.

**Runtime**

* Added the ability to set a new (smoothed) timestep policy.
* Improved ``graph`` command with the ability to add multiple fields, customize colors and limit the number of samples shown.
* Lua API: Added ``Device.set_timestep_policy()`` and ``Device.set_timestep_smoothing()``.
* Lua API: Added ``RenderWorld.mesh_set_geometry()``.
* Windows: fixed xinput.dll not found on some systems.
* Windows: fixed console output and absolute paths when launched under MinGW.

0.50.0 --- 10 Oct 2024
----------------------

**Tools**

* Added an option to use the debug keystore when deploying APKs for Android.
* Added the ability to copy the path of files in the Project Browser.
* Fixed unit preview in the Resource Chooser.
* The Console will now show a single line with a counter instead of spamming the view with duplicated entries.
* Fixed Console's text color in dark/light mode.
* Fixed mouse click in the Editor View not selecting the correct sprite in some circumnstances.
* Added the ability to drag & drop units from the ProjectBrowser to the EditorView.
* Added thumbnails for .unit, .material, .texture and .sound resources in the Project Browser.
* Fixed importing resources in the source directory's root asking for destination directory.
* Improved revealing a resource in the Project Browser.
* Fixed some dialogs not getting focus when opened after the first time.

**Runtime**

* Fixed intra-frame button press/release detection.
* Added ``--hidden`` CLI option.
* Fixed HashMap and HashSet.
* Packages will now bring resources online in the correct order. This enables runtime optimizations and features previously impossible to have.
* Windows: fixed resolution property from boot.config not being honored.
* Data Compiler: Added per-platform texture output settings.
* Data Compiler: Fixed existence/redefinition checks for samplers.
* Data Compiler: Added the ability to inherit render states via the ``inherit`` property.
* Data Compiler: Windows: Fixed shader compilation.
* Data Compiler: Improved data writing robustness.
* Lua API: Added ``Device.screenshot()`` and ``screenshot()`` callback, see :doc:`lua_api` for details.
* Lua API: Added ``Material.set_texture()``.
* Lua API: Added ``Gui.material()``.

0.49.0 --- 27 Nov 2023
----------------------

**Data Compiler**

* Linux: fixed detection of deleted directories in some cases.

**Runtime**

* Fixed a crash when rendering text with a font missing some of the glyphs.
* Fixed pixelation when rendering scaled text.
* Fixed .sprite_animation's compiler and resources.

**Tools**

* Added a TrueType and OpenType Font Importer.
* Added the ability to rename a sprite in the Sprite Importer.
* Added a popup menu to quickly access some resource-related functionalities directly from the Console.
* Fixed initial 'sensitivity' state in some widgets.
* Fixed erratic messages when importing assets and improved import procedure robustness.
* Fixed creating new project from templates.
* The most recent project in the Projects List can now be opened by pressing the 'Enter' key.

0.48.0 --- *31 Jul 2023*
------------------------

**Data Compiler**

* Data directories can now be deleted at run-time to force a full data compilation.
* Some dependencies for Lua scripts are now automatically determined by parsing require() calls in the source.
* Add ability to pack compiled data together into "bundles".
* Windows: fixed an issue that prevented the data-compiler to be launched in stand-alone mode when the data-compiler server was running.

**Runtime**

* Added experimental HTML5 target platform.
* Added ``--window-rect``, ``--bundle`` and ``--bundle-dir`` CLI options.
* Fixed a double-free error during shutdown.
* Bumped minimum OpenGL|ES version for Android platform to 3.0.

**Tools**

* Added Deploy dialog to generate packages for all supported platforms.
* Added camera framing of selected objects or whole Level.
* Numeric input fields will now accept simple math expressions.
* Fixed the Editor View struggling to grab keyboard focus sometimes.
* Fixed an issue that caused a project folder to be deleted when the ESC key was pressed in the confirmation dialog.
* Fixed the Editor View's size when Hi-DPI is enabled.
* Fixed minor aesthetic issues.

**Lua API**

* Added ``Matrix4x4.scale()`` and ``Matrix4x4.set_scale()``.
* Added ``Math.obb_vertices()``.
* Fixed ``Touch.axis()`` value not being updated at the start or end of a touch action.

0.47.0 --- *06 Feb 2023*
------------------------

**Data Compiler**

* Fixed file changes not detected sometimes.
* Fixed Ctrl+C/SIGTERM/SIGINT not being honored when launched with --server.
* Fixed handling of filenames containing some special characters.
* Fixed a crash when a directory was created and deleted immediately after in a project folder.

**Runtime**

* Windows: reduced CPU usage by polling joypads' status in a background thread.
* Added ``graph`` command to plot profiler data at runtime.
* The ConsoleServer will now report an error when a command is not found.
* Fixed a crash when reloading materials.
* Hot-reloading has been enabled for all resource types.
* Fixed a crash when malformed lua scripts were passed to boot.config or require()-ed from other lua scripts.

**Tools**

* The tools are now licensed under the GNU GPL v3.0 or later.
* Bumped minimum GTK+ version to 3.22 (Ubuntu 18.04+).
* Added the ability to set a limit to the memory used by the undo/redo system.
* The editor now uses an external service to launch subprocesses and clean them up effectively after crashes.
* Fixed crashes in the undo/redo system.
* Fixed minor issues when toggling the Console.
* Fixed the Project Browser not being able to obtain keyboard focus.
* Fixed camera view not being restored.
* Fixed minor aesthetic issues.
* Fixed Console's text not scrolling to bottom.

**Lua API**

* Added ``Input.events()``, see :doc:`lua_api` for details.

**Samples**

* Added 03-joypad sample.

0.46.0 --- *19 Nov 2021*
------------------------

**General**

* Updated various external web links to docs, website etc.
* Windows: fixed handling of spaces in filenames when spawning external processes.

**Tools**

* The Console will now use local time for log output.

0.45.0 --- *30 Jul 2021*
------------------------

**Data Compiler**

* Fixed standalone compiler never exiting when another compiler instance was running in server mode.

**Tools**

* Fixed opening projects from the menubar when in the welcome panel.
* Fixed projects opened from the menubar not being added to the recent projects list.
* Fixed deploy getting stuck.
* Linux: fixed launching editor under Wayland.

0.44.0 --- *13 May 2021*
------------------------

**Data Compiler**

* Fixed undetected file changes in some circumnstances.

**Tools**

* Fixed Engine View not redrawing when a command was sent from the Console.
* Various fixes and improvements to the Console.
* The Editor will now check whether the file being edited is deleted from the Project Browser to ask user for confirmation.
* Added the ability to set in the Preferences the external editors to use when opening Lua and image files. (Currently only available on Linux.)
* Custom theme improvements.
* Fixed duplicated entries in the Resource Chooser.
* Changing the sprite in the Sprite Renderer component is now reflected to the Runtime.
* Added noop resources in ``core/components/noop.*``.
* Changed the fallback shader to output Color4(255, 0, 255, 255).
* Added the ability to spawn empty units.
* Added the ability to choose between "Light" and "Dark" theme for the editor UI.

**Lua API**

* Added ``World.camera_destroy()``.

0.43.0 --- *17 Apr 2021*
------------------------

**Data Compiler**

* Windows: fixed garbage data written past EOF in some circumnstances.
* Fixed uniform data compilation in materials.

**Runtime**

* Added --pumped mode to skip rendering of frames unless explicitly requested.
* Fixed the creation of uniforms with ``matrix4x4`` type.
* Fixed crashes when loading shaders in some circumnstances.

**Tools**

* Windows: fixed wrong Editor View window size.
* Added a setting to limit the number of lines displayed by the Console.
* Added hyperlinks to resource paths in the Console.
* Selection is now correctly restored after Editor View restarts.
* Fix Editor window title showing incorrect level-changed state.
* Reduced CPU & GPU usage by launching Editor Views with --pumped runtime.
* Added multi-selection support.
* Improved the rendering of the outlines of selected objects.

**Lua API**

* Added ``Math.obb_intersects_frustum()``
* Removed ``DebugLine.add_unit()``
* Fixed ``World.camera_screen_to_world()`` returning incorrect z-axis values on Windows/D3D.
* ``print()`` will now try to detect the type of the lightuserdata and print it accordingly.

0.42.0 --- *05 Mar 2021*
------------------------

**Editor**

* Improved the visibility and picking of the handles of every gizmo.
* Added camera-plane translation to the Move tool.
* Added camera-plane rotation to the Rotate tool.
* Added axis-, plane- and uniform-scaling to the Scale tool.
* Fixed an issue that prevented the Editor View to be restarted in some circumnstances.
* Fixed the translation of multiple unaligned objects when snapping was enabled.
* Added new Crown logo.
* Added icons to the Level Tree View.
* Updated the meshes for Sound, Camera and Light units.
* Added a button to the Resource Chooser to "reveal" the selected resource in the Project Browser.
* Fixed placement of objects when snap-to-grid was enabled.

**Runtime**

* Upgraded to LuaJIT 2.1.
* Added support to 64-bits Android (ARMv8-a).
* Fixed changing Mesh and Sprite visibility.

0.41.0 --- *16 Jan 2021*
------------------------

**Manual**

* Improved the Introduction and added Features section
* Added Glossary
* Added license statement about "Your Game or Application"

**Data Compiler**

* Fixed compilation of collider volumes

**Runtime**

* Fixed loading of collider volumes

**Tools**

* The Editor View now will use the actual unit being placed as a preview instead of its wireframe
* Fixed an issue that caused textures with supported extension types to be skipped by the importer
* Added the ability select distinct resource types in the Import dialog
* Fixed Lua error when setting camera parameters
* The Project Browser will now show every file type except those used only internally by the Editor
* Removed the default "FPSCamera" camera from the core game framework

0.40.0 --- *06 Jan 2021*
------------------------

**Data Compiler**

* Fixed an issue that caused resources to not be compiled with the proper version in rare circumnstances
* Fixed an issue that caused the compiler to crash when reading empty source files
* Fixed an issue that prevented the output from external data compilers to not be read under Windows

**Runtime**

* Fixed child nodes in the SceneGraph not being marked as changed when their parent was changed
* Removed support for multiple components per Unit.
* Added ability to express unit's parent-child relationship from within .unit and .level files

**Exporters**

* Added the ability to export full scene hierarchy to the Blender exporter
* Removed support for Blender < 2.80

**Tools**

* Added logs expiration option to Preferences dialog
* Added the ability to select from a number of templates (samples) when creating new projects
* Changed the default accelerator for deleting objects from Ctrl+K to Delete
* Fixed an issue that caused the Level Editor to ask multiple times whether save the level in some circumnstances
* Level Editor now restores the Console's history from previous sessions
* Improved the title of the Level Editor window to include the name of the current opened level and an indication of whether it has been modified since the last save to disk

**Lua API**

* All component managers accessors have been uniformed to accept a component instance ID (instead of a UnitId or both):
	- All ``AnimationStateMachine.*``, except ``AnimationStateMachine.create()``
	- All ``RenderWorld.light_*``, except ``RenderWorld.light_create()``
	- All ``RenderWorld.sprite_*``, except ``RenderWorld.sprite_create()``
	- All ``SceneGraph.*``, except ``SceneGraph.create()``
	- All ``World.camera_*``, except ``World.camera_create()``
	- ``PhysicsWorld.actor_instances()``
* Added AnimationStateMachine.instance()
* ``RenderWorld.set_mesh_visible()`` will now work as expected
* Changed ``SceneGraph.link()`` behavior and added parameters to explicitly set the position, rotation and scale of the child transform after linking is done
* Fixed ``Matrix4x4.rotation()`` to return the correct Quaternion even when the matrix has scaling applied
* Fixed ``SceneGraph.*_rotation()`` to return the correct Quaternion even when the node has scaling applied
* Fixed ``SceneGraph.unlink()`` to correctly set the local pose of the unlinked transform to its previous world pose
* Fixed ``SceneGraph.destroy()`` to correctly update any linked transform before deleting the node

0.39.0 --- *24 Oct 2020*
------------------------

**Data Compiler**

* Fixed detection on new sub-directories and sub-directory renames
* Fixed handling of paths without type extension
* Improved file deletion detection and data directory coherence
* Improved file modification detection and source index caching
* Improved the unit compiler by fixing a number of bugs and adding support to "deleted_components"

**Runtime**

* Removed support for 32-bit x86 architectures

**Tools**

* Added ability to create new scripts from Project Browser
* Added ability to create new units from Project Browser
* Added Debug > Build Data
* Added QWER accelerators to place, move, rotate and scale object actions
* Added support for Windows
* Added the ability to duplicate objects from Level Tree
* Added Welcome panel with a list of recent projects and the ability to create new projects or import existing ones
* Bumped minimum GTK+ version to 3.16 (Ubuntu 16.04.2+)
* Fix an issue that caused the Editor View camera not returning to idle in some circumnstances
* Fixed a number of dialog boxes that were not centered to the Level Editor's main window
* Fixed an issue that allowed the user to enter blank names when creating new folders in the Project Browser
* Fixed an issue that caused Project Browser to show inconsistent folder structured in some circumnstances
* Fixed an issue that caused the camera view accelerators to interfere with text input
* Fixed an issue that prevented some components from being removed when reimporting sprites
* Fixed and issue that caused generation of spurious "set-actions" when editing properties in the Properties panel
* Fixed modifier keys getting stuck in the wrong state in some circumnstances
* Fixed multiple selection in Level Tree
* Fixed undo/redo when setting properties of some unit components
* Improved Project Browser to not show irrelevant items
* Improved Test Level/Start Game button behavior when game failed to launch
* Level Editor connection to the Data Compiler, Editor View(s) and Game is now faster and more robust
* Level Editor now saves aggregate logs to disk. User can browse logs folder from Help > Browse Logs...
* New Project dialog no longer allows selecting non-empty folders for new projects
* Objects inside .level files are now ordered by their ID before serialization
* Save Level dialog now warns before overwriting a file that already exists
* Unified Engine and Run menubar items into a single Debug menubar item

**Lua API**

* Added Matrix4x4.equal()

0.38.0 --- *24 Aug 2020*
------------------------

**Runtime**

* Added "help" command
* Core primitives now include UV, tangent and bitangent data
* Fixed a crash when multiple clients were connected to the Console Server
* Fixed a crash when reloading lua scripts that haden't been loaded previously
* Fixed an issue that caused levels to be compiled successfully even when the units they depended on contained errors
* Fixed reloading of main.lua files from samples
* The Data Compiler now detects when files are deleted

**Tools**

* Added Gizmo size and Autosave timer options to Preferences dialog
* Added the ability to toggle visibility of the Inspector inside the Level Editor
* Added the Project Browser
* Added the Statusbar
* Fixed an issue that allowed the Level Editor to load or save levels outside the source directory
* Fixed an issue that allowed the user to enter blank names when renaming objects in the Level Tree
* Fixed an issue that caused level auto-saving in Level Editor not triggering at the intended interval
* Fixed an issue that caused the Level Editor to not include "core/units/camera" in the boot.package of a newly created project
* Fixed an issue that caused the Level Editor to start the Editor View before data compilation was done in some circumstances
* Fixed main.lua files generated by Level Editor for new projects
* Improved look of EntryVector3 widget
* Lua reloading has been extended to the running game when pressing F5 from the Level Editor
* Nodes in the Level Tree can now be expanded by clicking on the corresponding row
* Preferences are now saved to the user's config directory
* Renaming of objects in the Level Tree is now handled with a modal dialog
* The Editor View will now show a message explaining how to recover the session after a crash or unintended disconnection
* Unified the asset import dialogs

**Samples**

* Unified projects directory structure

0.37.0 --- *26 Jun 2020*
------------------------

**Runtime**

* Added Material.set_vector4() and Material.set_matrix4x4()
* Added PhysicsWorld.actor_destroy()
* Added RenderWorld.mesh_material(), RenderWorld.mesh_set_material() and RenderWorld.sprite_material()
* Added the ability to hot-reload Lua files
* Added the ability to scale the shape of colliders at Unit spawn time
* Added Window.set_cursor_mode()
* Added World.unit_by_name() to retrieve unit by its name in the Level Editor
* Bumped minimum Android version to 7.0+
* Bumped minimum OpenGL version to 3.2+ for Linux
* Fixed an issue that caused PhysicsWorld.set_gravity() to re-enable gravity to actors that previously disabled it with PhysicsWorld.actor_disable_gravity()
* Fixed an issue that prevented kinematic actors to be controlled via the SceneGraph
* Fixed an issue that prevented PhysicsWorld.actor_center_of_mass() to be called for static actors
* Fixed an issue that prevented PhysicsWorld.actor_world_{position,rotation,pose}() to be called for static actors
* Fixed an issue that reset the sprite animation to the beginning even when loop was set to false
* Fixed an issue where a regular Matrix4x4 was returned if Matrix4x4Box is called without arguments
* Removed "io" and "os" libraries from Lua API
* Small fixes and performance improvements
* Sprite's frame number now wraps if it is greater than the total number of frames in the sprite

**Tools**

* Added the ability to specify a circle collider in the Sprite Importer
* Added the ability to specify the actor class in the Sprite Importer
* Added the ability to specify the destination of the console commands between Game and Editor
* Fixed a crash when entering empty commands in the console
* Fixed an issue that caused the Level Editor to not correctly save a level specified from command line
* Fixed an issue that could cause the Level Editor to crash when large number of TCP/IP packets were sent to it
* Fixed an issue that could cause the Level Editor to crash when scrolling through the console history
* Fixed an issue that could cause the Level Editor to incorrectly parse identifiers in SJSON files
* Fixed an issue that generated wrong render states when blending is enabled while no blend function/equation is specified
* Fixed an issue that prevented some operations in the Level Editor from being (un/re)done
* Fixed an issue that prevented the data compiler from restoring and saving its state when launched by the Level Editor
* Improved the numeric entry widget which now takes less space and provides more convenient input workflows
* Resources autoload is disabled when testing levels from Level Editor
* The Data Compiler will now track data "requirements" and automatically include them in packages when it's needed
* The game will now be started or stopped according to its running state when launched from the Level Editor
* The Properties Panel now accepts more sensible numeric ranges
* The Properties Panel now allows the user to modify most Unit's component properties

.. meta::
    :description: New features, improvements and fixes in each Crown Engine release.
