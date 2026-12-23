-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/game/camera"

Game = Game or {
	pw = nil,
	rw = nil,
	sg = nil,
	sm = nil,
	camera = nil,
	player = nil,
	players = {},
	player_i = 1
}

GameBase.game = Game
GameBase.game_level = "levels/game"
GameBase.show_fps = true
GameBase.touch_controls = {
	axes = { "left", "trigger_left" },
}

if Device.platform() == "html5" then
	GameBase.adaptive_render_scales = { 0.33333, 0.66666, 0.75, 1.0 }
	Device.set_timestep_policy("smoothed")
end

function Game.level_loaded()
	Game.pw = World.physics_world(GameBase.world)
	Game.rw = World.render_world(GameBase.world)
	Game.sg = World.scene_graph(GameBase.world)
	Game.sm = World.animation_state_machine(GameBase.world)

	-- Spawn characters.
	Game.players[1] = World.spawn_unit(GameBase.world, "units/soldier/soldier", Vector3(-2, 0, 0))
	Game.players[2] = World.spawn_unit(GameBase.world, "units/princess/princess", Vector3(2, 0, 0))
	Game.player = Game.players[1]
end

function Game.update(dt)
	-- Stop the engine when the 'ESC' key is released.
	if Keyboard.released(Keyboard.button_id("escape")) then
		Device.quit()
	end

	-- Toggle fullscreen.
	if Keyboard.released(Keyboard.button_id("0")) then
		Window.set_fullscreen(not Window.is_fullscreen())
	end

	-- Cycle through characters.
	if Pad1.pressed(Pad1.button_id("shoulder_right")) or Keyboard.pressed(Keyboard.button_id("j")) then
		local asm = AnimationStateMachine.instance(Game.sm, Game.player);
		AnimationStateMachine.trigger(Game.sm, asm, "idle")
		Game.player_i = Game.player_i % #Game.players + 1
		Game.player = Game.players[Game.player_i]
	end

	-- Toggle help.
	if Keyboard.pressed(Keyboard.button_id("f1")) then
		GameBase.show_help = not GameBase.show_help
	end

	GameBase.draw_help({{ key = "f1", desc = "Toggle help" },
		{ key = "w/a/s/d", desc = "Move" },
		{ key = "j", desc = "Switch characters" },
		{ key = "esc", desc = "Quit" }}
		, "Crown Animation Sample"
		)

	GameBase.draw_links(GameBase.screen_gui, "02-animation")
end

function Game.render(dt)
end

function Game.shutdown()
end
