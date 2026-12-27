/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public InputEnum make_deploy_config_combo()
{
	string? labels[] =
	{
		TargetConfig.RELEASE.to_label(),
		TargetConfig.DEVELOPMENT.to_label(),
#if CROWN_DEBUG
		TargetConfig.DEBUG.to_label(),
#endif
	};

	string? ids[] =
	{
		((int)TargetConfig.RELEASE).to_string(),
		((int)TargetConfig.DEVELOPMENT).to_string(),
#if CROWN_DEBUG
		((int)TargetConfig.DEBUG).to_string(),
#endif
	};

	return new InputEnum(ids[0], labels, ids);
}

public Gtk.Button make_deploy_button(TargetPlatform platform)
{
	var btn = new Gtk.Button();
	btn.label = _("Package Project for %s").printf(platform.to_label());
	btn.margin_start = 12;
	btn.margin_end = 12;
	btn.margin_top = 12;
#if CROWN_GTK3
	btn.get_style_context().add_class("suggested-action");
#else
	btn.halign = Gtk.Align.FILL;
	btn.add_css_class("suggested-action");
#endif
	return btn;
}

public delegate int DeployerCheckConfig();

public class DeployerPage : Gtk.Box
{
	public TargetPlatform _platform;
	public InputFile _output_path;
	public InputEnum _config;
	public InputString _app_title;
	public Gtk.Stack _stack;
	public Gtk.Box _check_config_box;
	public Gtk.Widget _deployer_options;
	public Gtk.Box _deploying_box;
	public Gtk.Label _deploying_title;
	public Gtk.Spinner _deploying_spinner;
	public Gtk.Label _deploying_message;
	public Gtk.Button _deploying_back;
	public Gtk.Button _deploying_open;
	public Gtk.Button _deploying_repeat;
	public string? _deploying_path;
	public unowned DeployerCheckConfig _check_config;

	public DeployerPage(TargetPlatform target_platform
		, Gtk.Widget deployer_options
		, InputFile output_path
		, InputEnum config
		, InputString app_title
		, DeployerCheckConfig? check_config = null
		)
	{
		Object(orientation: Gtk.Orientation.VERTICAL);
		_platform = target_platform;
		_output_path = output_path;
		_config = config;
		_app_title = app_title;
		_stack = new Gtk.Stack();
		_deployer_options = deployer_options;
		_check_config = check_config;

		string h1 = "<span font_weight=\"bold\" size=\"x-large\">%s</span>".printf(_("Not configured"));
		string p1 = _("The %s deployer has not been configured yet").printf(target_platform.to_label());
		string p2 = _("Follow <a href=\"\">the instructions</a> to get started");

		var h1l = new Gtk.Label(null);
		h1l.set_markup(h1);
		h1l.valign = Gtk.Align.CENTER;

		var p1l = new Gtk.Label(null);
		p1l.set_markup(p1);
		p1l.valign = Gtk.Align.CENTER;

		var p2l = new Gtk.Label(null);
#if CROWN_GTK3
		p2l.get_style_context().add_class("colorfast-link");
#else
		p2l.add_css_class("colorfast-link");
#endif
		p2l.set_markup(p2);
		p2l.valign = Gtk.Align.CENTER;
		p2l.activate_link.connect(() => {
				try {
					string CROWN_DEPLOY_URL = CROWN_LATEST_DOCS_URL + "/deploying";
					string CROWN_DEPLOY_CONFIG_URL = CROWN_DEPLOY_URL + "/%s.html".printf(target_platform.to_key());
					AppInfo.launch_default_for_uri(CROWN_DEPLOY_CONFIG_URL, null);
				} catch (Error e) {
					loge(e.message);
				}
				return true;
			});
		_check_config_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
		_check_config_box.valign = Gtk.Align.CENTER;
#if CROWN_GTK3
		_check_config_box.pack_start(h1l);
		_check_config_box.pack_start(p1l);
		_check_config_box.pack_start(p2l);
#else
		_check_config_box.append(h1l);
		_check_config_box.append(p1l);
		_check_config_box.append(p2l);
#endif

		_deploying_title = new Gtk.Label(null);
		_deploying_title.set_markup("<span font_weight=\"bold\" size=\"x-large\">Deploying</span>");
		_deploying_title.valign = Gtk.Align.CENTER;

		_deploying_spinner = new Gtk.Spinner();
		_deploying_spinner.start();

		_deploying_message = new Gtk.Label("");
		_deploying_message.valign = Gtk.Align.CENTER;

		_deploying_back = new Gtk.Button.with_label("Back");
#if CROWN_GTK3
		_deploying_back.no_show_all = true;
#else
		_deploying_back.visible = false;
#endif
		_deploying_back.clicked.connect(() => { _stack.set_visible_child(_deployer_options); });

		_deploying_open = new Gtk.Button.with_label("Open Folder");
#if CROWN_GTK3
		_deploying_open.no_show_all = true;
#else
		_deploying_open.visible = false;
#endif
		_deploying_open.clicked.connect(() => {
				if (_deploying_path != null)
					open_directory(_deploying_path);
			});

		_deploying_repeat = new Gtk.Button.with_label("Package Again");
#if CROWN_GTK3
		_deploying_repeat.no_show_all = true;
		_deploying_repeat.get_style_context().add_class("suggested-action");
#else
		_deploying_repeat.visible = false;
		_deploying_repeat.add_css_class("suggested-action");
#endif

		var deploying_buttons = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
		deploying_buttons.halign = Gtk.Align.CENTER;
#if CROWN_GTK3
		deploying_buttons.pack_start(_deploying_open, false, true, 0);
		deploying_buttons.pack_start(_deploying_repeat, false, true, 0);
		deploying_buttons.pack_start(_deploying_back, false, true, 0);
#else
		deploying_buttons.append(_deploying_open);
		deploying_buttons.append(_deploying_repeat);
		deploying_buttons.append(_deploying_back);
#endif

		_deploying_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
		_deploying_box.valign = Gtk.Align.CENTER;
#if CROWN_GTK3
		_deploying_box.pack_start(_deploying_title);
		_deploying_box.pack_start(_deploying_spinner);
		_deploying_box.pack_start(_deploying_message);
		_deploying_box.pack_start(deploying_buttons);

		_stack.add(_check_config_box);
		_stack.add(_deploying_box);
		_stack.add(_deployer_options);

		this.pack_start(_stack);
#else
		_deploying_box.append(_deploying_title);
		_deploying_box.append(_deploying_spinner);
		_deploying_box.append(_deploying_message);
		_deploying_box.append(deploying_buttons);

		_stack.add_child(_check_config_box);
		_stack.add_child(_deploying_box);
		_stack.add_child(_deployer_options);

		this.append(_stack);
#endif

		this.map.connect(on_map);
	}

	public void on_map()
	{
		Gtk.Widget visible_child = _stack.get_visible_child();
		if (visible_child == _deploying_box)
			return;

		if (_check_config != null) {
			if (_check_config() != 0)
				_stack.set_visible_child(_check_config_box);
			else
				_stack.set_visible_child(_deployer_options);
		} else {
				_stack.set_visible_child(_deployer_options);
		}
	}

	public void deploy_started()
	{
		_deploying_path = null;
		_deploying_title.set_markup("<span font_weight=\"bold\" size=\"x-large\">Deploying</span>");
		_deploying_spinner.visible = true;
		_deploying_spinner.start();
		_deploying_message.label = "";
		_deploying_back.visible = false;
		_deploying_open.visible = false;
		_deploying_repeat.visible = false;
		_stack.set_visible_child(_deploying_box);
	}

	public void deploy_finished(int status, string path)
	{
		bool success = status == 0;
		_deploying_path = success ? path : null;
		_deploying_spinner.stop();
		_deploying_spinner.visible = false;
		_deploying_title.set_markup(success
			? "<span font_weight=\"bold\" size=\"x-large\">Deployment completed</span>"
			: "<span font_weight=\"bold\" size=\"x-large\">Deployment failed</span>"
			);
		_deploying_message.label = success
			? "Package artifacts are ready."
			: "Check the console for details."
			;
		_deploying_back.visible = true;
		_deploying_open.visible = success;
		_deploying_repeat.visible = true;
	}
}

#if CROWN_PLATFORM_WINDOWS
public bool can_build_32bit_arm = false;
#else
public bool can_build_32bit_arm = true;
#endif

public class DeployDialog : Gtk.Window
{
	public RuntimeInstance _editor;
	public Project _project;

	// Android page.
	public Gtk.Button _android_deploy_button;
	public InputFile _android_output_path;
	public InputEnum _android_config;
	public InputBool _android_armv7;
	public InputBool _android_armv8;
	public InputBool _android_use_debug_keystore;
	public InputFile _android_keystore;
	public Gtk.Entry _android_keystore_password;
	public Gtk.Entry _android_key_alias;
	public Gtk.Entry _android_key_password;
	public InputString _android_app_title;
	public Gtk.Entry _android_app_identifier;
	public Gtk.Entry _android_app_version_code;
	public Gtk.Entry _android_app_version_name;
	public Gtk.Entry _android_min_sdk_version;
	public Gtk.Entry _android_target_sdk_version;
	public InputFile _android_manifest;
	public PropertyGridSet _android_set;
	public Gtk.Box _android_box;
	public AndroidDeployer _android;
	public DeployerPage _android_page;

	// HTML5 page.
	public Gtk.Button _html5_deploy_button;
	public InputFile _html5_output_path;
	public InputEnum _html5_config;
	public InputBool _html5_wasm;
	public InputBool _html5_wasm64;
	public InputString _html5_app_title;
	public InputFile _html5_index;
	public InputString _html5_bundle_url;
	public PropertyGridSet _html5_set;
	public Gtk.Box _html5_box;
	public HTML5Deployer _html5;
	public DeployerPage _html5_page;

	// Linux page.
	public Gtk.Button _linux_deploy_button;
	public InputFile _linux_output_path;
	public InputEnum _linux_config;
	public InputString _linux_app_title;
	public PropertyGridSet _linux_set;
	public Gtk.Box _linux_box;
	public DeployerPage _linux_page;

	// Windows page.
	public Gtk.Button _windows_deploy_button;
	public InputFile _windows_output_path;
	public InputEnum _windows_config;
	public InputString _windows_app_title;
	public PropertyGridSet _windows_set;
	public Gtk.Box _windows_box;
	public DeployerPage _windows_page;

	public Gtk.Notebook _notebook;
	public Gtk.EventControllerKey _controller_key;

	public signal void deploy(DeployOptions options);

	public DeployDialog(Project project, RuntimeInstance editor)
	{
		this.title = _("Deploy");
		this.set_icon_name(CROWN_EDITOR_ICON_NAME);

		_project = project;
		_editor = editor;

		// Android page.
		_android_deploy_button = make_deploy_button(TargetPlatform.ANDROID);
		_android_deploy_button.clicked.connect(() => {
				// Validate input fields.
				string? output_path = _android_output_path.value;
				if (output_path == null) {
					loge(_("Select a valid output Destination"));
					return;
				}

				string app_title = _android_app_title.value.strip();
				if (app_title.length == 0) {
					loge(_("Enter a valid App Title"));
					return;
				}

				string app_identifier = _android_app_identifier.text.strip();
				if (app_title.length == 0 || app_identifier.split(".").length != 3) {
					loge(_("Enter a valid App Identifier"));
					return;
				}

				int app_version_code;
				if (int.try_parse(_android_app_version_code.text, out app_version_code) == false) {
					loge(_("Enter a valid App Version Code"));
					return;
				}

				string app_version_name = _android_app_version_name.text.strip();
				if (app_version_name.length == 0) {
					loge(_("Enter a valid App Version Name"));
					return;
				}

				int min_sdk_version;
				if (int.try_parse(_android_min_sdk_version.text, out min_sdk_version) == false) {
					loge("Enter a valid Min SDK Version");
					return;
				}

				int target_sdk_version;
				if (int.try_parse(_android_target_sdk_version.text, out target_sdk_version) == false) {
					loge("Enter a valid Target SDK Version");
					return;
				}

				string? keystore_path = _android_use_debug_keystore.value
					? ""
					: _android_keystore.value
					;
				if (keystore_path == null) {
					loge(_("Enter a valid Keystore file"));
					return;
				}
				if (!_android_use_debug_keystore.value && keystore_path.length == 0) {
					loge("Enter a valid Keystore file");
					return;
				}

				string keystore_pass = _android_use_debug_keystore.value
					? "android"
					: _android_keystore_password.text
					;
				if (keystore_pass.length == 0) {
					loge(_("Enter a valid Keystore Password"));
					return;
				}

				string key_alias = _android_use_debug_keystore.value
					? "androiddebugkey"
					: _android_key_alias.text
					;
				if (key_alias.length == 0) {
					loge(_("Enter a valid Key Alias"));
					return;
				}

				string key_pass = _android_use_debug_keystore.value
					? "android"
					: _android_key_password.text
					;
				if (key_pass.length == 0) {
					loge(_("Enter a valid Key Password"));
					return;
				}

				string? android_manifest_path_or_null = _android_manifest.value;
				string android_manifest_path = android_manifest_path_or_null == null ? "" : (string)android_manifest_path_or_null;

				TargetArch[] archs =
				{
					TargetArch.ARM,
					TargetArch.ARM64
				};

				for (int ii = 0; ii < archs.length; ++ii) {
					if (archs[ii] == TargetArch.ARM && !_android_armv7.value)
						continue;
					if (archs[ii] == TargetArch.ARM64 && !_android_armv8.value)
						continue;

					// Create the package.
					DeployOptions options = DeployOptions();
					options.platform = TargetPlatform.ANDROID;
					options.output_dir = output_path;
					options.config = (TargetConfig)int.parse(_android_config.value);
					options.app_title = app_title;
					options.app_id = app_identifier;
					options.app_version_code = app_version_code;
					options.app_version_name = app_version_name;
					options.min_sdk_version = min_sdk_version;
					options.target_sdk_version = target_sdk_version;
					options.keystore = (string)keystore_path;
					options.keystore_pass = keystore_pass;
					options.key_alias = key_alias;
					options.key_pass = key_pass;
					options.arch = archs[ii];
					options.manifest = android_manifest_path;
					deploy(options);
				}
			});

		_android_output_path = new InputFile(Gtk.FileChooserAction.SELECT_FOLDER);
		_android_config = make_deploy_config_combo();
		_android_armv7 = new InputBool();
		_android_armv7.value = false;
		_android_armv8 = new InputBool();
		_android_armv8.value = true;
		_android_use_debug_keystore = new InputBool();
		_android_keystore = new InputFile(Gtk.FileChooserAction.OPEN);
		_android_keystore_password = new Gtk.Entry();
		_android_keystore_password.set_visibility(false);
		_android_keystore_password.input_purpose = Gtk.InputPurpose.PASSWORD;
		_android_key_alias = new Gtk.Entry();
		_android_key_password = new Gtk.Entry();
		_android_key_password.set_visibility(false);
		_android_key_password.input_purpose = Gtk.InputPurpose.PASSWORD;
		_android_app_title = new InputString();
		_android_app_title._entry.placeholder_text = _("My Application");
		_android_app_title.value = _project.name();
		_android_app_identifier = new Gtk.Entry();
		_android_app_identifier.placeholder_text = "org.company.product";
		_android_app_version_code = new Gtk.Entry();
		_android_app_version_code.input_purpose = Gtk.InputPurpose.DIGITS;
		_android_app_version_code.placeholder_text = "1";
		_android_app_version_name = new Gtk.Entry();
		_android_app_version_name.placeholder_text = "1.0";
		_android_min_sdk_version = new Gtk.Entry();
		_android_min_sdk_version.input_purpose = Gtk.InputPurpose.DIGITS;
		_android_min_sdk_version.text = "24";
		_android_target_sdk_version = new Gtk.Entry();
		_android_target_sdk_version.input_purpose = Gtk.InputPurpose.DIGITS;
		_android_target_sdk_version.text = "34";
		_android_manifest = new InputFile(Gtk.FileChooserAction.OPEN);

#if CROWN_GTK3
		Gtk.Button android_manifest_save = new Gtk.Button.from_icon_name("document-save-as-symbolic", Gtk.IconSize.SMALL_TOOLBAR);
#else
		Gtk.Button android_manifest_save = new Gtk.Button.from_icon_name("document-save-as-symbolic");
#endif
		android_manifest_save.set_can_focus(false);
		android_manifest_save.set_tooltip_text("Save generated AndroidManifest.xml");
		android_manifest_save.clicked.connect(() => {
				Gtk.FileChooserDialog dlg = new Gtk.FileChooserDialog("Save AndroidManifest.xml"
					, this
					, Gtk.FileChooserAction.SAVE
					, "Cancel"
					, Gtk.ResponseType.CANCEL
					, "Save"
					, Gtk.ResponseType.ACCEPT
					);
#if CROWN_GTK3
				dlg.set_do_overwrite_confirmation(true);
#endif
				dlg.set_current_name("AndroidManifest.xml");
				dlg.response.connect((response_id) => {
						if (response_id == Gtk.ResponseType.ACCEPT) {
							string app_title = _android_app_title.value.strip();
							if (app_title.length == 0)
								app_title = "My Application";

							string app_identifier = _android_app_identifier.text.strip();
							if (app_identifier.length == 0 || app_identifier.split(".").length != 3)
								app_identifier = "org.crownengine.game";

							int app_version_code;
							if (int.try_parse(_android_app_version_code.text, out app_version_code) == false || app_version_code <= 0)
								app_version_code = 1;

							string app_version_name = _android_app_version_name.text.strip();
							if (app_version_name.length == 0)
								app_version_name = "1.0";

							int min_sdk_version;
							if (int.try_parse(_android_min_sdk_version.text, out min_sdk_version) == false || min_sdk_version <= 0)
								min_sdk_version = 24;

							int target_sdk_version;
							if (int.try_parse(_android_target_sdk_version.text, out target_sdk_version) == false || target_sdk_version <= 0)
								target_sdk_version = 34;
							if (target_sdk_version < min_sdk_version)
								target_sdk_version = min_sdk_version;

							AndroidDeployer.generate_manifest(dlg.get_file().get_path()
								, app_title
								, app_identifier
								, app_version_code
								, app_version_name
								, min_sdk_version
								, target_sdk_version
								);
						}
						dlg.destroy();
					});
#if CROWN_GTK3
				dlg.show_all();
#else
				dlg.show();
#endif
			});

		_android_use_debug_keystore.value = true;
		_android_use_debug_keystore.value_changed.connect(() => { android_set_debug_keystore(); });
		android_set_debug_keystore();
		_android_manifest.value_changed.connect(() => {
				bool sensitive = _android_manifest.value == null;
				_android_app_title.sensitive = sensitive;
				_android_app_identifier.sensitive = sensitive;
				_android_app_version_code.sensitive = sensitive;
				_android_app_version_name.sensitive = sensitive;
				_android_min_sdk_version.sensitive = sensitive;
				_android_target_sdk_version.sensitive = sensitive;
			});

		_android_set = new PropertyGridSet();

		// Android Output grid.
		PropertyGrid cv;
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Destination"), _android_output_path);
		cv.add_row(_("Config"), _android_config);
		cv.add_row("ARMv7-A", _android_armv7).sensitive = can_build_32bit_arm;
		_android_armv7.sensitive = can_build_32bit_arm;
		cv.add_row("ARMv8-A", _android_armv8);
		_android_set.add_property_grid(cv, _("Output"));

		// Android Application.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Title"), _android_app_title);
		cv.add_row(_("Identifier"), _android_app_identifier);
		cv.add_row(_("Version Code"), _android_app_version_code);
		cv.add_row(_("Version Name"), _android_app_version_name);
		cv.add_row(_("Min SDK Version"), _android_min_sdk_version);
		cv.add_row(_("Target SDK Version"), _android_target_sdk_version);
		Gtk.Box android_manifest_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
#if CROWN_GTK3
		android_manifest_box.pack_start(_android_manifest, true, true, 0);
		android_manifest_box.pack_start(android_manifest_save, false, false, 0);
#else
		android_manifest_box.append(_android_manifest);
		android_manifest_box.append(android_manifest_save);
#endif
		cv.add_row(_("Manifest"), android_manifest_box);
		_android_set.add_property_grid(cv, _("Application"));

		// Android Signing.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Use debug keystore"), _android_use_debug_keystore);
		cv.add_row(_("Keystore"), _android_keystore);
		cv.add_row(_("Keystore password"), _android_keystore_password);
		cv.add_row(_("Alias"), _android_key_alias);
		cv.add_row(_("Key password"), _android_key_password);
		_android_set.add_property_grid(cv, _("Signing"));

		// Android box.
		_android_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		_android_box.pack_start(_android_deploy_button, false, true, 0);
		_android_box.pack_start(_android_set, false, true, 0);
#else
		_android_box.append(_android_deploy_button);
		_android_box.append(_android_set);
#endif
		_android = new AndroidDeployer();
		_android_page = new DeployerPage(TargetPlatform.ANDROID
			, _android_box
			, _android_output_path
			, _android_config
			, _android_app_title
			, _android.check_config
			);
		_android_page._deploying_repeat.clicked.connect(() => { _android_deploy_button.clicked(); });

		// HTML5 page.
		_html5_deploy_button = make_deploy_button(TargetPlatform.HTML5);
		_html5_deploy_button.clicked.connect(() => {
				// Validate input fields.
				string? output_path = _html5_output_path.value;
				if (output_path == null) {
					loge(_("Select a valid output Destination"));
					return;
				}

				string app_title = _html5_app_title.value.strip();
				if (app_title.length == 0) {
					loge(_("Enter a valid Title"));
					return;
				}

				string? index_html_path_or_null = _html5_index.value;
				string index_html_path = index_html_path_or_null == null ? "" : (string)index_html_path_or_null;

				TargetArch[] archs =
				{
					TargetArch.WASM,
					TargetArch.WASM64
				};

				for (int ii = 0; ii < archs.length; ++ii) {
					if (archs[ii] == TargetArch.WASM && !_html5_wasm.value)
						continue;
					if (archs[ii] == TargetArch.WASM64 && !_html5_wasm64.value)
						continue;

					// Create the package.
					DeployOptions options = DeployOptions();
					options.platform = TargetPlatform.HTML5;
					options.output_dir = output_path;
					options.config = (TargetConfig)int.parse(_html5_config.value);
					options.arch = archs[ii];
					options.app_title = app_title;
					options.index_html = index_html_path;
					options.bundle_url = _html5_bundle_url.value;
					deploy(options);
				}
			});

		_html5_output_path = new InputFile(Gtk.FileChooserAction.SELECT_FOLDER);
		_html5_config = make_deploy_config_combo();
		_html5_wasm = new InputBool();
		_html5_wasm.value = true;
		_html5_wasm64 = new InputBool();
		_html5_wasm64.value = false;
		_html5_app_title = new InputString();
		_html5_app_title._entry.placeholder_text = _("My Application");
		_html5_app_title.value = _project.name();
		_html5_index = new InputFile(Gtk.FileChooserAction.OPEN);
		_html5_index.value_changed.connect(() => {
				_html5_config.sensitive = _html5_index.value == null;
			});
		_html5_bundle_url = new InputString();

#if CROWN_GTK3
		Gtk.Button html5_index_save = new Gtk.Button.from_icon_name("document-save-as-symbolic", Gtk.IconSize.SMALL_TOOLBAR);
#else
		Gtk.Button html5_index_save = new Gtk.Button.from_icon_name("document-save-as-symbolic");
#endif
		html5_index_save.set_can_focus(false);
		html5_index_save.set_tooltip_text("Save generated index.html");
		html5_index_save.clicked.connect(() => {
				Gtk.FileChooserDialog dlg = new Gtk.FileChooserDialog("Save index.html"
					, this
					, Gtk.FileChooserAction.SAVE
					, "Cancel"
					, Gtk.ResponseType.CANCEL
					, "Save"
					, Gtk.ResponseType.ACCEPT
					);
#if CROWN_GTK3
				dlg.set_do_overwrite_confirmation(true);
#endif
				dlg.set_current_name("index.html");
				dlg.response.connect((response_id) => {
						if (response_id == Gtk.ResponseType.ACCEPT) {
							string config_name[] =
							{
								"release",
								"development",
#if CROWN_DEBUG
								"debug"
#endif
							};
							int config;
							if (int.try_parse(_html5_config.value, out config) == false || config < 0 || config >= config_name.length)
								config = (int)TargetConfig.RELEASE;

							HTML5Deployer.generate_index(dlg.get_file().get_path(), "crown-%s".printf(config_name[config]), _html5_bundle_url.value);
						}
						dlg.destroy();
					});
#if CROWN_GTK3
				dlg.show_all();
#else
				dlg.show();
#endif
			});

		_html5_set = new PropertyGridSet();

		// HTML5 box.
		_html5_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		_html5_box.pack_start(_html5_deploy_button, false, true, 0);
		_html5_box.pack_start(_html5_set, false, true, 0);
#else
		_html5_box.append(_html5_deploy_button);
		_html5_box.append(_html5_set);
#endif
		_html5 = new HTML5Deployer();
		_html5_page = new DeployerPage(TargetPlatform.HTML5
			, _html5_box
			, _html5_output_path
			, _html5_config
			, _html5_app_title
			, _html5.check_config
			);
		_html5_page._deploying_repeat.clicked.connect(() => { _html5_deploy_button.clicked(); });

		// HTML5 General page.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Destination"), _html5_output_path);
		cv.add_row(_("Config"), _html5_config);
		cv.add_row("wasm", _html5_wasm);
		cv.add_row("wasm64", _html5_wasm64);
		_html5_set.add_property_grid(cv, _("Output"));

		// HTML5 Application.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Title"), _html5_app_title);
		Gtk.Box html5_index_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 4);
#if CROWN_GTK3
		html5_index_box.pack_start(_html5_index, true, true, 0);
		html5_index_box.pack_start(html5_index_save, false, false, 0);
#else
		html5_index_box.append(_html5_index);
		html5_index_box.append(html5_index_save);
#endif
		cv.add_row(_("Index"), html5_index_box);
		cv.add_row(_("Bundle URL"), _html5_bundle_url);
		_html5_set.add_property_grid(cv, _("Application"));

		// Linux page.
		_linux_deploy_button = make_deploy_button(TargetPlatform.LINUX);
		_linux_deploy_button.clicked.connect(() => {
				// Validate input fields.
				string? output_path = _linux_output_path.value;
				if (output_path == null) {
					loge(_("Select a valid output Destination"));
					return;
				}

				string app_title = _linux_app_title.value.strip();
				if (app_title.length == 0) {
					loge(_("Enter a valid Title"));
					return;
				}

				// Create the package.
				DeployOptions options = DeployOptions();
				options.platform = TargetPlatform.LINUX;
				options.output_dir = output_path;
				options.config = (TargetConfig)int.parse(_linux_config.value);
				options.app_title = app_title;
				deploy(options);
			});

		_linux_output_path = new InputFile(Gtk.FileChooserAction.SELECT_FOLDER);
		_linux_config = make_deploy_config_combo();
		_linux_app_title = new InputString();
		_linux_app_title._entry.placeholder_text = _("My Application");
		_linux_app_title.value = _project.name();

		_linux_set = new PropertyGridSet();

		// Linux box.
		_linux_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		_linux_box.pack_start(_linux_deploy_button, false, true, 0);
		_linux_box.pack_start(_linux_set, false, true, 0);
#else
		_linux_box.append(_linux_deploy_button);
		_linux_box.append(_linux_set);
#endif
		_linux_page = new DeployerPage(TargetPlatform.LINUX
			, _linux_box
			, _linux_output_path
			, _linux_config
			, _linux_app_title
			);
		_linux_page._deploying_repeat.clicked.connect(() => { _linux_deploy_button.clicked(); });

		// Linux General page.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Destination"), _linux_output_path);
		cv.add_row(_("Config"), _linux_config);
		_linux_set.add_property_grid(cv, _("Output"));

		// Linux Application.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Title"), _linux_app_title);
		_linux_set.add_property_grid(cv, _("Application"));

		// Windows page.
		_windows_deploy_button = make_deploy_button(TargetPlatform.WINDOWS);
		_windows_deploy_button.clicked.connect(() => {
				// Validate input fields.
				string? output_path = _windows_output_path.value;
				if (output_path == null) {
					loge(_("Select a valid output Destination"));
					return;
				}

				string app_title = _windows_app_title.value.strip();
				if (app_title.length == 0) {
					loge(_("Enter a valid Title"));
					return;
				}

				// Create the package.
				DeployOptions options = DeployOptions();
				options.platform = TargetPlatform.WINDOWS;
				options.output_dir = output_path;
				options.config = (TargetConfig)int.parse(_windows_config.value);
				options.app_title = app_title;
				deploy(options);
			});

		_windows_output_path = new InputFile(Gtk.FileChooserAction.SELECT_FOLDER);
		_windows_config = make_deploy_config_combo();
		_windows_app_title = new InputString();
		_windows_app_title._entry.placeholder_text = _("My Application");
		_windows_app_title.value = _project.name();

		_windows_set = new PropertyGridSet();

		// Windows box.
		_windows_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		_windows_box.pack_start(_windows_deploy_button, false, true, 0);
		_windows_box.pack_start(_windows_set, false, true, 0);
#else
		_windows_box.append(_windows_deploy_button);
		_windows_box.append(_windows_set);
#endif
		_windows_page = new DeployerPage(TargetPlatform.WINDOWS
			, _windows_box
			, _windows_output_path
			, _windows_config
			, _windows_app_title
			);
		_windows_page._deploying_repeat.clicked.connect(() => { _windows_deploy_button.clicked(); });

		// Windows General page.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Destination"), _windows_output_path);
		cv.add_row(_("Config"), _windows_config);
		_windows_set.add_property_grid(cv, _("Output"));

		// Windows Application.
		cv = new PropertyGrid();
		cv.column_homogeneous = true;
		cv.add_row(_("Title"), _windows_app_title);
		_windows_set.add_property_grid(cv, _("Application"));

		// Add pages.
		_notebook = new Gtk.Notebook();
#if CROWN_PLATFORM_LINUX
		_notebook.append_page(_linux_page, new Gtk.Label(TargetPlatform.LINUX.to_label()));
#elif CROWN_PLATFORM_WINDOWS
		_notebook.append_page(_windows_page, new Gtk.Label(TargetPlatform.WINDOWS.to_label()));
#endif
		_notebook.append_page(_android_page, new Gtk.Label(TargetPlatform.ANDROID.to_label()));
		_notebook.append_page(_html5_page, new Gtk.Label(TargetPlatform.HTML5.to_label()));
		_notebook.vexpand = true;
		_notebook.show_border = false;

#if CROWN_GTK3
		_controller_key = new Gtk.EventControllerKey(this);
#else
		_controller_key = new Gtk.EventControllerKey();
#endif
		_controller_key.key_pressed.connect(on_key_pressed);
#if !CROWN_GTK3
		((Gtk.Widget)this).add_controller(_controller_key);
#endif

		this.set_default_size(464, 623);
#if CROWN_GTK3
		this.add(_notebook);
#else
		this.set_child(_notebook);
#endif

		if (!_project.is_temporary()) {
			load_settings();
			this.hide.connect(save_settings);
		}
	}

	public static string? setting_string(GLib.Value? value)
	{
		return value != null && value.holds(typeof(string)) ? (string)value : null;
	}

	public static void load_bool(InputBool input, GLib.Value? value)
	{
		if (value != null && value.holds(typeof(bool)))
			input.value = (bool)value;
	}

	public static void load_entry(Gtk.Entry entry, GLib.Value? value)
	{
		string? text = setting_string(value);
		if (text != null)
			entry.text = text;
	}

	public static void load_path(InputFile file, GLib.Value? value)
	{
		string? path = setting_string(value);
		if (path != null && GLib.Path.is_absolute(path))
			file.value = path;
	}

	public static GLib.Value? save_path(InputFile file)
	{
		if (file.value == null)
			return null;
		return file.value;
	}

	public void load_settings()
	{
		GLib.HashTable<string, GLib.Value?> settings;
		try {
			string path = GLib.Path.build_filename(_project.user_dir(), "deploy.sjson");
			settings = SJSON.load_from_path(path);
		} catch (JsonSyntaxError e) {
			return;
		}

		string? platform = setting_string(settings["platform"]);
		for (int i = 0; i < _notebook.get_n_pages(); ++i) {
			var page = (DeployerPage)_notebook.get_nth_page(i);
			string key = page._platform.to_key();
			if (platform == key) {
#if CROWN_GTK3
				// GTK3 cannot select a hidden notebook page.
				page.show();
#endif
				_notebook.set_current_page(i);
			}

			GLib.Value? value = settings[key];
			if (value == null || !value.holds(typeof(GLib.HashTable)))
				continue;

			var data = (GLib.HashTable<string, GLib.Value?>)value;
			load_path(page._output_path, data["output_dir"]);
			page._app_title.value = setting_string(data["app_title"]) ?? page._app_title.value;

			string? config = setting_string(data["config"]);
			if (config == TargetConfig.DEVELOPMENT.to_key())
				page._config.value = ((int)TargetConfig.DEVELOPMENT).to_string();
#if CROWN_DEBUG
			else if (config == TargetConfig.DEBUG.to_key())
				page._config.value = ((int)TargetConfig.DEBUG).to_string();
#endif

			if (page == _android_page) {
				if (can_build_32bit_arm)
					load_bool(_android_armv7, data["armv7"]);
				load_bool(_android_armv8, data["armv8"]);
				load_entry(_android_app_identifier, data["app_id"]);
				load_entry(_android_app_version_code, data["app_version_code"]);
				load_entry(_android_app_version_name, data["app_version_name"]);
				load_entry(_android_min_sdk_version, data["min_sdk_version"]);
				load_entry(_android_target_sdk_version, data["target_sdk_version"]);
				load_path(_android_manifest, data["manifest"]);
				load_bool(_android_use_debug_keystore, data["use_debug_keystore"]);
				load_path(_android_keystore, data["keystore"]);
				load_entry(_android_key_alias, data["key_alias"]);
			} else if (page == _html5_page) {
				load_bool(_html5_wasm, data["wasm"]);
				load_bool(_html5_wasm64, data["wasm64"]);
				load_path(_html5_index, data["index_html"]);
				_html5_bundle_url.value = setting_string(data["bundle_url"]) ?? "";
			}
		}
	}

	public void save_settings()
	{
		var settings = new GLib.HashTable<string, GLib.Value?>(GLib.str_hash, GLib.str_equal);
		for (int i = 0; i < _notebook.get_n_pages(); ++i) {
			var page = (DeployerPage)_notebook.get_nth_page(i);
			string key = page._platform.to_key();
			if (i == _notebook.get_current_page())
				settings["platform"] = key;

			var data = new GLib.HashTable<string, GLib.Value?>(GLib.str_hash, GLib.str_equal);
			settings[key] = data;
			data["output_dir"] = save_path(page._output_path);
			data["config"] = ((TargetConfig)int.parse(page._config.value)).to_key();
			// A focused InputString may still have uncommitted text.
			data["app_title"] = page._app_title._entry.text;

			if (page == _android_page) {
				data["armv7"] = _android_armv7.value;
				data["armv8"] = _android_armv8.value;
				data["app_id"] = _android_app_identifier.text;
				data["app_version_code"] = _android_app_version_code.text;
				data["app_version_name"] = _android_app_version_name.text;
				data["min_sdk_version"] = _android_min_sdk_version.text;
				data["target_sdk_version"] = _android_target_sdk_version.text;
				data["manifest"] = save_path(_android_manifest);
				data["use_debug_keystore"] = _android_use_debug_keystore.value;
				data["keystore"] = save_path(_android_keystore);
				data["key_alias"] = _android_key_alias.text;
			} else if (page == _html5_page) {
				data["wasm"] = _html5_wasm.value;
				data["wasm64"] = _html5_wasm64.value;
				data["index_html"] = save_path(_html5_index);
				data["bundle_url"] = _html5_bundle_url._entry.text;
			}
		}

		try {
			string path = GLib.Path.build_filename(_project.user_dir(), "deploy.sjson");
			SJSON.save(settings, path);
		} catch (JsonWriteError e) {
			loge(e.message);
		}
	}

	public bool on_key_pressed(uint keyval, uint keycode, Gdk.ModifierType state)
	{
		if (keyval == Gdk.Key.Escape)
			this.close();

		return Gdk.EVENT_PROPAGATE;
	}

	public void android_set_debug_keystore()
	{
		bool sensitive = !_android_use_debug_keystore.value;
		_android_keystore.sensitive = sensitive;
		_android_keystore_password.sensitive = sensitive;
		_android_key_alias.sensitive = sensitive;
		_android_key_password.sensitive = sensitive;
	}
}

} /* namespace Crown */
