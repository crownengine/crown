-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/game/camera"
require "core/game/virtual_joypad"

local scale_target
local scale_values
local scale_index
local scale_elapsed
local scale_frames
local scale_good_windows
local scale_skip_frames

GameBase = GameBase or {
	world       = nil, -- Default world
	camera_unit = nil, -- Default camera
	game        = nil, -- User Game
	game_level  = nil,
	screen_gui  = nil,
	show_help   = true,
	show_build  = false,
	show_fps    = false,
	touch_controls = nil,
	virtual_joypad = nil,

	_test_package = nil,
}

function GameBase.init()
	-- Create world.
	GameBase.world = Device.create_world()

	if GameBase.game and GameBase.game.init then
		GameBase.game.init()
	end

	-- Load test level if launched from Level Editor.
	if TEST then
		GameBase._test_package = Device.create_resource_package("_level_editor_test")
		ResourcePackage.load(GameBase._test_package)
		ResourcePackage.flush(GameBase._test_package)
		World.load_level(GameBase.world, "_level_editor_test")
	else
		if GameBase.game_level then
			World.load_level(GameBase.world, GameBase.game_level)
		end
	end

	-- Create default camera if it doesn't exist.
	GameBase.camera_unit = World.unit_by_name(GameBase.world, "camera")
	if GameBase.camera_unit == nil then
		GameBase.camera_unit = World.spawn_unit(GameBase.world, "core/units/camera")
		local scene_graph = World.scene_graph(GameBase.world)
		local camera_transform = SceneGraph.instance(scene_graph, GameBase.camera_unit)
		SceneGraph.set_local_position(scene_graph, camera_transform, Vector3(0, -15, 6.5))
	end

	if GameBase.game and GameBase.game.level_loaded then
		GameBase.game.level_loaded()
	end

	GameBase.screen_gui = World.create_screen_gui(GameBase.world)
	if GameBase.touch_controls and Touch then
		GameBase.virtual_joypad = VirtualJoypad(GameBase.touch_controls)
	end
	GameBase.init_adaptive_render_scale()
end

function GameBase.update(dt)
	if GameBase.virtual_joypad and GameBase.virtual_joypad:update() then
		GameBase.show_help = false
	end

	-- Update world
	World.update(GameBase.world, dt)

	if TEST then
		-- Stop the engine when the 'ESC' key is released.
		if Keyboard and Keyboard.released(Keyboard.button_id("escape")) then
			Device.quit()
		end
	end

	if GameBase.game and GameBase.game.update then
		GameBase.game.update(dt)
	end
end

function GameBase.render(dt)
	GameBase.update_adaptive_render_scale()

	if GameBase.game and GameBase.game.render then
		GameBase.game.render(dt)
	end

	if GameBase.show_build then
		GameBase.draw_build()
	end
	if GameBase.show_fps then
		GameBase.draw_fps(dt)
	end
	if GameBase.virtual_joypad then
		GameBase.virtual_joypad:draw(GameBase.screen_gui)
	end

	Device.render(GameBase.world, GameBase.camera_unit)
end

function GameBase.shutdown()
	if GameBase.game and GameBase.game.shutdown then
		GameBase.game.shutdown()
	end
	GameBase.virtual_joypad = nil
	scale_target = nil

	World.destroy_gui(GameBase.world, GameBase.screen_gui)
	Device.destroy_world(GameBase.world)

	if GameBase._test_package then
		Device.destroy_resource_package(GameBase._test_package)
	end
end

function GameBase.init_adaptive_render_scale()
	scale_target = nil
	local scales = GameBase.adaptive_render_scales
	if not scales or Window == nil then
		return
	end

	local target = Device.target_frame_rate()
	if target <= 0 then
		return
	end

	assert(type(scales) == "table" and #scales > 0, "render scales must be a non-empty table")
	local previous_scale = 0
	for i = 1, #scales do
		local scale = scales[i]
		assert(type(scale) == "number" and scale >= 0.25 and scale <= 1 and scale > previous_scale,
			"render scales must be strictly increasing numbers between 0.25 and 1")
		previous_scale = scale
	end

	scale_target = target
	scale_values = scales
	scale_index = #scale_values
	scale_elapsed, scale_frames = 0, 0
	scale_good_windows = 0
	scale_skip_frames = 2
	Device.set_render_scale(scale_values[scale_index])
end

function GameBase.update_adaptive_render_scale()
	if scale_target == nil then
		return
	end

	local dt = Device.frame_delta_time()
	if dt >= 2 then
		scale_elapsed, scale_frames = 0, 0
		scale_good_windows = 0
		scale_skip_frames = math.max(1, scale_skip_frames)
		return
	end
	-- Skip the scale reset and the interval after the first frame at the new scale.
	if scale_skip_frames > 0 then
		scale_skip_frames = scale_skip_frames - 1
		return
	end
	if dt <= 0 then
		return
	end

	scale_elapsed = scale_elapsed + dt
	scale_frames = scale_frames + 1
	if scale_elapsed < 1 then
		return
	end

	-- Allow one frame of timing variation.
	local on_target = scale_frames + 1 >= math.floor(scale_elapsed * scale_target + 0.5)
	scale_elapsed, scale_frames = 0, 0

	local next_index = scale_index
	if not on_target then
		scale_good_windows = 0
		next_index = math.max(scale_index - 1, 1)
	elseif scale_index < #scale_values then
		scale_good_windows = scale_good_windows + 1
		if scale_good_windows == 5 then
			next_index = scale_index + 1
		end
	end

	if next_index ~= scale_index then
		scale_index = next_index
		scale_good_windows = 0
		scale_skip_frames = 2
		Device.set_render_scale(scale_values[scale_index])
	end
end

function GameBase.draw_help(controls, title, scale)
	if not GameBase.show_help then
		return
	end

	local window_w, window_h = Device.resolution()
	scale = scale or math.min(Window and Window.pixel_density() or 1, window_w / 640, window_h / (90 + #controls * 31))
	local line_y = window_h - 60 * scale
	local key_x = 40 * scale
	local desc_x = key_x + 180 * scale
	local title_size = 32 * scale
	local title_margin = title_size + 15 * scale
	local paragraph_size = 21 * scale
	local paragraph_margin = paragraph_size + 10 * scale
	local font = "core/game/hud/debug"
	local material = "core/game/hud/debug"
	local background_color = Color4(0, 0, 0, 200)
	local title_color = Color4(220, 220, 220, 255)
	local paragraph_color = Color4(200, 200, 200, 255)

	Gui.rect(GameBase.screen_gui, Vector3(0, 0, 1), Vector2(window_w, window_h), background_color)
	Gui.text(GameBase.screen_gui, Vector2(key_x, line_y), title_size, title, font, material, title_color)
	line_y = line_y - title_margin

	for _, v in pairs(controls) do
		Gui.text(GameBase.screen_gui, Vector2(key_x, line_y), paragraph_size, v.key, font, material, paragraph_color)
		Gui.text(GameBase.screen_gui, Vector2(desc_x, line_y), paragraph_size, v.desc, font, material, paragraph_color)
		line_y = line_y - paragraph_margin
	end
end

function GameBase.draw_build()
	local window_w, window_h = Device.resolution()
	local scale = Window and Window.pixel_density() or 1
	local font_size = 14 * scale
	local font = "core/game/hud/debug"
	local material = "core/game/hud/debug"
	local color = Color4(255, 255, 255, 160)
	local build = Device.version()
		.. " " .. Device.platform()
		.. " " .. Device.architecture() .. " "
		.. "(" .. Device.build() .. ")"

	local extents = Gui.text_extents(GameBase.screen_gui, font_size, build, font)
	local position = Vector2(window_w - extents.x - 20 * scale, 20 * scale)

	Gui.text(GameBase.screen_gui, position, font_size, build, font, material, color)
end

function GameBase.draw_fps(dt, gui)
	dt = dt or 0
	gui = gui or GameBase.screen_gui
	local window_w = Device.resolution()
	local scale = Window and Window.pixel_density() or 1
	local bottom = (GameBase.show_build and 40 or 20) * scale
	local right = 20 * scale
	local fps = string.format("%.2f ms | %.0f fps", dt * 1000, dt > 0 and 1 / dt or 0)
	if scale_target then
		fps = fps .. string.format(" | %.1f rs", scale_values[scale_index])
		scale = math.min(scale, window_w / 720)
	end
	local font_size = 16 * scale
	local font = "core/game/hud/debug"
	local material = "core/game/hud/debug"
	local extents = Gui.text_extents(gui, font_size, fps, font)
	local position = Vector2(window_w - extents.x - right, bottom)

	Gui.text(gui, position, font_size, fps, font, material)
end
