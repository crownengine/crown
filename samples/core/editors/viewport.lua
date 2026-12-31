-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/editors/level_editor/camera"

Colors = Colors or {
	grid          = function() return Color4(102, 102, 102, 255) end,
	grid_disabled = function() return Color4(102, 102, 102, 102) end,
	axis_x        = function() return Color4(217,   0,   0, 255) end,
	axis_y        = function() return Color4(  0, 217,   0, 255) end,
	axis_z        = function() return Color4(  0,   0, 217, 255) end,
	axis_selected = function() return Color4(217, 217,   0, 255) end,
}

function draw_world_origin_grid(lines, size, step)
	local nv, nq, nm = Device.temp_count()

	local n = size / step
	local r = n * step

	for i = 1, n do
		local s = i*step
		DebugLine.add_line(lines, Vector3(-r, -s, 0), Vector3( r, -s, 0), Colors.grid())
		DebugLine.add_line(lines, Vector3(-r,  s, 0), Vector3( r,  s, 0), Colors.grid())
		DebugLine.add_line(lines, Vector3(-s, -r, 0), Vector3(-s,  r, 0), Colors.grid())
		DebugLine.add_line(lines, Vector3( s, -r, 0), Vector3( s,  r, 0), Colors.grid())
	end

	DebugLine.add_line(lines, Vector3(-r,  0, 0), Vector3(r, 0, 0), Color4.black())
	DebugLine.add_line(lines, Vector3( 0, -r, 0), Vector3(0, r, 0), Color4.black())

	Device.set_temp_count(nv, nq, nm)
end

LevelEditor = LevelEditor or {}

function LevelEditor:reset()
	self:shutdown()
	self:init()
end

function LevelEditor:init_camera(pos, target_distance)
	pos = pos or Vector3(20, -20, 20)
	local dir = Vector3.normalize(-pos)
	local unit = World.spawn_unit(self._world, "core/units/camera", pos, Quaternion.look(dir))
	self._camera = Camera(self._world, unit)
	self._camera._target_distance = target_distance or Vector3.length(pos)
	self._mouse = { x = 0, y = 0, x_last = 0, y_last = 0, wheel = { delta = 0 } }
end

function LevelEditor:update_camera(dt)
	local mouse = self._mouse
	local dx = mouse.x - mouse.x_last
	local dy = mouse.y - mouse.y_last
	mouse.x_last = mouse.x
	mouse.y_last = mouse.y
	self._camera:mouse_wheel(mouse.wheel.delta)
	self._camera:update(dt, mouse.x, mouse.y, dx, dy)
	mouse.wheel.delta = 0
end

function LevelEditor:set_mouse_state(x, y, left, middle, right)
	local _, height = Device.resolution()
	self._mouse.x = x
	self._mouse.y = height - y
	self._mouse.left = left
	self._mouse.middle = middle
	self._mouse.right = right
end

function LevelEditor:mouse_wheel(delta)
	self._mouse.wheel.delta = self._mouse.wheel.delta + delta
end

function LevelEditor:mouse_down(x, y)
	if self.tool and self._camera:is_idle() then
		local _, height = Device.resolution()
		self.tool:mouse_down(x, height - y)
	end
end

function LevelEditor:mouse_up(x, y)
	if self.tool and self._camera:is_idle() then
		local _, height = Device.resolution()
		self.tool:mouse_up(x, height - y)
	end
end

local function set_key_pressed(keyboard, key, pressed)
	if not keyboard then return end

	if key == "w" then keyboard.wkey = pressed
	elseif key == "a" then keyboard.akey = pressed
	elseif key == "s" then keyboard.skey = pressed
	elseif key == "d" then keyboard.dkey = pressed
	elseif key == "ctrl_left" then keyboard.ctrl = pressed
	elseif key == "shift_left" then keyboard.shift = pressed
	elseif key == "alt_left" then keyboard.alt = pressed
	end
end

function LevelEditor:key_down(key)
	set_key_pressed(self._keyboard, key, true)
end

function LevelEditor:key_up(key)
	set_key_pressed(self._keyboard, key, false)
end

function LevelEditor:enable_debug_render_world(enabled)
	RenderWorld.enable_debug_drawing(World.render_world(self._world), enabled)
end

function LevelEditor:enable_debug_physics_world(enabled)
	PhysicsWorld.enable_debug_drawing(World.physics_world(self._world), enabled)
end

function LevelEditor:spawn_skydome(name)
	World.spawn_skydome(self._world, name)
end

function LevelEditor:camera_view_perspective()
	self._camera:set_perspective()
end

function LevelEditor:camera_view_front()
	self._camera:set_orthographic(Vector3.forward(), Vector3.up())
end

function LevelEditor:camera_view_back()
	self._camera:set_orthographic(Vector3.backward(), Vector3.up())
end

function LevelEditor:camera_view_right()
	self._camera:set_orthographic(Vector3.left(), Vector3.up())
end

function LevelEditor:camera_view_left()
	self._camera:set_orthographic(Vector3.right(), Vector3.up())
end

function LevelEditor:camera_view_top()
	self._camera:set_orthographic(Vector3.down(), Vector3.forward())
end

function LevelEditor:camera_view_bottom()
	self._camera:set_orthographic(Vector3.up(), Vector3.forward())
end

function LevelEditor:camera_drag_start(mode)
	self._camera:set_mode(mode, self._mouse.x, self._mouse.y)
end

function LevelEditor:camera_drag_start_relative(mode)
	self._camera:set_mode(mode, 0, 0)
end
