/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public class PreferencesDialog : Gtk.Window
{
	public RuntimeInstance? _editor;

	// Document page.
	public InputColor4 _grid_color_button;
	public InputColor4 _grid_disabled_color_button;
	public InputColor4 _axis_x_color_button;
	public InputColor4 _axis_y_color_button;
	public InputColor4 _axis_z_color_button;
	public InputColor4 _axis_selected_color_button;
	public InputDouble _gizmo_size_spin_button;
	public InputEnum _theme_combo;
	public PropertyGridSet _document_set;

	// Viewport page.
	public InputDouble _level_autosave_spin_button;
	public InputDouble _camera_movement_speed;
	public InputAngle _camera_rotation_speed;
	public InputDouble _camera_speed_modifier;
	public InputAngle _camera_fov;
	public InputDouble _camera_near_range;
	public InputDouble _camera_far_range;
	public InputEnum _editor_renderer;
	public InputBool _game_keep_above;
	public PropertyGridSet _viewport_set;

	// System page.
	public InputDouble _undo_redo_max_size;
	public InputDouble _log_delete_after_days;
	public InputDouble _console_max_lines;
	public InputDouble _thumbnail_cache_max_size;
	public InputBool _internet_access;
	public PropertyGridSet _system_set;

	// External Tools page.
	public AppChooserButton _external_editor_lua;
	public AppChooserButton _external_editor_image;
	public AppChooserButton _external_editor_model;
	public AppChooserButton _external_editor_sound;
	public AppChooserButton _external_editor_font;
	public PropertyGridSet _external_tools_set;

	public Gtk.Notebook _notebook;
	public Gtk.EventControllerKey _controller_key;

	public PreferencesDialog()
	{
		this.title = _("Preferences");
		this.set_icon_name(CROWN_EDITOR_ICON_NAME);

		_editor = null;

		// Widgets
		_document_set = new PropertyGridSet();
		_viewport_set = new PropertyGridSet();
		_system_set = new PropertyGridSet();
		_external_tools_set = new PropertyGridSet();

		// Document page.
		_grid_color_button = new InputColor4(InputColorChannels.RGB);
		_grid_color_button.value = Vector4(102.0/255.0, 102.0/255.0, 102.0/255.0, 1.0);
		_grid_color_button.value_changed.connect(on_color_set);
		_grid_disabled_color_button = new InputColor4(InputColorChannels.RGB);
		_grid_disabled_color_button.value = Vector4(102.0/255.0, 102.0/255.0, 102.0/255.0, 1.0);
		_grid_disabled_color_button.value_changed.connect(on_color_set);
		_axis_x_color_button = new InputColor4(InputColorChannels.RGB);
		_axis_x_color_button.value = Vector4(217.0/255.0, 0.0/255.0, 0.0/255.0, 1.0);
		_axis_x_color_button.value_changed.connect(on_color_set);
		_axis_y_color_button = new InputColor4(InputColorChannels.RGB);
		_axis_y_color_button.value = Vector4(0.0/255.0, 217.0/255.0, 0.0/255.0, 1.0);
		_axis_y_color_button.value_changed.connect(on_color_set);
		_axis_z_color_button = new InputColor4(InputColorChannels.RGB);
		_axis_z_color_button.value = Vector4(0.0/255.0, 0.0/255.0, 217.0/255.0, 1.0);
		_axis_z_color_button.value_changed.connect(on_color_set);
		_axis_selected_color_button = new InputColor4(InputColorChannels.RGB);
		_axis_selected_color_button.value = Vector4(217.0/255.0, 217.0/255.0, 0.0/255.0, 1.0);
		_axis_selected_color_button.value_changed.connect(on_color_set);

		PropertyGrid cv;
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Grid"), _grid_color_button, _("Color of the grid."));
		cv.add_row(_("Grid (Disabled)"), _grid_disabled_color_button, _("Color of the grid when disabled."));
		_document_set.add_property_grid(cv, _("Grid"));

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("X Axis"), _axis_x_color_button, _("Color of the X axis."));
		cv.add_row(_("Y Axis"), _axis_y_color_button, _("Color of the Y axis."));
		cv.add_row(_("Z Axis"), _axis_z_color_button, _("Color of the Z axis."));
		cv.add_row(_("Selected"), _axis_selected_color_button, _("Color of any axes when selected."));
		_document_set.add_property_grid(cv, _("Axes"));

		_gizmo_size_spin_button = new InputDouble(85, 10, 200);
		_gizmo_size_spin_button.value_changed.connect(on_gizmo_size_value_changed);

		_theme_combo = new InputEnum("dark"
			, new string[] { _("Dark"), C_("Theme variant", "Light") }
			, new string[] { "dark", "light" }
			);
		_theme_combo.value_changed.connect(() => {
				var app = (LevelEditorApplication)GLib.Application.get_default();
				app.set_theme_from_name(_theme_combo.value);
			});

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Size"), _gizmo_size_spin_button, _("Size of the gizmos in pixels."));
		_document_set.add_property_grid(cv, _("Gizmo"));

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Theme"), _theme_combo, _("Theme variant."));
		_document_set.add_property_grid(cv, _("UI"));

		// Level page.
		_level_autosave_spin_button = new InputDouble(5, 1, 60);
		_level_autosave_spin_button.value_changed.connect(on_level_autosave_value_changed);

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Autosave (mins)"), _level_autosave_spin_button, _("Automatically save the currently open level."));
		_viewport_set.add_property_grid(cv, _("Level"));

		_game_keep_above = new InputBool();
		_game_keep_above.value = false;

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Keep Above"), _game_keep_above, _("Keep the game window above other windows when running the game."));
		_viewport_set.add_property_grid(cv, _("Game"));

		_camera_movement_speed = new InputDouble(30, 0.001, 1000);
		_camera_movement_speed.value_changed.connect(on_camera_settings_value_changed);
		_camera_rotation_speed = new InputAngle(0.115, 0.001, 15);
		_camera_rotation_speed.value_changed.connect(on_camera_settings_value_changed);
		_camera_speed_modifier = new InputDouble(4, 1.001, 10);
		_camera_speed_modifier.value_changed.connect(on_camera_settings_value_changed);
		_camera_fov = new InputAngle(45, 1, 90);
		_camera_fov.value_changed.connect(on_camera_fov_value_changed);
		_camera_near_range = new InputDouble(0.1, 0.01, float.MAX);
		_camera_near_range.value_changed.connect(on_camera_range_value_changed);
		_camera_far_range = new InputDouble(1000, 0.01, float.MAX);
		_camera_far_range.value_changed.connect(on_camera_range_value_changed);

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Movement Speed"), _camera_movement_speed, _("Flythrough camera speed in meters per second."));
		cv.add_row(_("Rotation Speed"), _camera_rotation_speed, _("Camera rotation speed in degrees per pixel."));
		cv.add_row(_("Speed Modifier"), _camera_speed_modifier, _("Flythrough camera speed multiplier/divisor."));
		cv.add_row(_("FOV"), _camera_fov, _("Vertical Field of View."));
		cv.add_row(_("Near Range"), _camera_near_range, _("Objects closer than this value will not be rendered."));
		cv.add_row(_("Far Range"), _camera_far_range, _("Objects farther than this value will not be rendered."));
		_viewport_set.add_property_grid(cv, _("Camera"));

#if CROWN_PLATFORM_LINUX
		_editor_renderer = new InputEnum("default"
			, new string[] { "Default", "Vulkan", "OpenGL" }
			, new string[] { "default", "vk", "gl" }
			);
#elif CROWN_PLATFORM_WINDOWS
		_editor_renderer = new InputEnum("default"
			, new string[] { "Default", "Direct3D 11" }
			, new string[] { "default", "d3d11" }
			);
#endif

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row("Renderer", _editor_renderer, "Renderer backend used by editor runtimes.\nChanges apply on the next runtime restart.");
		_viewport_set.add_property_grid(cv, "Editor");

		// Memory and limits page.
		_undo_redo_max_size = new InputDouble(8, 1, 2048);
		_log_delete_after_days = new InputDouble(10, 0, 90);
		_console_max_lines = new InputDouble(256, 10, 1024);
		_thumbnail_cache_max_size = new InputDouble(32, 1, 128);

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Undo/Redo max size (MiB)"), _undo_redo_max_size, _("Maximum size allowed for the undo system."));
		cv.add_row(_("Delete logs older than (days)"), _log_delete_after_days, _("Delete logs older than this days old when the application starts."));
		cv.add_row(_("Console max lines"), _console_max_lines, _("Maximum number of lines shown by the console."));
		cv.add_row(_("Thumbnail cache max size (MiB)"), _thumbnail_cache_max_size, _("Maximum size allowed (on RAM) for the thumbnail cache."));
		_system_set.add_property_grid(cv, _("Memory and Limits"));

		_internet_access = new InputBool();
		_internet_access.value = true;

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Internet Access"), _internet_access, _("Allow access to the internet to check for software updates."));
		_system_set.add_property_grid(cv, _("Network"));

		// External tools page.
		_external_editor_lua = new AppChooserButton("text/plain");
		_external_editor_image = new AppChooserButton("image/*");
		_external_editor_model = new AppChooserButton("model/*");
		_external_editor_sound = new AppChooserButton("audio/*");
		_external_editor_font = new AppChooserButton("font/*");

		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Lua editor"), _external_editor_lua, _("Program to use for opening Lua files."));
		cv.add_row(_("Image editor"), _external_editor_image, _("Program to use for opening images."));
		cv.add_row(_("Model editor"), _external_editor_model, _("Program to use for opening 3D models."));
		cv.add_row(_("Sound editor"), _external_editor_sound, _("Program to use for opening sound files."));
		cv.add_row(_("Font editor"), _external_editor_font, _("Program to use for opening fonts."));
		_external_tools_set.add_property_grid(cv, _("External Editors"));

		// Add pages.
		_notebook = new Gtk.Notebook();
		_notebook.append_page(_document_set, new Gtk.Label(_("Document")));
		_notebook.append_page(_viewport_set, new Gtk.Label(_("Viewport")));
		_notebook.append_page(_system_set, new Gtk.Label(_("System")));
		_notebook.append_page(_external_tools_set, new Gtk.Label(_("External Tools")));
		_notebook.vexpand = true;
		_notebook.show_border = false;

#if CROWN_GTK3
		_controller_key = new Gtk.EventControllerKey(this);
#else
		_controller_key = new Gtk.EventControllerKey();
#endif
		_controller_key.key_pressed.connect(on_key_pressed);

		this.set_default_size(600, 470);
#if CROWN_GTK3
		this.add(_notebook);
#else
		this.set_child(_notebook);
#endif
	}

	public void set_runtime(RuntimeInstance editor)
	{
		_editor = editor;
	}

	public bool on_key_pressed(uint keyval, uint keycode, Gdk.ModifierType state)
	{
		if (keyval == Gdk.Key.Escape)
			this.close();

		return Gdk.EVENT_PROPAGATE;
	}

	public void on_color_set()
	{
		if (_editor == null)
			return;

		_editor.send_script(LevelEditorApi.set_color("grid", _grid_color_button.value.to_vector3()));
		_editor.send_script(LevelEditorApi.set_color("grid_disabled", _grid_disabled_color_button.value.to_vector3()));
		_editor.send_script(LevelEditorApi.set_color("axis_x", _axis_x_color_button.value.to_vector3()));
		_editor.send_script(LevelEditorApi.set_color("axis_y", _axis_y_color_button.value.to_vector3()));
		_editor.send_script(LevelEditorApi.set_color("axis_z", _axis_z_color_button.value.to_vector3()));
		_editor.send_script(LevelEditorApi.set_color("axis_selected", _axis_selected_color_button.value.to_vector3()));
		_editor.send(DeviceApi.frame());
	}

	public void on_gizmo_size_value_changed()
	{
		if (_editor == null)
			return;

		_editor.send_script("Gizmo.size = %f".printf(_gizmo_size_spin_button.value));
		_editor.send(DeviceApi.frame());
	}

	public void on_level_autosave_value_changed()
	{
		var app = (LevelEditorApplication)GLib.Application.get_default();
		app.set_autosave_timer((uint)_level_autosave_spin_button.value);
	}

	public void on_camera_settings_value_changed()
	{
		if (_editor == null)
			return;

		_editor.send_script("LevelEditor._camera._movement_speed = %.17g".printf(_camera_movement_speed.value));
		_editor.send_script("LevelEditor._camera._rotation_speed = %.17g".printf(_camera_rotation_speed.value));
		_editor.send_script("LevelEditor._camera._movement_speed_modifier = %.17g".printf(_camera_speed_modifier.value));
		_editor.send(DeviceApi.frame());
	}

	public void on_camera_fov_value_changed(InputField p, int undo_redo)
	{
		if (_editor == null || undo_redo == -1)
			return;

		_editor.send_script("World.camera_set_fov(LevelEditor._world, LevelEditor._camera:camera(), %.17g)".printf(_camera_fov.value));
		_editor.send(DeviceApi.frame());
	}

	public void on_camera_range_value_changed(InputField p, int undo_redo)
	{
		if (_editor == null || undo_redo == -1)
			return;

		_editor.send_script("World.camera_set_near_clip_distance(LevelEditor._world, LevelEditor._camera:camera(), %.17g)".printf(_camera_near_range.value));
		_editor.send_script("World.camera_set_far_clip_distance(LevelEditor._world, LevelEditor._camera:camera(), %.17g)".printf(_camera_far_range.value));
		_editor.send(DeviceApi.frame());
	}

	public static string validate_editor_renderer(string renderer)
	{
#if CROWN_PLATFORM_LINUX
		return renderer == "gl" || renderer == "vk" ? renderer : "default";
#elif CROWN_PLATFORM_WINDOWS
		return renderer == "d3d11" ? renderer : "default";
#endif
	}

	public void decode(GLib.HashTable<string, Value?> settings)
	{
		GLib.HashTable<string, Value?> preferences = settings.contains("preferences")
			? (GLib.HashTable<string, Value?>)settings["preferences"]
			: new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal)
			;

		_grid_color_button.value          = Vector4.from_vector3(Vector3.from_array(preferences.contains("grid") ? (GLib.GenericArray<Value?>)preferences["grid"] : _grid_color_button.value.to_vector3().to_array()));
		_grid_disabled_color_button.value = Vector4.from_vector3(Vector3.from_array(preferences.contains("grid_disabled") ? (GLib.GenericArray<Value?>)preferences["grid_disabled"] : _grid_disabled_color_button.value.to_vector3().to_array()));
		_axis_x_color_button.value        = Vector4.from_vector3(Vector3.from_array(preferences.contains("axis_x") ? (GLib.GenericArray<Value?>)preferences["axis_x"] : _axis_x_color_button.value.to_vector3().to_array()));
		_axis_y_color_button.value        = Vector4.from_vector3(Vector3.from_array(preferences.contains("axis_y") ? (GLib.GenericArray<Value?>)preferences["axis_y"] : _axis_y_color_button.value.to_vector3().to_array()));
		_axis_z_color_button.value        = Vector4.from_vector3(Vector3.from_array(preferences.contains("axis_z") ? (GLib.GenericArray<Value?>)preferences["axis_z"] : _axis_z_color_button.value.to_vector3().to_array()));
		_axis_selected_color_button.value = Vector4.from_vector3(Vector3.from_array(preferences.contains("axis_selected") ? (GLib.GenericArray<Value?>)preferences["axis_selected"] : _axis_selected_color_button.value.to_vector3().to_array()));
		_gizmo_size_spin_button.value     = preferences.contains("gizmo_size") ? number_as_double(preferences["gizmo_size"]) : _gizmo_size_spin_button.value;
		_level_autosave_spin_button.value = preferences.contains("autosave_timer") ? number_as_double(preferences["autosave_timer"]) : _level_autosave_spin_button.value;
		_game_keep_above.value            = preferences.contains("game_keep_above") ? (bool)preferences["game_keep_above"] : _game_keep_above.value;
		_camera_movement_speed.value      = preferences.contains("camera_movement_speed") ? number_as_double(preferences["camera_movement_speed"]) : _camera_movement_speed.value;
		_camera_rotation_speed.value      = preferences.contains("camera_rotation_speed") ? number_as_double(preferences["camera_rotation_speed"]) : _camera_rotation_speed.value;
		_camera_speed_modifier.value      = preferences.contains("camera_speed_modifier") ? number_as_double(preferences["camera_speed_modifier"]) : _camera_speed_modifier.value;
		_camera_fov.value                 = preferences.contains("camera_fov") ? number_as_double(preferences["camera_fov"]) : _camera_fov.value;
		_camera_near_range.value          = preferences.contains("camera_near_range") ? number_as_double(preferences["camera_near_range"]) : _camera_near_range.value;
		_camera_far_range.value           = preferences.contains("camera_far_range") ? number_as_double(preferences["camera_far_range"]) : _camera_far_range.value;
		_undo_redo_max_size.value         = (preferences.contains("undo_redo_max_size") ? number_as_double(preferences["undo_redo_max_size"]) : _undo_redo_max_size.value);
		_log_delete_after_days.value      = preferences.contains("log_expiration") ? number_as_double(preferences["log_expiration"]) : _log_delete_after_days.value;
		_console_max_lines.value          = preferences.contains("console_max_lines") ? number_as_double(preferences["console_max_lines"]) : _console_max_lines.value;
		_thumbnail_cache_max_size.value   = (preferences.contains("thumbnail_cache_max_size") ? number_as_double(preferences["thumbnail_cache_max_size"]) : _thumbnail_cache_max_size.value);
		_editor_renderer.value            = validate_editor_renderer(preferences.contains("editor_renderer") ? (string)preferences["editor_renderer"] : _editor_renderer.value);
		_internet_access.value             = preferences.contains("internet_access") ? (bool)preferences["internet_access"] : _internet_access.value;

		if (preferences.contains("theme"))
			_theme_combo.value = (string)preferences["theme"];

#if CROWN_PLATFORM_WINDOWS
		_external_editor_lua.set_app(AppChooserButton.APP_DEFAULT, null);
		_external_editor_image.set_app(AppChooserButton.APP_DEFAULT, null);
		_external_editor_model.set_app(AppChooserButton.APP_DEFAULT, null);
		_external_editor_sound.set_app(AppChooserButton.APP_DEFAULT, null);
		_external_editor_font.set_app(AppChooserButton.APP_DEFAULT, null);
#else
		// External tools.
		string editor_names[] =
		{
			"lua_editor",
			"image_editor",
			"model_editor",
			"sound_editor",
			"font_editor",
		};
		AppChooserButton editor_buttons[] =
		{
			_external_editor_lua,
			_external_editor_image,
			_external_editor_model,
			_external_editor_sound,
			_external_editor_font,
		};

		GLib.HashTable<string, Value?> external_tools = preferences.contains("external_tools")
			? (GLib.HashTable<string, Value?>)preferences["external_tools"]
			: new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal)
			;

		for (int i = 0; i < editor_names.length; ++i) {
			string name = editor_names[i];
			AppChooserButton button = editor_buttons[i];

			GLib.HashTable<string, Value?> editor = external_tools.contains(name)
				? (GLib.HashTable<string, Value?>)external_tools[name]
				: new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal)
				;

			string app = "";
			string app_id = "";

			if (editor.contains("app"))
				app = (string)editor["app"];
			else
				app = AppChooserButton.APP_DEFAULT;

			if (editor.contains("app_id"))
				app_id = (string)editor["app_id"];
			else
				app_id = null;

			button.set_app(app, app_id);
		}
#endif /* if CROWN_PLATFORM_WINDOWS */
	}

	public void encode(GLib.HashTable<string, Value?> settings)
	{
		GLib.HashTable<string, Value?> preferences = settings.contains("preferences")
			? (GLib.HashTable<string, Value?>)settings["preferences"]
			: new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal)
			;
		settings["preferences"] = preferences;

		preferences["grid"]           = _grid_color_button.value.to_vector3().to_array();
		preferences["grid_disabled"]  = _grid_disabled_color_button.value.to_vector3().to_array();
		preferences["axis_x"]         = _axis_x_color_button.value.to_vector3().to_array();
		preferences["axis_y"]         = _axis_y_color_button.value.to_vector3().to_array();
		preferences["axis_z"]         = _axis_z_color_button.value.to_vector3().to_array();
		preferences["axis_selected"]  = _axis_selected_color_button.value.to_vector3().to_array();
		preferences["gizmo_size"]     = _gizmo_size_spin_button.value;
		preferences["autosave_timer"] = _level_autosave_spin_button.value;
		preferences["game_keep_above"] = _game_keep_above.value;
		preferences["camera_movement_speed"] = _camera_movement_speed.value;
		preferences["camera_rotation_speed"] = _camera_rotation_speed.value;
		preferences["camera_speed_modifier"] = _camera_speed_modifier.value;
		preferences["camera_fov"] = _camera_fov.value;
		preferences["camera_near_range"] = _camera_near_range.value;
		preferences["camera_far_range"] = _camera_far_range.value;
		preferences["undo_redo_max_size"] = _undo_redo_max_size.value;
		preferences["log_expiration"] = _log_delete_after_days.value;
		preferences["console_max_lines"] = _console_max_lines.value;
		preferences["theme"]          = _theme_combo.value;
		preferences["thumbnail_cache_max_size"] = _thumbnail_cache_max_size.value;
		preferences["editor_renderer"] = _editor_renderer.value;
		preferences["internet_access"] = _internet_access.value;

		// External tools.
		string app;
		string? app_id;

		string editor_names[] =
		{
			"lua_editor",
			"image_editor",
			"model_editor",
			"sound_editor",
			"font_editor",
		};
		AppChooserButton editor_buttons[] =
		{
			_external_editor_lua,
			_external_editor_image,
			_external_editor_model,
			_external_editor_sound,
			_external_editor_font,
		};

		GLib.HashTable<string, Value?> external_tools = preferences.contains("external_tools")
			? (GLib.HashTable<string, Value?>)preferences["external_tools"]
			: new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal)
			;
		preferences["external_tools"] = external_tools;

		for (int i = 0; i < editor_names.length; ++i) {
			string name = editor_names[i];
			AppChooserButton button = editor_buttons[i];

			GLib.HashTable<string, Value?> editor = external_tools.contains(name)
				? (GLib.HashTable<string, Value?>)external_tools[name]
				: new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal)
				;
			external_tools[name] = editor;

			app = button.selected_app(out app_id);
			editor["app"] = app;
			editor["app_id"] = app_id != null ? app_id : "";
		}
	}

	public void apply()
	{
		GLib.Signal.emit_by_name(_grid_color_button, "value-changed");
		GLib.Signal.emit_by_name(_gizmo_size_spin_button, "value-changed");
		GLib.Signal.emit_by_name(_level_autosave_spin_button, "value-changed");
		GLib.Signal.emit_by_name(_camera_movement_speed, "value-changed");
		GLib.Signal.emit_by_name(_camera_fov, "value-changed", _camera_fov, 1);
		GLib.Signal.emit_by_name(_camera_near_range, "value-changed", _camera_near_range, 1);
		GLib.Signal.emit_by_name(_log_delete_after_days, "value-changed");
	}
}

} /* namespace Crown */
