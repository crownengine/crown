/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
public Gdk.RGBA collider_color = { 1.0f, 0.5f, 0.0f, 1.0f };

public enum Pivot
{
	TOP_LEFT,
	TOP_CENTER,
	TOP_RIGHT,
	LEFT,
	CENTER,
	RIGHT,
	BOTTOM_LEFT,
	BOTTOM_CENTER,
	BOTTOM_RIGHT
}

[Compact]
public class SpriteImportOptions
{
	public bool options_loaded;
	public string unit_name;
	public Vector2 cells;
	public Vector2 cell;
	public Vector2 offset;
	public Vector2 spacing;
	public int pivot;
	public double layer;
	public double depth;
	public bool collision_enabled;
	public Vector2 collision_xy;
	public Vector2 collision_wh;
	public Vector2 circle_collision_center;
	public double circle_collision_radius;
	public Vector2 capsule_collision_center;
	public double capsule_collision_radius;
	public double capsule_collision_height;
	public string shape_active_name;
	public string actor_class;
	public bool lock_rotation_z;
	public double mass;

	public SpriteImportOptions(string unit_name, int image_width, int image_height)
	{
		options_loaded = false;
		this.unit_name = unit_name;
		cells = Vector2(1.0, 1.0);
		cell = Vector2(image_width / cells.x, image_height / cells.y);
		offset = Vector2(0.0, 0.0);
		spacing = Vector2(0.0, 0.0);
		pivot = Pivot.CENTER;
		layer = 0.0;
		depth = 0.0;
		collision_enabled = true;
		collision_xy = Vector2(0.0, 0.0);
		collision_wh = Vector2(32.0, 32.0);
		circle_collision_center = Vector2(cell.x/2.0, cell.y/2.0);
		circle_collision_radius = 32.0;
		capsule_collision_center = Vector2(cell.x/2.0, cell.y/2.0);
		capsule_collision_radius = 32.0;
		capsule_collision_height = 64.0;
		shape_active_name = "square_collider";
		actor_class = "static";
		lock_rotation_z = true;
		mass = 10.0;
	}

	public void decode(GLib.HashTable<string, Value?> obj)
	{
		cells = Vector2(number_as_double(obj["num_h"]), number_as_double(obj["num_v"]));
		cell = Vector2(number_as_double(obj["cell_w"]), number_as_double(obj["cell_h"]));
		offset = Vector2(number_as_double(obj["offset_x"]), number_as_double(obj["offset_y"]));
		spacing = Vector2(number_as_double(obj["spacing_x"]), number_as_double(obj["spacing_y"]));
		layer = number_as_double(obj["layer"]);
		depth = number_as_double(obj["depth"]);
		pivot = (int)number_as_double(obj["pivot"]);
		collision_enabled = (bool)obj["collision_enabled"];
		collision_xy = Vector2(number_as_double(obj["collision_x"]), number_as_double(obj["collision_y"]));
		collision_wh = Vector2(number_as_double(obj["collision_w"]), number_as_double(obj["collision_h"]));

		circle_collision_center = Vector2(obj.contains("circle_collision_center_x") ? number_as_double(obj["circle_collision_center_x"]) : cell.x/2.0, obj.contains("circle_collision_center_y") ? number_as_double(obj["circle_collision_center_y"]) : cell.y/2.0);
		circle_collision_radius = obj.contains("circle_collision_radius") ? number_as_double(obj["circle_collision_radius"]) : 32;

		capsule_collision_center = Vector2(obj.contains("capsule_collision_center_x") ? number_as_double(obj["capsule_collision_center_x"]) : cell.x/2.0, obj.contains("capsule_collision_center_y") ? number_as_double(obj["capsule_collision_center_y"]) : cell.y/2.0);
		capsule_collision_radius = obj.contains("capsule_collision_radius") ? number_as_double(obj["capsule_collision_radius"]) : 32;
		capsule_collision_height = obj.contains("capsule_collision_height") ? number_as_double(obj["capsule_collision_height"]) : 64;

		shape_active_name = obj.contains("shape_active_name") ? ((string)obj["shape_active_name"]).dup() : "square_collider";
		actor_class = obj.contains("actor_class") ? ((string)obj["actor_class"]).dup() : "static";
		lock_rotation_z = obj.contains("lock_rotation_z") ? (bool)obj["lock_rotation_z"] : true;
		mass = obj.contains("mass") ? number_as_double(obj["mass"]) : 10.0;
		options_loaded = true;
	}

	public GLib.HashTable<string, Value?> encode()
	{
		GLib.HashTable<string, Value?> obj = new GLib.HashTable<string, Value?>(GLib.str_hash, GLib.str_equal);

		obj["num_h"]                      = cells.x;
		obj["num_v"]                      = cells.y;
		obj["cell_w"]                     = cell.x;
		obj["cell_h"]                     = cell.y;
		obj["offset_x"]                   = offset.x;
		obj["offset_y"]                   = offset.y;
		obj["spacing_x"]                  = spacing.x;
		obj["spacing_y"]                  = spacing.y;
		obj["layer"]                      = layer;
		obj["depth"]                      = depth;
		obj["pivot"]                      = pivot;
		obj["collision_enabled"]          = collision_enabled;
		obj["collision_x"]                = collision_xy.x;
		obj["collision_y"]                = collision_xy.y;
		obj["collision_w"]                = collision_wh.x;
		obj["collision_h"]                = collision_wh.y;
		obj["circle_collision_center_x"]  = circle_collision_center.x;
		obj["circle_collision_center_y"]  = circle_collision_center.y;
		obj["circle_collision_radius"]    = circle_collision_radius;
		obj["capsule_collision_center_x"] = capsule_collision_center.x;
		obj["capsule_collision_center_y"] = capsule_collision_center.y;
		obj["capsule_collision_radius"]   = capsule_collision_radius;
		obj["capsule_collision_height"]   = capsule_collision_height;
		obj["shape_active_name"]          = shape_active_name;
		obj["actor_class"]                = actor_class;
		obj["lock_rotation_z"]            = lock_rotation_z;
		obj["mass"]                       = mass;

		return obj;
	}
}

Vector2 sprite_cell_xy(int r, int c, int offset_x, int offset_y, int cell_w, int cell_h, int spacing_x, int spacing_y)
{
	int x0 = offset_x + c*cell_w + c*spacing_x;
	int y0 = offset_y + r*cell_h + r*spacing_y;
	return Vector2(x0, y0);
}

Vector2 sprite_cell_pivot_xy(int cell_w, int cell_h, int pivot)
{
	int pivot_x = 0;
	int pivot_y = 0;

	switch (pivot) {
	case Pivot.TOP_LEFT:
		pivot_x = 0;
		pivot_y = 0;
		break;

	case Pivot.TOP_CENTER:
		pivot_x = cell_w / 2;
		pivot_y = 0;
		break;

	case Pivot.TOP_RIGHT:
		pivot_x = cell_w;
		pivot_y = 0;
		break;

	case Pivot.BOTTOM_LEFT:
		pivot_x = 0;
		pivot_y = cell_h;
		break;

	case Pivot.BOTTOM_CENTER:
		pivot_x = cell_w / 2;
		pivot_y = cell_h;
		break;

	case Pivot.BOTTOM_RIGHT:
		pivot_x = cell_w;
		pivot_y = cell_h;
		break;

	case Pivot.LEFT:
		pivot_x = 0;
		pivot_y = cell_h / 2;
		break;

	case Pivot.CENTER:
		pivot_x = cell_w / 2;
		pivot_y = cell_h / 2;
		break;

	case Pivot.RIGHT:
		pivot_x = cell_w;
		pivot_y = cell_h / 2;
		break;

	default:
		assert(false);
		break;
	}

	return Vector2(pivot_x, pivot_y);
}

void sprite_cell_from_index(out int r, out int c, int num_cols, int index)
{
	r = (int)(index / num_cols);
	c = index - r * num_cols;
}

public class SpriteImportDialog : Gtk.Window
{
	public Project _project;
	public string _destination_dir;
	public GLib.SList<string> _filenames;
	public unowned Import _import_result;

	public SpriteImportOptions _options;

	public Gdk.Pixbuf _pixbuf;

	public InputResourceBasename _unit_name;
	public Gtk.Label resolution;
	public InputVector2 cells;
	public Gtk.CheckButton cell_wh_auto;
	public InputVector2 cell;
	public InputVector2 offset;
	public InputVector2 spacing;
	public Gtk.ComboBoxText pivot;
	public InputDouble layer;
	public InputDouble depth;

	public Gtk.CheckButton collision_enabled;
	public Gtk.CheckButton mirror_cell;
	public string shape_active_name;
	public Gtk.StackSwitcher shape_switcher;
	public Gtk.Stack shape;

	public InputVector2 circle_collision_center;
	public InputDouble circle_collision_radius;

	public InputVector2 capsule_collision_center;
	public InputDouble capsule_collision_height;
	public InputDouble capsule_collision_radius;

	public InputVector2 collision_xy;
	public InputVector2 collision_wh;
	public InputEnum actor_class;
	public InputDouble mass;
	public Gtk.CheckButton lock_rotation_z;

	public Gtk.Button _previous_frame;
	public Gtk.Button _next_frame;
	public InputDouble _current_frame;
	public Gtk.Box _frame_selector_box;
	public Gtk.Overlay _preview_overlay;
	public PixbufView _slices;
	public PixbufView _preview;
	public Gtk.ScrolledWindow _scrolled_window;

	public Gtk.Notebook _notebook;

	public Gtk.Box _box;
	public Gtk.Button _import;
	public Gtk.Button _cancel;
	public Gtk.HeaderBar _header_bar;

	public SpriteImportDialog(Database database
		, string destination_dir
		, GLib.SList<string> filenames
		, Import import_result
		, owned SpriteImportOptions options
		, Gdk.Pixbuf pixbuf
		)
	{
		this.set_icon_name(CROWN_EDITOR_ICON_NAME);

		_project = database._project;
		_destination_dir = destination_dir;
		_filenames = new GLib.SList<string>();
		foreach (var f in filenames)
			_filenames.append(f);
		_import_result = import_result;
		_options = (owned)options;
		_pixbuf = pixbuf;

		_unit_name = new InputResourceBasename(_options.unit_name);
		_unit_name.sensitive = _filenames.length() == 1;

		resolution = new Gtk.Label(_pixbuf.width.to_string() + " × " + _pixbuf.height.to_string());
		resolution.halign = Gtk.Align.START;

		cells = new InputVector2(_options.cells, Vector2(1.0, 1.0), Vector2(256.0, 256.0));
		cell_wh_auto = new Gtk.CheckButton();
		cell_wh_auto.active = true;
		cell = new InputVector2(_options.cell, Vector2(1.0, 1.0), Vector2(double.MAX, double.MAX));
		cell.sensitive = !cell_wh_auto.active;
		offset = new InputVector2(_options.offset, Vector2(0.0, 0.0), Vector2(double.MAX, double.MAX));
		spacing = new InputVector2(_options.spacing, Vector2(0.0, 0.0), Vector2(double.MAX, double.MAX));

		collision_enabled = new Gtk.CheckButton();
		collision_enabled.active = _options.collision_enabled;
		collision_enabled.toggled.connect(() => {
				_preview.queue_draw();
			});
		mirror_cell = new Gtk.CheckButton();
		mirror_cell.active = true;
		collision_xy = new InputVector2(_options.collision_xy, Vector2(-double.MAX, -double.MAX), Vector2(double.MAX, double.MAX));
		collision_wh = new InputVector2(_options.collision_wh, Vector2(-double.MAX, -double.MAX), Vector2(double.MAX, double.MAX));
		actor_class = new InputEnum();
		actor_class.append("static", "static");
		actor_class.append("dynamic", "dynamic");
		actor_class.append("keyframed", "keyframed");
		actor_class.append("trigger", "trigger");
		actor_class.value = _options.actor_class;
		lock_rotation_z = new Gtk.CheckButton();
		lock_rotation_z.active = _options.lock_rotation_z;
		mass = new InputDouble(_options.mass, 0.0, double.MAX);

		circle_collision_center = new InputVector2(_options.circle_collision_center, Vector2(-double.MAX, -double.MAX), Vector2(double.MAX, double.MAX));
		circle_collision_radius = new InputDouble(_options.circle_collision_radius, 0.5, double.MAX);

		capsule_collision_center = new InputVector2(_options.capsule_collision_center, Vector2(-double.MAX, -double.MAX), Vector2(double.MAX, double.MAX));
		capsule_collision_radius = new InputDouble(_options.capsule_collision_radius, 0.5, double.MAX);
		capsule_collision_height = new InputDouble(_options.capsule_collision_height, 2.0*capsule_collision_radius.value, double.MAX);

		cells.value_changed.connect(() => {
				if (cell_wh_auto.active)
					cell.value = Vector2(_pixbuf.width / cells.value.x, _pixbuf.height / cells.value.y);

				calc_collider_shape();
				_current_frame.set_max(cells.value.x * cells.value.y - 1);

				_slices.queue_draw();
				set_preview_frame();
				_preview.queue_draw();
			});

		cell_wh_auto.toggled.connect(() => {
				cell.sensitive = !cell_wh_auto.active;
				cell.value = Vector2(_pixbuf.width / cells.value.x, _pixbuf.height / cells.value.y);
				_slices.queue_draw();
				_preview.queue_draw();
			});

		cell.value_changed.connect(() => {
				calc_collider_shape();
				_slices.queue_draw();
				set_preview_frame();
				_preview.queue_draw();
			});

		offset.value_changed.connect(() => {
				_slices.queue_draw();
				set_preview_frame();
				_preview.queue_draw();
			});

		spacing.value_changed.connect(() => {
				_slices.queue_draw();
				set_preview_frame();
				_preview.queue_draw();
			});

		collision_enabled.toggled.connect(() => {
				collision_xy.sensitive = !collision_xy.sensitive;
				collision_wh.sensitive = !collision_wh.sensitive;
				shape_switcher.sensitive = !shape_switcher.sensitive;
				mirror_cell.sensitive = !mirror_cell.sensitive;
				circle_collision_center.sensitive = !circle_collision_center.sensitive;
				circle_collision_radius.sensitive = !circle_collision_radius.sensitive;
				capsule_collision_center.sensitive = !capsule_collision_center.sensitive;
				capsule_collision_radius.sensitive = !capsule_collision_radius.sensitive;
				capsule_collision_height.sensitive = !capsule_collision_height.sensitive;
				actor_class.sensitive = !actor_class.sensitive;
				mass.sensitive = !mass.sensitive;
				lock_rotation_z.sensitive = !lock_rotation_z.sensitive;
			});

		collision_xy.value_changed.connect(() => {
				_preview.queue_draw();
			});

		collision_wh.value_changed.connect(() => {
				_preview.queue_draw();
			});

		circle_collision_center.value_changed.connect(() => {
				_preview.queue_draw();
			});

		circle_collision_radius.value_changed.connect(() => {
				_preview.queue_draw();
			});

		capsule_collision_center.value_changed.connect(() => {
				_preview.queue_draw();
			});

		capsule_collision_radius.value_changed.connect(() => {
				capsule_collision_height.set_min(2.0 * capsule_collision_radius.value);
				_preview.queue_draw();
			});

		capsule_collision_height.value_changed.connect(() => {
				_preview.queue_draw();
			});

		pivot = new Gtk.ComboBoxText();
		pivot.append_text("Top left");      // TOP_LEFT
		pivot.append_text("Top center");    // TOP_CENTER
		pivot.append_text("Top right");     // TOP_RIGHT
		pivot.append_text("Left");          // LEFT
		pivot.append_text("Center");        // CENTER
		pivot.append_text("Right");         // RIGHT
		pivot.append_text("Bottom left");   // BOTTOM_LEFT
		pivot.append_text("Bottom center"); // BOTTOM_CENTER
		pivot.append_text("Bottom right");  // BOTTOM_RIGHT
		pivot.active = _options.pivot;

		pivot.changed.connect(() => {
				_slices.queue_draw();
				_preview.queue_draw();
			});

		layer = new InputDouble(_options.layer, 0.0, 7.0);
		depth = new InputDouble(_options.depth, 0.0, 9999.0);

		PropertyGridSet sprite_set = new PropertyGridSet();

		// Slices.
		PropertyGrid cv;
		cv = new PropertyGrid();
		cv.add_row(_("Name"), _unit_name, _("Name of the imported unit."));
		sprite_set.add_property_grid(cv, _("Unit"));

		cv = new PropertyGrid();
		cv.add_row(_("Resolution"), resolution, _("Resolution of the source image."));
		cv.add_row(_("Cells"), cells, _("Split the image into X columns and Y rows."));
		cv.add_row(_("Auto Size"), cell_wh_auto, _("Compute the cell size automatically."));
		cv.add_row(_("Cell"), cell, _("Size of each cell."));
		cv.add_row(_("Offset"), offset, _("Starting offset of the cells."));
		cv.add_row(_("Spacing"), spacing, _("Spacing between the cells."));
		cv.add_row(_("Pivot"), pivot, _("Origin of the sprite."));
		cv.add_row(_("Collision"), collision_enabled, _("Enable collision detection."));
		sprite_set.add_property_grid(cv, _("Image"));

		// Sprite Renderer.
		cv = new PropertyGrid();
		cv.add_row(_("Layer"), layer, _("Sorting layer. Higher values makes the sprite appear in front."));
		cv.add_row(_("Depth"), depth, _("Higher values make the sprite apper in front of other sprites in the same layer."));
		sprite_set.add_property_grid(cv, _("Sprite Renderer"));

		// Collider.
		shape = new Gtk.Stack();
		shape.sensitive = false;
		shape.vhomogeneous = false;
		cv = new PropertyGrid();
		cv.add_row(_("Origin"), collision_xy);
		cv.add_row(_("Size"), collision_wh);
		shape.add_titled(cv, "square_collider", _("Square"));

		cv = new PropertyGrid();
		cv.add_row(_("Origin"), circle_collision_center);
		cv.add_row(_("Radius"), circle_collision_radius);
		shape.add_titled(cv, "circle_collider", _("Circle"));

		cv = new PropertyGrid();
		cv.add_row(_("Origin"), capsule_collision_center);
		cv.add_row(_("Radius"), capsule_collision_radius);
		cv.add_row(_("Height"), capsule_collision_height);
		shape.add_titled(cv, "capsule_collider", _("Capsule"));

		shape_switcher = new Gtk.StackSwitcher();
		shape_switcher.set_stack(shape);

		cv = new PropertyGrid();
		cv.row_homogeneous = false;
		cv.add_row(_("Shape Type"), shape_switcher, _("Shape to use as collider."));
		cv.add_row(_("Mirror Cell"), mirror_cell, _("Compute the shape size based on the cell size."));
		cv.add_row(_("Shape Data"), shape, _("Set the shape size manually."));
		sprite_set.add_property_grid(cv, _("Collider"));

		mirror_cell.toggled.connect(() => {
				shape.sensitive = !shape.sensitive;
				calc_collider_shape();
				_slices.queue_draw();
				_preview.queue_draw();
			});

		// Actor.
		cv = new PropertyGrid();
		cv.add_row(_("Class"), actor_class, _("Actor class."));
		cv.add_row(_("Mass"), mass, _("Actor physical mass."));
		cv.add_row(_("Lock Rotation"), lock_rotation_z, _("Prevent the actor from rotating around the Z axis."));
		sprite_set.add_property_grid(cv, _("Actor"));

#if CROWN_GTK3
		_previous_frame = new Gtk.Button.from_icon_name("go-previous-symbolic", Gtk.IconSize.LARGE_TOOLBAR);
#else
		_previous_frame = new Gtk.Button.from_icon_name("go-previous-symbolic");
#endif
		_previous_frame.clicked.connect(() => {
				_current_frame.value -= 1;
				set_preview_frame();
				_preview.queue_draw();
			});
#if CROWN_GTK3
		_next_frame = new Gtk.Button.from_icon_name("go-next-symbolic", Gtk.IconSize.LARGE_TOOLBAR);
#else
		_next_frame = new Gtk.Button.from_icon_name("go-next-symbolic");
#endif
		_next_frame.clicked.connect(() => {
				_current_frame.value += 1;
				set_preview_frame();
				_preview.queue_draw();
			});
		_current_frame = new InputDouble(0.0, 0.0, cells.value.x * cells.value.y - 1);
		_current_frame.value_changed.connect(() => {
				set_preview_frame();
				_preview.queue_draw();
			});
		_frame_selector_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
		_frame_selector_box.homogeneous = true;
		_frame_selector_box.halign = Gtk.Align.CENTER;
		_frame_selector_box.valign = Gtk.Align.END;
		_frame_selector_box.margin_bottom = 24;
#if CROWN_GTK3
		_frame_selector_box.pack_start(_previous_frame);
		_frame_selector_box.pack_start(_current_frame);
		_frame_selector_box.pack_end(_next_frame);
#else
		_frame_selector_box.append(_previous_frame);
		_frame_selector_box.append(_current_frame);
		_frame_selector_box.append(_next_frame);
#endif

		_slices = new PixbufView();
		_slices.set_size_request(_pixbuf.width, _pixbuf.height);
		_slices.set_pixbuf(_pixbuf);

#if CROWN_GTK3
		_slices.draw.connect(on_slices_draw);
#else
		_slices.set_draw_func(on_slices_draw);
#endif

		_preview = new PixbufView();
		_preview._zoom = 4.0;
		_preview.set_size_request(128, 128);
		set_preview_frame();

#if CROWN_GTK3
		_preview.draw.connect(on_preview_draw);
#else
		_preview.set_draw_func(on_preview_draw);
#endif

		shape.notify["visible-child"].connect(() => {
				calc_collider_shape();
				_preview.queue_draw();
			});

		_preview_overlay = new Gtk.Overlay();
#if CROWN_GTK3
		_preview_overlay.add(_preview);
#else
		_preview_overlay.set_child(_preview);
#endif
		_preview_overlay.add_overlay(_frame_selector_box);

#if CROWN_GTK3
		_scrolled_window = new Gtk.ScrolledWindow(null, null);
#else
		_scrolled_window = new Gtk.ScrolledWindow();
#endif
		_scrolled_window.min_content_width = 640;
		_scrolled_window.min_content_height = 640;
#if CROWN_GTK3
		_scrolled_window.add(_slices);
#else
		_scrolled_window.set_child(_slices);
#endif

		_notebook = new Gtk.Notebook();
		_notebook.append_page(_preview_overlay, new Gtk.Label(_("Preview")));
		_notebook.append_page(_scrolled_window, new Gtk.Label(_("Slices")));
		_notebook.show_border = false;

		Gtk.Paned pane;
		pane = new Gtk.Paned(Gtk.Orientation.HORIZONTAL);
#if CROWN_GTK3
		pane.pack1(_notebook, false, false);
		pane.pack2(sprite_set, true, false);
#else
		pane.set_start_child(_notebook);
		pane.set_end_child(sprite_set);
#endif

		_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
#if CROWN_GTK3
		_box.pack_start(pane, false, false);
#else
		_box.append(pane);
#endif

		_cancel = new Gtk.Button.with_label(_("Cancel"));
		_cancel.clicked.connect(() => {
				close();
			});
		_import = new Gtk.Button.with_label(_("Import"));
#if CROWN_GTK3
		_import.get_style_context().add_class("suggested-action");
#else
		_import.add_css_class("suggested-action");
#endif
		_import.clicked.connect(on_import);

		_header_bar = new Gtk.HeaderBar();
#if CROWN_GTK3
		_header_bar.title = _("Import Sprite...");
		_header_bar.show_close_button = true;
#else
		_header_bar.show_title_buttons = true;
#endif
		_header_bar.pack_start(_cancel);
		_header_bar.pack_end(_import);
		this.title = _("Import Sprite...");
		this.set_titlebar(_header_bar);
		this.set_default_size(1149, 681);
#if CROWN_GTK3
		this.add(_box);
		this.map_event.connect(on_map_event);
#else
		this.set_child(_box);
#endif

		if (_options.options_loaded) {
			_unit_name.value              = _options.unit_name;
			cells.value                    = _options.cells;
			cell.value                     = _options.cell;
			offset.value                   = _options.offset;
			spacing.value                  = _options.spacing;
			layer.value                    = _options.layer;
			depth.value                    = _options.depth;
			pivot.active                   = _options.pivot;
			collision_enabled.active       = _options.collision_enabled;
			collision_xy.value             = _options.collision_xy;
			collision_wh.value             = _options.collision_wh;
			circle_collision_center.value  = _options.circle_collision_center;
			circle_collision_radius.value  = _options.circle_collision_radius;
			capsule_collision_center.value = _options.capsule_collision_center;
			capsule_collision_radius.value = _options.capsule_collision_radius;
			capsule_collision_height.value = _options.capsule_collision_height;
			shape.visible_child_name       = _options.shape_active_name;
			actor_class.value              = _options.actor_class;
			lock_rotation_z.active         = _options.lock_rotation_z;
			mass.value                     = _options.mass;

			_current_frame.set_max(cells.value.x * cells.value.y - 1);
			set_preview_frame();
			_slices.queue_draw();
			_preview.queue_draw();
		}
	}

#if CROWN_GTK3
	public bool on_map_event(Gdk.EventAny ev)
	{
		_unit_name.grab_focus();
		return Gdk.EVENT_PROPAGATE;
	}
#endif

	public void draw_slices(Cairo.Context cr)
	{
		int allocated_width = _preview.get_allocated_width();
		int allocated_height = _preview.get_allocated_height();
		double original_line_width = cr.get_line_width();

		cr.translate(allocated_width * 0.5, allocated_height * 0.5);
		cr.scale(_slices._zoom, _slices._zoom);
		cr.set_line_width(original_line_width / _slices._zoom);
		cr.translate(-_pixbuf.width * 0.5, -_pixbuf.height * 0.5);

		int num_v = (int)cells.value.y;
		int num_h = (int)cells.value.x;

		for (int h = 0; h < num_v; ++h) {
			for (int w = 0; w < num_h; ++w) {
				Vector2 sc = sprite_cell_xy(h
					, w
					, (int)offset.value.x
					, (int)offset.value.y
					, (int)cell.value.x
					, (int)cell.value.y
					, (int)spacing.value.x
					, (int)spacing.value.y
					);

				int x0 = (int)sc.x;
				int y0 = (int)sc.y;
				int x1 = x0 + (int)cell.value.x;
				int y1 = y0;
				int x2 = x1;
				int y2 = y0 + (int)cell.value.y;
				int x3 = x0;
				int y3 = y2;
				// https://www.cairographics.org/FAQ/#sharp_lines
				cr.move_to((double)x0,       (double)y0 + 0.5);
				cr.line_to((double)x1,       (double)y1 + 0.5);
				cr.move_to((double)x1 + 0.5, (double)y1);
				cr.line_to((double)x2 + 0.5, (double)y2);
				cr.move_to((double)x2,       (double)y2 + 0.5);
				cr.line_to((double)x3,       (double)y3 + 0.5);
				cr.move_to((double)x3 + 0.5, (double)y3);
				cr.line_to((double)x0 + 0.5, (double)y0);

				cr.set_source_rgba(0.9, 0.1, 0.1, 0.9);
				cr.stroke();
			}
		}
	}

#if CROWN_GTK3
	public bool on_slices_draw(Cairo.Context cr)
	{
		draw_slices(cr);
		return Gdk.EVENT_STOP;
	}
#endif

#if !CROWN_GTK3
	public void on_slices_draw(Gtk.DrawingArea area, Cairo.Context cr, int width, int height)
	{
		draw_slices(cr);
	}
#endif

	public void draw_preview(Cairo.Context cr)
	{
		int allocated_width = _preview.get_allocated_width();
		int allocated_height = _preview.get_allocated_height();
		double original_line_width = cr.get_line_width();

		cr.translate(allocated_width * 0.5, allocated_height * 0.5);
		cr.scale(_preview._zoom, _preview._zoom);
		cr.set_line_width(original_line_width / _preview._zoom);
		cr.translate(-cell.value.x * 0.5, -cell.value.y * 0.5);

		// Draw collider.
		if (collision_enabled.active) {
			if (shape.visible_child_name == "square_collider") {
				cr.rectangle(collision_xy.value.x, collision_xy.value.y, collision_wh.value.x, collision_wh.value.y);
				cr.set_source_rgba(collider_color.red, collider_color.green, collider_color.blue, collider_color.alpha);
				cr.stroke();
			} else if (shape.visible_child_name == "circle_collider") {
				cr.arc(circle_collision_center.value.x, circle_collision_center.value.y, circle_collision_radius.value, 0, 2*Math.PI);
				cr.set_source_rgba(collider_color.red, collider_color.green, collider_color.blue, collider_color.alpha);
				cr.stroke();
			} else if (shape.visible_child_name == "capsule_collider") {
				double x = capsule_collision_center.value.x;
				double y = capsule_collision_center.value.y;
				double radius = capsule_collision_radius.value;
				double height = capsule_collision_height.value - 2*radius;
				cr.arc(x - height/2, y, radius, Math.PI/2, 3*Math.PI/2);
				cr.rectangle(x - height/2, y - radius, height, 2*radius);
				cr.arc(x + height/2, y, radius, 3*Math.PI/2, Math.PI/2);
				cr.set_source_rgba(collider_color.red, collider_color.green, collider_color.blue, collider_color.alpha);
				cr.stroke();
			}
		}

		// Draw pivot.
		// Pivot is relative to the top-left corner of the cell.
		Vector2 pivot = sprite_cell_pivot_xy((int)cell.value.x
			, (int)cell.value.y
			, (int)pivot.active
			);
		cr.arc(pivot.x, pivot.y, 5.0, 0, 2*Math.PI);
		cr.set_source_rgba(0.1, 0.1, 0.9, 0.6);
		cr.fill();
	}

#if CROWN_GTK3
	public bool on_preview_draw(Cairo.Context cr)
	{
		draw_preview(cr);
		return Gdk.EVENT_STOP;
	}
#endif

#if !CROWN_GTK3
	public void on_preview_draw(Gtk.DrawingArea area, Cairo.Context cr, int width, int height)
	{
		draw_preview(cr);
	}
#endif

	public void set_preview_frame()
	{
		assert(cells != null);
		assert(_current_frame != null);
		assert(offset != null);
		assert(cell != null);
		assert(spacing != null);

		int r, c;
		sprite_cell_from_index(out r, out c, (int)cells.value.x, (int)_current_frame.value);

		Vector2 sc = sprite_cell_xy(r
			, c
			, (int)offset.value.x
			, (int)offset.value.y
			, (int)cell.value.x
			, (int)cell.value.y
			, (int)spacing.value.x
			, (int)spacing.value.y
			);

		Gdk.Pixbuf frame_pixbuf = new Gdk.Pixbuf.subpixbuf(_pixbuf
			, (int)sc.x
			, (int)sc.y
			, (int)cell.value.x
			, (int)cell.value.y
			);

		_preview.set_pixbuf(frame_pixbuf);
	}

	public void calc_collider_shape()
	{
		if (!mirror_cell.active)
			return;

		if (shape.visible_child_name == "square_collider") {
			collision_xy.value = Vector2(0, 0);
			collision_wh.value = cell.value;
		} else if (shape.visible_child_name == "circle_collider") {
			circle_collision_center.value = Vector2(cell.value.x * 0.5, cell.value.y * 0.5);
			circle_collision_radius.value = double.min(cell.value.x * 0.5, cell.value.y * 0.5);
		} else if (shape.visible_child_name == "capsule_collider") {
			capsule_collision_center.value = Vector2(cell.value.x * 0.5, cell.value.y * 0.5);
			capsule_collision_radius.value = double.min(cell.value.x * 0.5, cell.value.y * 0.5);
			capsule_collision_height.value = cell.value.y;
		}
	}

	public void read_options()
	{
		_options.unit_name                = _unit_name.value;
		_options.cells                    = cells.value;
		_options.cell                     = cell.value;
		_options.offset                   = offset.value;
		_options.spacing                  = spacing.value;
		_options.layer                    = layer.value;
		_options.depth                    = depth.value;
		_options.pivot                    = pivot.active;
		_options.collision_enabled        = collision_enabled.active;
		_options.collision_xy             = collision_xy.value;
		_options.collision_wh             = collision_wh.value;
		_options.circle_collision_center  = circle_collision_center.value;
		_options.circle_collision_radius  = circle_collision_radius.value;
		_options.capsule_collision_center = capsule_collision_center.value;
		_options.capsule_collision_radius = capsule_collision_radius.value;
		_options.capsule_collision_height = capsule_collision_height.value;
		_options.shape_active_name        = shape.visible_child_name;
		_options.actor_class              = actor_class.value;
		_options.lock_rotation_z          = lock_rotation_z.active;
		_options.mass                     = mass.value;
	}

	public void on_import()
	{
		read_options();
		SpriteResource.import_with_options(_import_result, _options, _project, _destination_dir, _filenames);
		close();
	}
}

public class SpriteResource
{
	public static string resource_basename(SpriteImportOptions options, GLib.SList<string> filenames, string filename)
	{
		GLib.File file_src = File.new_for_path(filename);
		if (filenames.length() == 1) {
			string? image_type = ResourceId.type(filename);
			return image_type == null
				? options.unit_name
				: options.unit_name + "." + image_type
				;
		} else {
			return file_src.get_basename();
		}
	}

	public static string? primary_resource_path(SpriteImportOptions options, Project project, string destination_dir, GLib.SList<string> filenames, ImportResult result)
	{
		if (result != ImportResult.SUCCESS || filenames.length() == 0)
			return null;

		string resource_basename = SpriteResource.resource_basename(options, filenames, filenames.nth_data(0));
		GLib.File file_dst       = File.new_for_path(Path.build_filename(destination_dir, resource_basename));
		string resource_filename = project.resource_filename(file_dst.get_path());
		string resource_path     = ResourceId.normalize(resource_filename);
		string resource_name     = ResourceId.name(resource_path);
		return ResourceId.path(OBJECT_TYPE_UNIT, resource_name);
	}

	public static void import_with_options(Import import_result
		, SpriteImportOptions options
		, Project project
		, string destination_dir
		, GLib.SList<string> filenames
		)
	{
		ImportResult result = SpriteResource.do_import(options, project, destination_dir, filenames);
		import_result(result, SpriteResource.primary_resource_path(options, project, destination_dir, filenames, result));
	}

	public static ImportResult do_import(SpriteImportOptions options, Project project, string destination_dir, GLib.SList<string> filenames)
	{
		Gdk.Pixbuf pixbuf;
		try {
			pixbuf = new Gdk.Pixbuf.from_file(filenames.nth_data(0));
		} catch (GLib.Error e) {
			loge(e.message);
			return ImportResult.ERROR;
		}

		int width     = pixbuf.width;
		int height    = pixbuf.height;
		int num_h     = (int)options.cells.x;
		int num_v     = (int)options.cells.y;
		int num_frames = num_h * num_v;
		int cell_w    = (int)options.cell.x;
		int cell_h    = (int)options.cell.y;
		int offset_x  = (int)options.offset.x;
		int offset_y  = (int)options.offset.y;
		int spacing_x = (int)options.spacing.x;
		int spacing_y = (int)options.spacing.y;
		double layer  = options.layer;
		double depth  = options.depth;

		Vector2 pivot_xy = sprite_cell_pivot_xy(cell_w, cell_h, options.pivot);

		bool collision_enabled         = options.collision_enabled;
		bool has_animation             = num_frames > 1;
		string shape_active_name       = options.shape_active_name;
		int circle_collision_center_x  = (int)options.circle_collision_center.x;
		int circle_collision_center_y  = (int)options.circle_collision_center.y;
		int circle_collision_radius    = (int)options.circle_collision_radius;
		int capsule_collision_center_x = (int)options.capsule_collision_center.x;
		int capsule_collision_center_y = (int)options.capsule_collision_center.y;
		int capsule_collision_radius   = (int)options.capsule_collision_radius;
		int capsule_collision_height   = (int)options.capsule_collision_height;
		int collision_x                = (int)options.collision_xy.x;
		int collision_y                = (int)options.collision_xy.y;
		int collision_w                = (int)options.collision_wh.x;
		int collision_h                = (int)options.collision_wh.y;
		string actor_class             = options.actor_class;
		bool lock_rotation_z           = options.lock_rotation_z;
		double mass                    = options.mass;

		foreach (unowned string filename_i in filenames) {
			GLib.File file_src = File.new_for_path(filename_i);
			string resource_basename = SpriteResource.resource_basename(options, filenames, filename_i);

			GLib.File file_dst       = File.new_for_path(Path.build_filename(destination_dir, resource_basename));
			string resource_filename = project.resource_filename(file_dst.get_path());
			string resource_path     = ResourceId.normalize(resource_filename);
			string resource_name     = ResourceId.name(resource_path);

			try {
				SJSON.save(options.encode(), project.absolute_path(resource_name) + ".importer_settings");
			} catch (JsonWriteError e) {
				loge(e.message);
				return ImportResult.ERROR;
			}

			Database db = new Database(project);
			create_object_types(db);

			MaterialResource material_resource = MaterialResource.sprite(db, Guid.new_guid(), resource_name);
			if (material_resource.save(project, resource_name) != 0)
				return ImportResult.ERROR;

			try {
				file_src.copy(file_dst, FileCopyFlags.OVERWRITE);
			} catch (Error e) {
				loge(e.message);
				return ImportResult.ERROR;
			}

			var texture_resource = TextureResource.sprite(db, Guid.new_guid(), resource_path);
			if (texture_resource.save(project, resource_name) != 0)
				return ImportResult.ERROR;

			db.reset();

			// Generate .sprite.
			Guid sprite_id = Guid.new_guid();
			db.create(sprite_id, STRING_ID_64(OBJECT_TYPE_SPRITE, 0x8d5871f9ebdb651c));
			db.set_double(sprite_id, db.property_index(sprite_id, STRING_ID_64("width", 0x12926f04f655d5d9)), width);
			db.set_double(sprite_id, db.property_index(sprite_id, STRING_ID_64("height", 0xef1c29a0b6d24e92)), height);

			double frame_index = 0.0;

			for (int r = 0; r < num_v; ++r) {
				for (int c = 0; c < num_h; ++c) {
					Vector2 cell_xy = sprite_cell_xy(r
						, c
						, offset_x
						, offset_y
						, cell_w
						, cell_h
						, spacing_x
						, spacing_y
						);

					// Pivot is relative to the top-left corner of the cell
					int x = (int)cell_xy.x;
					int y = (int)cell_xy.y;

					Guid frame_id = Guid.new_guid();
					db.create(frame_id, STRING_ID_64(OBJECT_TYPE_SPRITE_FRAME, 0x1fb42b4c64dd9c48));
					db.set_string    (frame_id, db.property_index(frame_id, STRING_ID_64("name", 0xd4c943cba60c270b)), "sprite_%d".printf(c + num_h*r));
					db.set_quaternion(frame_id, db.property_index(frame_id, STRING_ID_64("region", 0xa7b0fe012225301a)), Quaternion(x, y, cell_w, cell_h));
					db.set_vector3   (frame_id, db.property_index(frame_id, STRING_ID_64("pivot", 0x8144a2c268aedd32)), Vector3(x + pivot_xy.x, y + pivot_xy.y, 0.0));
					db.set_double    (frame_id, db.property_index(frame_id, STRING_ID_64("index", 0xb03b8bced9422c44)), frame_index);

					db.add_to_set(sprite_id, db.property_index(sprite_id, STRING_ID_64("frames", 0xbb0b674305a539e7)), frame_id);

					frame_index++;
				}
			}

			if (db.save(project.absolute_path(resource_name) + ".sprite", sprite_id) != 0)
				return ImportResult.ERROR;

			if (has_animation) {
				SpriteAnimation sa = SpriteAnimation(db, Guid.new_guid());
				for (int frame = 0; frame < num_frames; ++frame) {
					AnimationFrame af = AnimationFrame(db
						, Guid.new_guid()
						, frame
						, frame
						);
					sa.add_frame(af);
				}

				// Create 'animations' folder.
				string directory_name = "animations";
				string animations_path = destination_dir;
				{
					GLib.File animations_file = File.new_for_path(Path.build_filename(destination_dir, directory_name));
					try {
						animations_file.make_directory();
					} catch (GLib.IOError.EXISTS e) {
						// Ignore.
					} catch (GLib.Error e) {
						loge(e.message);
						return ImportResult.ERROR;
					}

					animations_path = animations_file.get_path();
				}

				// Generate .sprite_animation.
				string anim_basename = GLib.File.new_for_path(resource_name).get_basename();
				string anim_filename = Path.build_filename(animations_path, anim_basename + "_default" + "." + OBJECT_TYPE_SPRITE_ANIMATION);
				GLib.File anim_file  = GLib.File.new_for_path(anim_filename);
				string anim_path     = anim_file.get_path();

				string anim_resource_filename = project.resource_filename(anim_path);
				string anim_resource_path     = ResourceId.normalize(anim_resource_filename);
				string anim_resource_name     = ResourceId.name(anim_resource_path);

				if (sa.save(project, anim_resource_name) != 0)
					return ImportResult.ERROR;

				// Generate .state_machine.
				Guid state_machine_id = Guid.new_guid();
				StateMachineResource smr = StateMachineResource.sprite(db, state_machine_id, anim_resource_name);
				if (smr.save(project, resource_name) != 0)
					return ImportResult.ERROR;
			}

			db.reset();

			// Generate or modify existing .unit.
			Guid unit_id;
			if (db.add_from_resource_path(out unit_id, resource_name + ".unit") != 0) {
				unit_id = Guid.new_guid();
				db.create(unit_id, STRING_ID_64(OBJECT_TYPE_UNIT, 0xe0a48d0be9a7453f));
			}

			Unit unit = Unit(db, unit_id);

			// Create transform
			{
				Guid component_id;
				if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315))) {
					component_id = Guid.new_guid();
					db.create(component_id, STRING_ID_64(OBJECT_TYPE_TRANSFORM, 0x69e14b13ad9b5315));
					db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
				}

				unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.position", 0xbf17708e8bd2a30b)), VECTOR3_ZERO);
				unit.set_component_quaternion(component_id, unit._db.property_index(component_id, STRING_ID_64("data.rotation", 0x3c8974411eeaf63c)), QUATERNION_IDENTITY);
				unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.scale", 0x16021af8bd4fea50)), VECTOR3_ONE);
			}

			// Create sprite_renderer
			{
				Guid component_id;
				if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_SPRITE_RENDERER, 0x3d7229ea6a1c2a3b))) {
					component_id = Guid.new_guid();
					db.create(component_id, STRING_ID_64(OBJECT_TYPE_SPRITE_RENDERER, 0x3d7229ea6a1c2a3b));
					db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
				}

				unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.material", 0xf014ddbddc53c116)), resource_name);
				unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.sprite_resource", 0x223dd1c4e8beb8b0)), resource_name);
				unit.set_component_double(component_id, unit._db.property_index(component_id, STRING_ID_64("data.layer", 0x90a95ce10ee6d6ed)), layer);
				unit.set_component_double(component_id, unit._db.property_index(component_id, STRING_ID_64("data.depth", 0x0ccfd59731b887a6)), depth);
				unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.visible", 0xad0490cc1fffda48)), true);
			}

			if (has_animation) {
				// Create state_machine_component.
				Guid component_id;
				if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_ANIMATION_STATE_MACHINE, 0x0d694773e87992ac))) {
					component_id = Guid.new_guid();
					db.create(component_id, STRING_ID_64(OBJECT_TYPE_ANIMATION_STATE_MACHINE, 0x0d694773e87992ac));
					db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
				}

				unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.state_machine_resource", 0xd98f8b4d76314483)), resource_name);
			} else {
				Guid component_id;
				if (unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_ANIMATION_STATE_MACHINE, 0x0d694773e87992ac))
					&& unit.get_component_resource(component_id, unit._db.property_index(component_id, STRING_ID_64("data.state_machine_resource", 0xd98f8b4d76314483))) == resource_name
					) {
					unit.remove_component_type(STRING_ID_64(OBJECT_TYPE_ANIMATION_STATE_MACHINE, 0x0d694773e87992ac));
				}
			}

			if (collision_enabled) {
				// Create collider
				double PIXELS_PER_METER = 32.0;
				{
					Quaternion rotation = QUATERNION_IDENTITY;

					Guid component_id;
					if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e))) {
						component_id = Guid.new_guid();
						db.create(component_id, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e));
						db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
					}

					unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.source", 0xeb6e9c3c75dcfe5a)), "inline");
					if (shape_active_name == "square_collider") {
						double pos_x =  (collision_x + collision_w/2.0 - pivot_xy.x) / PIXELS_PER_METER;
						double pos_y = -(collision_y + collision_h/2.0 - pivot_xy.y) / PIXELS_PER_METER;
						Vector3 position = Vector3(pos_x, pos_y, 0);
						Vector3 half_extents = Vector3(collision_w/2/PIXELS_PER_METER, collision_h/2/PIXELS_PER_METER, 0.5/PIXELS_PER_METER);
						unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.position", 0x88957275bc90e7ca)), position);
						unit.set_component_quaternion(component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.rotation", 0xb69c28e242fd898a)), rotation);
						unit.set_component_string    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.shape", 0xd4ffa681b8480051)), "box");
						unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.half_extents", 0xa4df041618e7072c)), half_extents);
					} else if (shape_active_name == "circle_collider") {
						double pos_x =  (circle_collision_center_x - pivot_xy.x) / PIXELS_PER_METER;
						double pos_y = -(circle_collision_center_y - pivot_xy.y) / PIXELS_PER_METER;
						Vector3 position = Vector3(pos_x, pos_y, 0);
						double radius = circle_collision_radius / PIXELS_PER_METER;
						unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.position", 0x88957275bc90e7ca)), position);
						unit.set_component_quaternion(component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.rotation", 0xb69c28e242fd898a)), rotation);
						unit.set_component_string    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.shape", 0xd4ffa681b8480051)), "sphere");
						unit.set_component_double    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.radius", 0x09bb508b35944b45)), radius);
					} else if (shape_active_name == "capsule_collider") {
						double pos_x =  (capsule_collision_center_x - pivot_xy.x) / PIXELS_PER_METER;
						double pos_y = -(capsule_collision_center_y - pivot_xy.y) / PIXELS_PER_METER;
						Vector3 position = Vector3(pos_x, pos_y, 0);
						double radius = capsule_collision_radius / PIXELS_PER_METER;
						double capsule_height = (capsule_collision_height - 2*capsule_collision_radius) / PIXELS_PER_METER;
						unit.set_component_vector3   (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.position", 0x88957275bc90e7ca)), position);
						unit.set_component_quaternion(component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.rotation", 0xb69c28e242fd898a)), Quaternion.from_axis_angle(Vector3(0, 0, 1), (float)Math.PI/2));
						unit.set_component_string    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.shape", 0xd4ffa681b8480051)), "capsule");
						unit.set_component_double    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.radius", 0x09bb508b35944b45)), radius);
						unit.set_component_double    (component_id, unit._db.property_index(component_id, STRING_ID_64("data.collider_data.height", 0xb7ea14ce927d094d)), capsule_height);
					}
				}

				// Create actor
				{
					Guid component_id;
					if (!unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_ACTOR, 0xac2b738a374cf583))) {
						component_id = Guid.new_guid();
						db.create(component_id, STRING_ID_64(OBJECT_TYPE_ACTOR, 0xac2b738a374cf583));
						db.add_to_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
					}

					unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.class", 0xf5345d5fdfcd4f82)), actor_class);
					unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.collision_filter", 0x493f7c3cd3e78169)), "default");
					unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.lock_rotation_x", 0xc4a7365567bf0174)), true);
					unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.lock_rotation_z", 0x9e51a0520d9116fc)), true);
					unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.lock_rotation_z", 0x9e51a0520d9116fc)), lock_rotation_z);
					unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.lock_translation_x", 0x01671e300f8d626e)), false);
					unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.lock_translation_y", 0xeea13034d0944b60)), false);
					unit.set_component_bool  (component_id, unit._db.property_index(component_id, STRING_ID_64("data.lock_translation_z", 0x1fe23900ffad5178)), true);
					unit.set_component_double(component_id, unit._db.property_index(component_id, STRING_ID_64("data.mass", 0xb77cc8d9b93f1d8e)), mass);
					unit.set_component_string(component_id, unit._db.property_index(component_id, STRING_ID_64("data.material", 0xf014ddbddc53c116)), "default");
				}
			} else { /* if (collision_enabled) */
				// Destroy collider and actor if any
				Guid component_id;
				if (unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_COLLIDER, 0x9a9fe4362129d74e))) {
					db.remove_from_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
					db.destroy(component_id);
				}
				if (unit.has_component(out component_id, STRING_ID_64(OBJECT_TYPE_ACTOR, 0xac2b738a374cf583))) {
					db.remove_from_set(unit_id, db.property_index(unit_id, STRING_ID_64("components", 0xe71d1687374e5a54)), component_id);
					db.destroy(component_id);
				}
			}

			if (db.save(project.absolute_path(resource_name) + ".unit", unit_id) != 0)
				return ImportResult.ERROR;
		}

		return ImportResult.SUCCESS;
	}

	public static void import(Import import_result, Database database, string destination_dir, SList<string> filenames, Gtk.Window? parent_window)
	{
		if (filenames.length() == 0) {
			import_result(ImportResult.ERROR);
			return;
		}

		Project project = database._project;
		GLib.File file_src = File.new_for_path(filenames.nth_data(0));
		Gdk.Pixbuf pixbuf;
		try {
			pixbuf = new Gdk.Pixbuf.from_file(file_src.get_path());
		} catch (GLib.Error e) {
			loge(e.message);
			import_result(ImportResult.ERROR);
			return;
		}

		GLib.File file_dst       = File.new_for_path(Path.build_filename(destination_dir, file_src.get_basename()));
		string resource_filename = project.resource_filename(file_dst.get_path());
		string resource_path     = ResourceId.normalize(resource_filename);
		string resource_name     = ResourceId.name(resource_path);
		int last_slash = resource_name.last_index_of_char('/');
		string unit_name = last_slash == -1
			? resource_name
			: resource_name.substring(last_slash + 1, resource_name.length - last_slash - 1)
			;
		SpriteImportOptions options = new SpriteImportOptions(unit_name, pixbuf.width, pixbuf.height);
		string settings_path     = project.absolute_path(resource_name) + ".importer_settings";
		if (File.new_for_path(settings_path).query_exists()) {
			try {
				options.decode(SJSON.load_from_path(settings_path));
			} catch (JsonSyntaxError e) {
				// No-op.
			}
		}

		if (parent_window == null) {
			SpriteResource.import_with_options(import_result
				, options
				, project
				, destination_dir
				, filenames
				);
		} else {
			SpriteImportDialog dlg = new SpriteImportDialog(database, destination_dir, filenames, import_result, (owned)options, pixbuf);
			dlg.set_transient_for(parent_window);
			dlg.set_modal(true);
#if CROWN_GTK3
			dlg.show_all();
#else
			dlg.present();
#endif
		}
	}
}

} /* namespace Crown */
