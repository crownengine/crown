-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/game/camera"

Game = Game or {
	camera = nil,
	vehicle_unit = nil,
	vehicle = nil,
	debug_physics = false,
	last_input_is_pad = false
}

GameBase.game = Game
GameBase.game_level = "levels/vehicle"
GameBase.show_build = true
GameBase.show_fps = true
GameBase.touch_controls = {
	axes = { "left" },
	buttons = { "a", "b", "reset" },
}

if Device.platform() == "html5" then
	GameBase.adaptive_render_scales = { 0.33333, 0.66666, 0.75, 1.0 }
	Device.set_timestep_policy("smoothed")
end

local function k(bind)
	if Game.last_input_is_pad then
		if bind == "f1" then return "start"
		elseif bind == "w/s" then return "RT/LT"
		elseif bind == "a/d" then return "left thumb"
		elseif bind == "ctrl" then return "B"
		elseif bind == "space" then return "A"
		elseif bind == "r" then return "Y" end
	end

	return bind
end

local function draw_status_text(center, scale, x, y, size, text)
	local gui = GameBase.screen_gui
	local font = "core/game/hud/debug"
	size = size * scale
	local extents = Gui.text_extents(gui, size, text, font)
	x = center + x * scale - extents.x / 2
	Gui.text(gui, Vector2(x + 2 * scale, y - 2 * scale), size, text, font, font, Color4(0, 0, 0, 180))
	Gui.text(gui, Vector2(x, y), size, text, font)
end

function Game.level_loaded()
	Game.camera = FPSCamera(GameBase.world, GameBase.camera_unit)
	Game.vehicle_unit = World.unit_by_name(GameBase.world, "vehicle")
end

function Game.update(dt)
	local keyboard_used = Keyboard.any_pressed() ~= nil
	local pad_used = Pad1.any_pressed() ~= nil
	if not pad_used then
		local pad_left = Pad1.axis(Pad1.axis_id("left"))
		local pad_trigger_left = Pad1.axis(Pad1.axis_id("trigger_left"))
		local pad_trigger_right = Pad1.axis(Pad1.axis_id("trigger_right"))
		pad_used = pad_left.x ~= 0
			or pad_left.y ~= 0
			or pad_trigger_left.z ~= 0
			or pad_trigger_right.z ~= 0
	end

	if pad_used and not keyboard_used then
		Game.last_input_is_pad = true
	elseif keyboard_used and not pad_used then
		Game.last_input_is_pad = false
	end

	if Keyboard.released(Keyboard.button_id("escape")) then
		Device.quit()
	end
	if Keyboard.pressed(Keyboard.button_id("f1")) or Pad1.pressed(Pad1.button_id("start")) then
		GameBase.show_help = not GameBase.show_help
	end
	if Keyboard.pressed(Keyboard.button_id("z")) then
		Game.debug_physics = not Game.debug_physics
		PhysicsWorld.enable_debug_drawing(World.physics_world(GameBase.world), Game.debug_physics)
	end
	local touch_pad = GameBase.virtual_joypad
	if Game.vehicle and (Keyboard.pressed(Keyboard.button_id("r"))
		or Pad1.pressed(Pad1.button_id("y"))
		or (touch_pad and touch_pad:pressed(touch_pad:button_id("reset")))) then
		Game.vehicle:reset()
	end
	World.set_listener_pose(GameBase.world, Game.camera:world_pose())

	local win_w, win_h = Device.resolution()
	local window_scale = Window and Window.pixel_density() or 1
	local vehicle = Game.vehicle
	if vehicle then
		local gear, rpm = vehicle:gear_and_rpm()
		local scale = math.min(window_scale, win_w / 800, win_h / 720)
		local center = win_w / 2
		local bottom = 36 * window_scale
		local top = bottom + 26 * scale
		draw_status_text(center, scale, -130, top, 24, string.format("%.0f", rpm))
		draw_status_text(center, scale, -130, bottom, 18, "RPM")
		draw_status_text(center, scale, 0, top, 40, string.format("%.0f", vehicle:speed() * 3.6))
		draw_status_text(center, scale, 0, bottom, 18, "km/h")
		draw_status_text(center, scale, 115, bottom, 70, tostring(gear))
	end

	local help_scale = math.min(window_scale, win_w / 1000, win_h / 650)
	GameBase.draw_help({
		{ key = k("f1"), desc = "Toggle help" },
		{ key = k("w/s"), desc = "Accelerate / brake and reverse" },
		{ key = k("a/d"), desc = "Steer" },
		{ key = k("ctrl"), desc = "Brake" },
		{ key = k("space"), desc = "Handbrake" },
		{ key = k("r"), desc = "Reset vehicle" },
		{ key = k("z"), desc = "Toggle physics debug" },
		{ key = k("esc"), desc = "Quit" },
		touch_pad and touch_pad.visible and { key = "touch stick", desc = "Steer and accelerate / reverse" } or nil
	}, "Crown Vehicle Sample", help_scale)
	if GameBase.show_help then
		local font = "core/game/hud/debug"
		local credit_size = 18 * help_scale
		local credit_y = win_h - 110 * help_scale
		for _, text in ipairs({ "Car model", "BMW M3 GTR GT2", "Kevin Love SketchFab", "CC BY 4.0" }) do
			local extents = Gui.text_extents(GameBase.screen_gui, credit_size, text, font)
			Gui.text(GameBase.screen_gui, Vector2(win_w - extents.x - 40 * help_scale, credit_y), credit_size, text, font, font)
			credit_y = credit_y - 26 * help_scale
		end
	end

	GameBase.draw_links(GameBase.screen_gui, "04-vehicle")
end

function Game.render(dt)
end

function Game.shutdown()
end
