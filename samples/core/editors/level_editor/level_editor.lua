-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/editors/level_editor/camera"
require "core/editors/sound"
require "core/editors/unit"
require "core/lua/class"

Colors = Colors or {
	grid          = function() return Color4(102, 102, 102, 255) end,
	grid_disabled = function() return Color4(102, 102, 102, 102) end,
	axis_x        = function() return Color4(217,   0,   0, 255) end,
	axis_y        = function() return Color4(  0, 217,   0, 255) end,
	axis_z        = function() return Color4(  0,   0, 217, 255) end,
	axis_selected = function() return Color4(217, 217,   0, 255) end,
}

Gizmo = Gizmo or {
	size = 85,
	axis_fadeout_threshold  = 1.38,
	axis_hidden_threshold   = 1.52,
	plane_fadeout_threshold = 1.03,
	plane_hidden_threshold  = 1.17
}

local GIZMO_RING_INWARD_MARGIN  = 10 -- Pixels.
local GIZMO_RING_OUTWARD_MARGIN = 16 -- Pixels.

function Color4.lerp_alpha(color, alpha)
	local cr, cg, cb, ca = Quaternion.elements(color)
	local color_transparent = Quaternion.from_elements(cr, cg, cb, 0)
	return Color4.lerp(color_transparent, color, alpha)
end

function dot_alpha(dot, fadeout_threshold, hidden_threshold)
	local f0 = math.cos(fadeout_threshold)
	local h0 = math.cos(hidden_threshold)
	assert(f0 <= 1 and f0 >= 0)
	assert(h0 <= 1 and h0 >= 0)
	assert(f0 > h0)

	--           f0
	--      h0   |
	--      |    |
	-- 00000fffff11111
	--
	if dot < h0 then -- The axis is parallel to the viewer.
		return 0
	elseif dot < f0 then -- The axis is starting to get perpendicular to the viewer.
		return (dot - h0) / (f0 - h0)
	end

	-- The axis is perpendicular to the viewer.
	return 1
end

function axis_alpha(axis, camera_dir, fadeout_threshold, hidden_threshold)
	return dot_alpha(1-math.abs(Vector3.dot(axis, camera_dir)), fadeout_threshold, hidden_threshold)
end

function plane_alpha(axis, camera_dir, fadeout_threshold, hidden_threshold)
	return dot_alpha(math.abs(Vector3.dot(axis, camera_dir)), fadeout_threshold, hidden_threshold)
end

function axis_enabled(axis, camera_dir)
	local alpha = axis_alpha(axis
		, camera_dir
		, Gizmo.axis_fadeout_threshold
		, Gizmo.axis_hidden_threshold
		)
	return alpha ~= 0
end

function axis_color(axis, camera_dir, color)
	local alpha = axis_alpha(axis
		, camera_dir
		, Gizmo.axis_fadeout_threshold
		, Gizmo.axis_hidden_threshold
		)
	return Color4.lerp_alpha(color, alpha)
end

function plane_enabled(axis, camera_dir)
	local alpha = plane_alpha(axis
		, camera_dir
		, Gizmo.plane_fadeout_threshold
		, Gizmo.plane_hidden_threshold
		)
	return alpha ~= 0
end

function plane_color(axis, camera_dir, color)
	local alpha = plane_alpha(axis
		, camera_dir
		, Gizmo.plane_fadeout_threshold
		, Gizmo.plane_hidden_threshold
		)
	return Color4.lerp_alpha(color, alpha)
end

-- From Bitsquid's grid_plane.lua
function snap_vector(tm, vector, size)
	if size == 0 then return vector end

	local origin = Matrix4x4.translation(tm)
	vector = vector - origin

	local x_axis = Matrix4x4.x(tm)
	local y_axis = Matrix4x4.y(tm)
	local z_axis = Matrix4x4.z(tm)
	local x_dp = Vector3.dot(vector, x_axis)
	local y_dp = Vector3.dot(vector, y_axis)
	local z_dp = Vector3.dot(vector, z_axis)

	local snapped =
		x_axis * math.floor(x_dp / size + 0.5) * size +
		y_axis * math.floor(y_dp / size + 0.5) * size +
		z_axis * math.floor(z_dp / size + 0.5) * size

	return snapped + origin
end

-- From Bitsquid's grid_plane.lua
function draw_grid(lines, tm, center, size, axis, color)
	local nv, nq, nm = Device.temp_count()

	local pos = snap_vector(tm, center, size)
	local x = nil
	local y = nil

	if axis == "x" or axis == "xy" then
		x = Matrix4x4.x(tm)
		y = Matrix4x4.y(tm)
	elseif axis == "y" or axis == "yz" then
		x = Matrix4x4.y(tm)
		y = Matrix4x4.z(tm)
	elseif axis == "z" then
		x = Matrix4x4.y(tm)
		y = Matrix4x4.z(tm)
	elseif axis == "xz" then
		x = Matrix4x4.x(tm)
		y = Matrix4x4.z(tm)
	else
		x = Matrix4x4.x(tm)
		y = Matrix4x4.y(tm)
	end

	local cr, cg, cb, ca = Quaternion.elements(color)
	local color_transparent = Quaternion.from_elements(cr, cg, cb, 0)

	for i = -10, 10 do
		local abs_i = math.abs(i)

		for j = -10, 10 do
			local abs_j = math.abs(j)

			local alpha = math.min(abs_i * abs_i + abs_j * abs_j + 25, 100) / 100
			local line_color = Color4.lerp(color, color_transparent, alpha)

			local p = pos + (x * i * size) + (y * j * size)
			DebugLine.add_line(lines, -size / 2 * x + p, size / 2 * x + p, line_color)
			DebugLine.add_line(lines, -size / 2 * y + p, size / 2 * y + p, line_color)
		end
	end

	Device.set_temp_count(nv, nq, nm)
end

-- From Bitsquid's math.lua
function line_line(line_a_pt1, line_a_pt2, line_b_pt1, line_b_pt2)
	local line_a_vector = line_a_pt2 - line_a_pt1
	local line_b_vector = line_b_pt2 - line_b_pt1
	local a = Vector3.dot(line_a_vector, line_a_vector)
	local e = Vector3.dot(line_b_vector, line_b_vector)
	local b = Vector3.dot(line_a_vector, line_b_vector)
	local d = a * e - b * b

	if d < 0.001 then
		-- The lines are parallel. There is no intersection.
		return nil, nil
	end

	local r = line_a_pt1 - line_b_pt1
	local c = Vector3.dot(line_a_vector, r)
	local f = Vector3.dot(line_b_vector, r)
	local normalized_distance_along_line_a = (b * f - c * e) / d
	local normalized_distance_along_line_b = (a * f - b * c) / d
	return normalized_distance_along_line_a, normalized_distance_along_line_b
end

local function ray_gizmo_ring_intersection(from, dir, center, radius, normal, world_units_per_pixel)
	local t = Math.ray_plane_intersection(from, dir, center, normal)
	if t == -1.0 then
		return -1.0
	end

	local inner_radius = radius - GIZMO_RING_INWARD_MARGIN*world_units_per_pixel
	local outer_radius = radius + GIZMO_RING_OUTWARD_MARGIN*world_units_per_pixel
	local point = from + dir*t
	local distance_squared = Vector3.distance_squared(point, center)
	if distance_squared < inner_radius*inner_radius
		or distance_squared > outer_radius*outer_radius then
		return -1.0
	end

	return t
end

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

local function raycast_objects(objects, pos, dir, use_bounds_proxy)
	local object = nil
	local nearest = math.huge
	local sprite_z = 0

	for k, v in pairs(objects) do
		if v:is_spatial() and v:is_selectable() and v:uses_bounds_proxy() == use_bounds_proxy then
			local nv, nq, nm = Device.temp_count()
			local t, l, d = v:raycast(pos, dir)
			if t ~= -1.0 then
				-- If intersection.
				if l and d then
					-- If sprite.
					local new_z = math.pow(2, 32)*l + d
					if new_z >= sprite_z then
						sprite_z = new_z
						nearest = t
						object = v
					end
				else
					if t <= nearest then
						nearest = t
						object = v
					end
				end
			end
			Device.set_temp_count(nv, nq, nm)
		end
	end

	return object, nearest
end

function raycast(objects, pos, dir, use_bounds_proxy_fallback)
	-- Pick exact objects first so a huge proxy does not steal clicks from smaller objects placed
	-- inside it; use the proxy only as an empty-space fallback.
	local object, nearest = raycast_objects(objects, pos, dir, false)
	if object ~= nil then
		return object, nearest
	end

	if use_bounds_proxy_fallback == false then
		return object, nearest
	end

	return raycast_objects(objects, pos, dir, true)
end

Selection = class(Selection)

function Selection:init()
	self._ids = {}
end

function Selection:clear()
	for k, v in pairs(self._ids) do
		LevelEditor._objects[v]:on_selected(false)
	end
	self._ids = {}
end

function Selection:has(id)
	for k, v in pairs(self._ids) do
		if v == id then return true end
	end

	return false
end

function Selection:add(id)
	if not self:has(id) then
		self._ids[#self._ids + 1] = id
		LevelEditor._objects[id]:on_selected(true)
	end
end

function Selection:remove(id)
	if self:has(id) then
		-- Remove id from selection
		local new_ids = {}
		for k, v in pairs(self._ids) do
			if self._ids[k] ~= id then
				new_ids[#new_ids + 1] = self._ids[k]
			end
		end
		self._ids = new_ids

		local obj = LevelEditor._objects[id]
		if obj ~= nil then
			obj:on_selected(false)
		end
	end
end

function Selection:set(ids)
	self:clear()
	for k, v in pairs(ids) do
		LevelEditor._objects[v]:on_selected(true)
	end
	self._ids = ids
end

function Selection:last_selected_object()
	local last = self._ids[#self._ids]
	return last and LevelEditor._objects[last] or nil
end

function Selection:objects()
	local objs = {}
	for k, v in pairs(self._ids) do
		objs[#objs + 1] = LevelEditor._objects[v]
	end
	return objs
end

function Selection:world_poses()
	local objs = self:objects()
	local poses = {}
	for k, v in pairs(objs) do
		local nv, nq, nm = Device.temp_count()
		poses[#poses + 1] = Matrix4x4Box(v:world_pose())
		Device.set_temp_count(nv, nq, nm)
	end
	return poses
end

function Selection:send()
	Device.console_send { type = "selection", objects = self._ids }
end

function Selection:send_move_objects()
	local ids = {}
	local new_positions = {}
	local new_rotations = {}
	local new_scales = {}

	local objs = self:objects()
	for _, v in ipairs(objs) do
		if v:is_spatial() then
			local nv, nq, nm = Device.temp_count()
			local object_index = #ids
			local vector_index = object_index * 3
			local rotation_index = object_index * 4
			local position = v:local_position()
			local rotation = v:local_rotation()
			local scale = v:local_scale()
			local rx, ry, rz, rw = Quaternion.elements(rotation)

			ids[object_index + 1] = v:id()
			new_positions[vector_index + 1] = position.x
			new_positions[vector_index + 2] = position.y
			new_positions[vector_index + 3] = position.z
			new_rotations[rotation_index + 1] = rx
			new_rotations[rotation_index + 2] = ry
			new_rotations[rotation_index + 3] = rz
			new_rotations[rotation_index + 4] = rw
			new_scales[vector_index + 1] = scale.x
			new_scales[vector_index + 2] = scale.y
			new_scales[vector_index + 3] = scale.z
			Device.set_temp_count(nv, nq, nm)
		end
	end

	Device.console_send { type = "move_objects"
		, ids = ids
		, new_positions = new_positions
		, new_rotations = new_rotations
		, new_scales = new_scales
		}
end

SelectTool = class(SelectTool)

function SelectTool:init()
	self._cursor_start = Vector3Box(Vector3.zero())
	self._selected_ids_start = {}
	self._state = "idle"
end

function SelectTool:update(dt, x, y)
end

function SelectTool:mouse_move(x, y)
end

function SelectTool:mouse_down(x, y)
	self._cursor_start:store(Vector3(x, y, 0))

	local pos, dir = LevelEditor:camera():camera_ray(x, y)
	local obj, _ = raycast(LevelEditor._objects, pos, dir)

	-- If clicked on empty space.
	if obj == nil then
		if not LevelEditor:multiple_selection_enabled() then
			LevelEditor._selection:clear()
			LevelEditor._selection:send()
		end
	end

	-- Store a copy of the current selection.
	self._selected_ids_start = {}
	for k, v in pairs(LevelEditor._selection._ids) do
		self._selected_ids_start[v] = 1
	end

	-- Always start with "ray" selection.
	self._state = "ray"
end

function SelectTool:mouse_up(x, y)
	if self._state == "ray" then
		local pos, dir = LevelEditor:camera():camera_ray(x, y)
		local obj, _ = raycast(LevelEditor._objects, pos, dir)

		-- If an object intersected.
		if obj ~= nil then
			if LevelEditor:multiple_selection_enabled() then
				-- If the object was not selected at mouse_down() time.
				if self._selected_ids_start[obj:id()] == nil then
					LevelEditor._selection:add(obj:id())
				else
					LevelEditor._selection:remove(obj:id())
				end
			else
				LevelEditor._selection:clear()
				LevelEditor._selection:add(obj:id())
			end
		end
	end

	self._state = "idle"
	LevelEditor._selection:send()
end

function SelectTool:mouse_move(x, y)
	local cursor_start = self._cursor_start:unbox()
	local cursor_end   = Vector3(x, y, 0)

	if self._state == "ray" then
		-- Safety margin to exclude accidental movements.
		if Vector3.distance(cursor_end, cursor_start) > 6 then
			self._state = "box"
		end
	elseif self._state == "box" then
		local rect_start = Vector3.min(cursor_start, cursor_end)
		local rect_end   = Vector3.max(cursor_start, cursor_end) + Vector3(1, 1, 0)
		local rect_size  = rect_end - rect_start

		-- Tests which objects intersect the frusum (n0, d0), ... (n5, d5) and
		-- adds/removes them to/from the selection.
		local function objects_in_frustum(n0, d0, n1, d1, n2, d2, n3, d3, n4, d4, n5, d5)
			for k, obj in pairs(LevelEditor._objects) do
				if obj:is_spatial() and obj:is_selectable() then
					local nv, nq, nm = Device.temp_count()
					local obb_tm, obb_he = obj:obb()
					local obj_intersects = Math.obb_intersects_frustum(obb_tm, obb_he, n0, d0, n1, d1, n2, d2, n3, d3, n4, d4, n5, d5)

					if obj_intersects then
						if LevelEditor:multiple_selection_enabled() then
							-- If the object was not selected at mouse_down() time.
							if self._selected_ids_start[obj:id()] == nil then
								LevelEditor._selection:add(obj:id())
							else
								LevelEditor._selection:remove(obj:id())
							end
						else
							LevelEditor._selection:add(obj:id())
						end
					else
						if LevelEditor:multiple_selection_enabled() then
							-- If the object was not selected at mouse_down() time.
							if self._selected_ids_start[obj:id()] == nil then
								LevelEditor._selection:remove(obj:id())
							else
								LevelEditor._selection:add(obj:id())
							end
						else
							LevelEditor._selection:remove(obj:id())
						end
					end
					Device.set_temp_count(nv, nq, nm)
				end
			end
		end

		-- Compute the sub-frustum.
		--
		-- p3 ---- p2
		--  |       |
		--  |       |
		-- p0 ---- p1
		local p0, rd0 = LevelEditor:camera():camera_ray(rect_start.x, rect_start.y)
		local p1, rd1 = LevelEditor:camera():camera_ray(rect_end.x, rect_start.y)
		local p2, rd2 = LevelEditor:camera():camera_ray(rect_end.x, rect_end.y)
		local p3, rd3 = LevelEditor:camera():camera_ray(rect_start.x, rect_end.y)

		local camera_near = LevelEditor:camera():near_clip_distance()
		local camera_far = LevelEditor:camera():far_clip_distance()

		-- Compute volume planes. Normals point inside the volume.
		if LevelEditor:camera():is_orthographic() then
			local camera_right = LevelEditor:camera():right()
			local camera_up = LevelEditor:camera():up()

			local n0 = camera_up
			local d0 = Vector3.dot(n0, p0)
			local n1 = -camera_right
			local d1 = Vector3.dot(n1, p1)
			local n2 = -camera_up
			local d2 = Vector3.dot(n2, p2)
			local n3 = camera_right
			local d3 = Vector3.dot(n3, p3)
			local n4 = LevelEditor:camera():forward()
			local d4 = Vector3.dot(n4, p0)
			local n5 = -LevelEditor:camera():forward()
			local d5 = Vector3.dot(n5, p0 + rd0 * camera_far)

			objects_in_frustum(n0, d0, n1, d1, n2, d2, n3, d3, n4, d4, n5, d5)
		else
			local n0 = Vector3.normalize(Vector3.cross(rd1, rd0))
			local d0 = Vector3.dot(n0, p0)
			local n1 = Vector3.normalize(Vector3.cross(rd2, rd1))
			local d1 = Vector3.dot(n1, p1)
			local n2 = Vector3.normalize(Vector3.cross(rd3, rd2))
			local d2 = Vector3.dot(n2, p2)
			local n3 = Vector3.normalize(Vector3.cross(rd0, rd3))
			local d3 = Vector3.dot(n3, p3)
			local n4 = LevelEditor:camera():forward()
			local d4 = Vector3.dot(n4, p0)
			local n5 = -LevelEditor:camera():forward()
			local d5 = Vector3.dot(n5, p0 + rd0 * (camera_far-camera_near))

			objects_in_frustum(n0, d0, n1, d1, n2, d2, n3, d3, n4, d4, n5, d5)
		end

		-- Draw the selection rectangle.
		local fill_color = Color4(140, 140, 140, 20)
		local border_color = Color4(180, 180, 180, 200)
		local gui_rect_start = Vector3(rect_start.x, rect_start.y, 0)
		Gui.rect(LevelEditor._screen_gui
			, gui_rect_start
			, rect_size
			, fill_color
			)
		Gui.rect(LevelEditor._screen_gui
			, gui_rect_start
			, Vector3(rect_size.x, 1, 0)
			, border_color
			)
		Gui.rect(LevelEditor._screen_gui
			, gui_rect_start + Vector3(rect_size.x, 0, 0)
			, Vector3(1, rect_size.y, 0)
			, border_color
			)
		Gui.rect(LevelEditor._screen_gui
			, gui_rect_start + Vector3(0, rect_size.y, 0)
			, Vector3(rect_size.x, 1, 0)
			, border_color
			)
		Gui.rect(LevelEditor._screen_gui
			, gui_rect_start
			, Vector3(1, rect_size.y, 0)
			, border_color
			)
	end
end

PlaceTool = class(PlaceTool)

function PlaceTool:init()
	-- Data
	self._position       = Vector3Box(Vector3.zero())
	self._placeable_type = nil
	self._placeable_name = nil
	self._placeable_id   = nil
	self._spawn_height       = 0 -- The spawn height at the time of "idle" -> "placing" transition.
	self._spawn_point_height = 0 -- The spawn point height at the time of "idle" -> "placing" transition.
	self._object_position_delta = Vector3Box(Vector3.zero())

	self:set_state("idle")
end

function PlaceTool:is_idle()
	return self._state == "idle"
end

function PlaceTool:is_placing()
	return self._state == "placing"
end

function PlaceTool:set_state(state)
	assert(state == "idle" or state == "placing")
	self._state = state
end

function PlaceTool:position()
	return self._position:unbox()
end

function PlaceTool:set_position(pos)
	self._position:store(pos)
end

function PlaceTool:object_position_delta()
	return self._object_position_delta:unbox()
end

function PlaceTool:destroy_placeable()
	if self._placeable_id ~= nil then
		UnitUtils.destroy_tree(LevelEditor._world, self._placeable_id)
		self._placeable_id = nil
	end
end

function PlaceTool:set_placeable(placeable_type, name)
	assert(placeable_type == nil or placeable_type == "unit" or placeable_type == "sound")
	if self._placeable_type ~= placeable_type or self._placeable_name ~= name then
		self:destroy_placeable()
	end
	self._placeable_type = placeable_type
	self._placeable_name = name
end

function PlaceTool:update(dt, x, y)
	if self._placeable_type == nil then
		return
	end

	local pos = self:position()
	LevelEditor:draw_grid(Matrix4x4.from_translation(pos), self:position(), LevelEditor._grid.size, "xy")
	local sg = World.scene_graph(LevelEditor._world)

	-- Create placeable 'preview' object.
	if self._placeable_id == nil then
		if self._placeable_type == "unit" then
			self._placeable_id = World.spawn_unit(LevelEditor._world, self._placeable_name, pos)
		elseif self._placeable_type == "sound" then
			self._placeable_id = World.spawn_unit(LevelEditor._world, "core/units/sound", pos)
		end

		local tr = SceneGraph.instance(sg, self._placeable_id)
		if tr ~= nil then
			self._object_position_delta:store(SceneGraph.local_position(sg, tr) - pos)
		else
			self._object_position_delta:store(Vector3.zero())
		end

		UnitUtils.freeze(LevelEditor._world, self._placeable_id)
	else
		-- Update placeable position.
		local tr = SceneGraph.instance(sg, self._placeable_id)
		if tr ~= nil then
			SceneGraph.set_local_position(sg, tr, pos + self:object_position_delta())
		end
	end
end

function PlaceTool:mouse_move(x, y)
	if self:is_idle() then
		local spawn_point = LevelEditor:find_spawn_point(x, y)
		self._spawn_height = LevelEditor._spawn_height
		self._spawn_point_height = spawn_point.z
		self:set_position(spawn_point)
	elseif self:is_placing() then
		local pos, dir = LevelEditor:camera():camera_ray(x, y)
		local gizmo_pos = self:position()
		local point = Vector3(gizmo_pos.x, gizmo_pos.y, self._spawn_height)
		local normal = Vector3.up()

		local t = Math.ray_plane_intersection(pos, dir, point, normal)
		if t ~= -1.0 then
			local spawn_point = pos + dir * t
			spawn_point = LevelEditor:snap(Matrix4x4.identity(), spawn_point) or spawn_point
			spawn_point.z = self._spawn_point_height
			if LevelEditor.debug then
				DebugLine.add_sphere(LevelEditor._lines_no_depth
					, spawn_point
					, 0.1
					, Color4.blue()
					)
			end
			self:set_position(spawn_point)
		end
	end
end

function PlaceTool:mouse_down(x, y)
	self:set_state("placing")
end

function PlaceTool:mouse_up(x, y)
	self:set_state("idle")

	if self._placeable_name == nil then
		return
	end

	self:destroy_placeable()

	local level_object = nil
	if self._placeable_type == "unit" then
		local guid = Device.guid()
		level_object = LevelEditor:spawn_unit(guid, self._placeable_name, self:position())
		level_object:send()
	elseif self._placeable_type == "sound" then
		local guid = Device.guid()
		level_object = LevelEditor:spawn_sound(guid, nil, self:position(), Quaternion.identity(), 10.0, 1.0, false)
		level_object:send()
	end

	LevelEditor._selection:clear()
	LevelEditor._selection:add(level_object:id())
	LevelEditor._selection:send()
end

function PlaceTool:on_leave()
	self:destroy_placeable()
end

MoveTool = class(MoveTool)

function MoveTool:init()
	-- Data
	self._position    = Vector3Box(Vector3.zero())
	self._rotation    = QuaternionBox(Quaternion.identity())
	self._drag_start  = Vector3Box(Vector3.zero())
	self._drag_delta  = Vector3Box(Vector3.zero())
	self._drag_offset = Vector3Box(Vector3.zero())
	self._selected    = nil

	self._poses_start = {}

	self:set_state("idle")
end

function MoveTool:is_idle()
	return self._state == "idle"
end

function MoveTool:is_moving()
	return self._state == "moving"
end

function MoveTool:set_state(state)
	assert(state == "idle" or state == "moving")
	self._state = state
end

function MoveTool:position()
	return self._position:unbox()
end

function MoveTool:rotation()
	return self._rotation:unbox()
end

function MoveTool:pose()
	return Matrix4x4.from_quaternion_translation(self:rotation(), self:position())
end

function MoveTool:set_position(pos)
	self._position:store(pos)
end

function MoveTool:set_pose(pose)
	self._position:store(Matrix4x4.translation(pose))
	self._rotation:store(Matrix4x4.rotation(pose))
end

function MoveTool:x_axis()
	return Quaternion.right(self._rotation:unbox())
end

function MoveTool:y_axis()
	return Quaternion.forward(self._rotation:unbox())
end

function MoveTool:z_axis()
	return Quaternion.up(self._rotation:unbox())
end

function MoveTool:is_axis_selected(axis)
	return self._selected and string.find(self._selected, axis) or false
end

function MoveTool:axis_selected()
	return self._selected == "x"
		or self._selected == "y"
		or self._selected == "z"
		or self._selected == "xy"
		or self._selected == "yz"
		or self._selected == "xz"
		or self._selected == "xyz"
end

function MoveTool:drag_start()
	return self._drag_start:unbox()
end

function MoveTool:drag_axis()
	if self._selected == "x"  then return self:x_axis() end
	if self._selected == "y"  then return self:y_axis() end
	if self._selected == "z"  then return self:z_axis() end
	return nil
end

function MoveTool:drag_plane()
	if self._selected == "xy" then return self:drag_start(),  Vector3.cross(self:x_axis(), self:y_axis()) end
	if self._selected == "yz" then return self:drag_start(),  Vector3.cross(self:y_axis(), self:z_axis()) end
	if self._selected == "xz" then return self:drag_start(), -Vector3.cross(self:x_axis(), self:z_axis()) end
	if self._selected == "xyz" then return self:drag_start(), -LevelEditor:camera():forward() end
	return nil, nil
end

function MoveTool:update(dt, x, y)
	local selected = LevelEditor._selection:last_selected_object()
	if not selected then
		return
	end

	-- Update gizmo pose
	self:set_pose(LevelEditor._reference_system == "world" and Matrix4x4.from_translation(selected:local_position()) or selected:world_pose())

	local tm = self:pose()
	local p  = self:position()
	local l  = LevelEditor:camera():screen_length_to_world_length(self:position(), Gizmo.size)
	local cam_forward = LevelEditor:camera():forward()
	local cam_to_gizmo = Vector3.normalize(p - LevelEditor:camera():local_position())

	local function transform(tm, offset)
		local m = Matrix4x4.copy(tm)
		Matrix4x4.set_translation(m, Matrix4x4.transform(tm, offset))
		return m
	end

	-- Select axis
	if self:is_idle() then
		local pos, dir = LevelEditor:camera():camera_ray(x, y)

		local axis = {
			axis_enabled(self:x_axis(), cam_to_gizmo) and Math.ray_obb_intersection(pos, dir, transform(tm, l * Vector3(0.30+(1.1-0.30)/2, 0   , 0   )), l * Vector3((1.1-0.30)/2, 0.07, 0.07)) or -1,
			axis_enabled(self:y_axis(), cam_to_gizmo) and Math.ray_obb_intersection(pos, dir, transform(tm, l * Vector3(0   , 0.30+(1.1-0.30)/2, 0   )), l * Vector3(0.07, (1.1-0.30)/2, 0.07)) or -1,
			axis_enabled(self:z_axis(), cam_to_gizmo) and Math.ray_obb_intersection(pos, dir, transform(tm, l * Vector3(0   , 0   , 0.30+(1.1-0.30)/2)), l * Vector3(0.07, 0.07, (1.1-0.30)/2)) or -1,
			plane_enabled(self:z_axis(), cam_to_gizmo) and Math.ray_obb_intersection(pos, dir, transform(tm, l * Vector3(0.4, 0.4, 0.0)), l * Vector3(0.1, 0.1, 0.0)) or -1,
			plane_enabled(self:x_axis(), cam_to_gizmo) and Math.ray_obb_intersection(pos, dir, transform(tm, l * Vector3(0.0, 0.4, 0.4)), l * Vector3(0.0, 0.1, 0.1)) or -1,
			plane_enabled(self:y_axis(), cam_to_gizmo) and Math.ray_obb_intersection(pos, dir, transform(tm, l * Vector3(0.4, 0.0, 0.4)), l * Vector3(0.1, 0.0, 0.1)) or -1,
			Math.ray_disc_intersection(pos, dir, self:position(), l * 2*0.07, -cam_forward)
		}

		local nearest = nil
		local dist = math.huge
		local axis_names = { "x", "y", "z", "xy", "yz", "xz", "xyz" }
		for ii, name in ipairs(axis_names) do
			if axis[ii] ~= -1.0 and axis[ii] < dist then
				nearest = ii
				dist = axis[ii]
			end
		end
		self._selected = nearest and axis_names[nearest] or nil
	end

	-- Drawing
	local lines = LevelEditor._lines_no_depth
	-- Draw axes.
	DebugLine.add_line(lines, p + 0.30*l*Matrix4x4.x(tm), p + l*Matrix4x4.x(tm), axis_color(self:x_axis(), cam_to_gizmo, self:is_axis_selected("x") and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_line(lines, p + 0.30*l*Matrix4x4.y(tm), p + l*Matrix4x4.y(tm), axis_color(self:y_axis(), cam_to_gizmo, self:is_axis_selected("y") and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_line(lines, p + 0.30*l*Matrix4x4.z(tm), p + l*Matrix4x4.z(tm), axis_color(self:z_axis(), cam_to_gizmo, self:is_axis_selected("z") and Colors.axis_selected() or Colors.axis_z()))
	-- Draw axis tips.
	DebugLine.add_cone(lines, p + Matrix4x4.x(tm) * l * 0.9, p + Matrix4x4.x(tm) * l * 1.1, l * 0.05, axis_color(self:x_axis(), cam_to_gizmo, self:is_axis_selected("x") and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_cone(lines, p + Matrix4x4.y(tm) * l * 0.9, p + Matrix4x4.y(tm) * l * 1.1, l * 0.05, axis_color(self:y_axis(), cam_to_gizmo, self:is_axis_selected("y") and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_cone(lines, p + Matrix4x4.z(tm) * l * 0.9, p + Matrix4x4.z(tm) * l * 1.1, l * 0.05, axis_color(self:z_axis(), cam_to_gizmo, self:is_axis_selected("z") and Colors.axis_selected() or Colors.axis_z()))
	-- Draw plane handles.
	DebugLine.add_obb(lines, transform(tm, l * Vector3(0.4, 0.4, 0.0)), l * Vector3(0.1, 0.1, 0.0), plane_color(self:z_axis(), cam_to_gizmo, self._selected == "xy" and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_obb(lines, transform(tm, l * Vector3(0.0, 0.4, 0.4)), l * Vector3(0.0, 0.1, 0.1), plane_color(self:x_axis(), cam_to_gizmo, self._selected == "yz" and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_obb(lines, transform(tm, l * Vector3(0.4, 0.0, 0.4)), l * Vector3(0.1, 0.0, 0.1), plane_color(self:y_axis(), cam_to_gizmo, self._selected == "xz" and Colors.axis_selected() or Colors.axis_z()))
	-- Draw camera plane handle.
	DebugLine.add_circle(lines, p, l * 2*0.07, -cam_forward, self:is_axis_selected("xyz") and Colors.axis_selected() or Colors.grid())

	if self:axis_selected() then
		LevelEditor:draw_grid(LevelEditor:grid_pose(self:pose()), self:position(), LevelEditor._grid.size, self._selected)
	end
end

function MoveTool:drag_offset(x, y)
	local pos, dir = LevelEditor:camera():camera_ray(x, y)
	local drag_axis = self:drag_axis()
	local drag_plane = self:drag_plane()

	if drag_axis ~= nil then
		local _, delta = line_line(pos, pos + dir, self:drag_start(), self:drag_start() + drag_axis)
		if delta ~= nil then
			return drag_axis * delta
		end
	elseif drag_plane ~= nil then
		local t = Math.ray_plane_intersection(pos, dir, self:drag_plane())
		if t ~= -1.0 then
			return pos + dir*t - self:drag_start()
		end
	end

	return Vector3.zero()
end

function MoveTool:mouse_down(x, y)
	if self:is_idle() then
		if self:axis_selected() and LevelEditor._selection:last_selected_object() then
			self._drag_start:store(self:position())
			self._drag_offset:store(self:drag_offset(x, y) or Vector3.zero())

			self._poses_start = LevelEditor._selection:world_poses()

			self:set_state("moving")
		else
			LevelEditor.select_tool:mouse_down(x, y)
		end
	end
end

function MoveTool:mouse_up(x, y)
	if self:is_idle() then
		LevelEditor.select_tool:mouse_up(x, y)
	elseif self:is_moving() then
		LevelEditor._selection:send_move_objects()
	end

	self:set_state("idle")
	self._drag_start:store(self:position())
	self._drag_offset:store(Vector3.zero())
	self._selected = nil
	self._poses_start = {}
end

function MoveTool:mouse_move(x, y)
	if self:is_idle() then
		LevelEditor.select_tool:mouse_move(x, y)
	elseif self:is_moving() then
		local delta = self:drag_offset(x, y) - self._drag_offset:unbox()
		local drag_vector = Vector3.zero()

		for _, a in ipairs { "x", "y", "z" } do
			local axis = Vector3.zero()

			if self:is_axis_selected(a) then
				if a == "x" then axis = self:x_axis() end
				if a == "y" then axis = self:y_axis() end
				if a == "z" then axis = self:z_axis() end
			end

			local contribution = Vector3.dot(axis, delta)
			drag_vector = drag_vector + axis*contribution
		end

		-- Apply translation to selected objects.
		local objects = LevelEditor._selection:objects()
		for ii, obj in pairs(objects) do
			local nv, nq, nm = Device.temp_count()
			local obj_position = Matrix4x4.translation(self._poses_start[ii]:unbox())
			local gizmo_position = self:position()
			local gizmo_obj_distance = obj_position - gizmo_position
			local new_gizmo_position = gizmo_position + drag_vector
			obj:set_local_position((LevelEditor:snap(self:pose(), new_gizmo_position) or new_gizmo_position) + gizmo_obj_distance)
			Device.set_temp_count(nv, nq, nm)
		end
	end
end

RotateTool = class(RotateTool)

function RotateTool:init()
	-- Data
	self._position      = Vector3Box(Vector3.zero())
	self._rotation      = QuaternionBox(Quaternion.identity())
	self._drag_start    = Vector3Box(Vector3.zero())
	self._start_pose    = Matrix4x4Box(Matrix4x4.identity())
	self._rotation_axis = Vector3Box(Vector3.zero())
	self._selected      = nil

	self._poses_start   = {}

	self:set_state("idle")
end

function RotateTool:position()
	return self._position:unbox()
end

function RotateTool:rotation()
	return self._rotation:unbox()
end

function RotateTool:pose()
	return Matrix4x4.from_quaternion_translation(self:rotation(), self:position())
end

function RotateTool:set_pose(pose)
	self._position:store(Matrix4x4.translation(pose))
	self._rotation:store(Matrix4x4.rotation(pose))
end

function RotateTool:set_state(state)
	assert(state == "idle" or state == "rotating")
	self._state = state
end

function RotateTool:is_idle()
	return self._state == "idle"
end

function RotateTool:is_rotating()
	return self._state == "rotating"
end

function RotateTool:axis_selected()
	return self._selected == "x"
		or self._selected == "y"
		or self._selected == "z"
		or self._selected == "xyz"
end

function RotateTool:drag_start()
	return self._drag_start:unbox()
end

function RotateTool:rotate_normal()
	if self._selected == "x" then return Quaternion.right(self:rotation()) end
	if self._selected == "y" then return Quaternion.forward(self:rotation()) end
	if self._selected == "z" then return Quaternion.up(self:rotation()) end
	if self._selected == "xyz" then return -LevelEditor:camera():forward() end
	return nil
end

function RotateTool:update(dt, x, y)
	local selected = LevelEditor._selection:last_selected_object()
	if not selected then
		return
	end

	-- Update gizmo pose
	self:set_pose(LevelEditor._reference_system == "world" and Matrix4x4.from_translation(selected:local_position()) or selected:world_pose())

	local tm = self:pose()
	local p  = self:position()
	local l  = LevelEditor:camera():screen_length_to_world_length(self:position(), Gizmo.size)
	local cam_forward = LevelEditor:camera():forward()

	-- Select axis
	if self:is_idle() then
		local pos, dir = LevelEditor:camera():camera_ray(x, y)

		local axis = {
			Math.ray_disc_intersection(pos, dir, p, l, Matrix4x4.x(tm)),
			Math.ray_disc_intersection(pos, dir, p, l, Matrix4x4.y(tm)),
			Math.ray_disc_intersection(pos, dir, p, l, Matrix4x4.z(tm)),
			ray_gizmo_ring_intersection(pos, dir, p, l*1.25, -cam_forward, l/Gizmo.size)
		}

		local nearest = nil
		local dist = math.huge
		local axis_names = { "x", "y", "z", "xyz" }
		for ii, name in ipairs(axis_names) do
			if axis[ii] ~= -1.0 and axis[ii] < dist then
				nearest = ii
				dist = axis[ii]
			end
		end
		self._selected = nearest and axis_names[nearest] or nil
	end

	function DebugLine.add_arc(lines, center, radius, normal, color, segments)
		if not segments then
			segments = 36
		end

		-- Pick a right axis.
		local right = Vector3(normal.z, normal.z , -normal.x-normal.y)
		if normal.z ~= 0 and -normal.x ~= normal.y then
			 right = Vector3(-normal.y-normal.z, normal.x, normal.x)
		end
		Vector3.normalize(right)

		local x = right * radius
		local y = Vector3.cross(right, normal) * radius
		local step = (2*math.pi) / (segments > 3 and segments or 3)
		local from = center - y

		local cam_to_center = Vector3.normalize(center - LevelEditor:camera():local_position())

		for i=0,segments+1 do
			local t = step * i - (math.pi/2)
			local to = center + x*math.cos(t) + y*math.sin(t)

			local center_to_vertex = Vector3.normalize(to - center)
			local ctc_dot_ctv = Vector3.dot(center_to_vertex, cam_to_center)
			if ctc_dot_ctv <= 0 then
				DebugLine.add_line(lines, from, to, color)
			end
			from = to
		end
	end

	-- Drawing
	local lines = LevelEditor._lines_no_depth
	-- Draw major planes handles.
	DebugLine.add_arc(lines, p, l, Matrix4x4.x(tm), self._selected == "x" and Colors.axis_selected() or Colors.axis_x())
	DebugLine.add_arc(lines, p, l, Matrix4x4.y(tm), self._selected == "y" and Colors.axis_selected() or Colors.axis_y())
	DebugLine.add_arc(lines, p, l, Matrix4x4.z(tm), self._selected == "z" and Colors.axis_selected() or Colors.axis_z())
	-- Draw camera plane handle.
	DebugLine.add_circle(lines, p, l*1.25, cam_forward, self._selected == "xyz" and Colors.axis_selected() or Colors.grid())


	if self:is_rotating() then
		local radius = self._selected == "xyz" and l*1.25 or l
		DebugLine.add_line(lines, self:position(), self:position() - radius*Vector3.normalize(self:position() - self:drag_start()), Colors.axis_selected())
		DebugLine.add_line(lines, self:position(), self:position() - radius*Vector3.normalize(self:position() - self:drag_offset(x, y)), Colors.axis_selected())
	end
end

function RotateTool:drag_offset(x, y)
	local rotate_normal = self:rotate_normal()

	if rotate_normal ~= nil then
		local pos, dir = LevelEditor:camera():camera_ray(x, y)
		local t = Math.ray_plane_intersection(pos, dir, self:position(), rotate_normal)

		if t ~= -1.0 then
			return pos + dir*t
		end
	end

	return Vector3.zero()
end

function RotateTool:mouse_down(x, y)
	if self:is_idle() then
		if self:axis_selected() and LevelEditor._selection:last_selected_object() then
			self._drag_start:store(self:drag_offset(x, y))
			self._start_pose:store(self:pose())
			self._rotation_axis:store(self:rotate_normal())

			self._poses_start = LevelEditor._selection:world_poses()

			self:set_state("rotating")
		else
			LevelEditor.select_tool:mouse_down(x, y)
		end
	end
end

function RotateTool:mouse_up(x, y)
	if self:is_idle() then
		LevelEditor.select_tool:mouse_up(x, y)
	elseif self:is_rotating() then
		LevelEditor._selection:send_move_objects()
	end

	self._drag_start:store(Vector3.zero())
	self._start_pose:store(Matrix4x4.identity())
	self._selected = nil
	self._poses_start = {}
	self:set_state("idle")
end

function RotateTool:mouse_move(x, y)
	if self:is_idle() then
		LevelEditor.select_tool:mouse_move(x, y)
	elseif self:is_rotating() then
		local point_on_plane = self:drag_offset(x, y)
		local drag_start = self:drag_start()
		local drag_handle = Vector3.normalize(point_on_plane - self:position())

		local v1 = Vector3.normalize(drag_start - self:position())
		local v2 = Vector3.normalize(point_on_plane - self:position())

		local rotation_normal = self._rotation_axis:unbox()
		local y_axis = v1
		local x_axis = Vector3.cross(rotation_normal, v1)
		local radians = math.atan2(Vector3.dot(v1, y_axis), Vector3.dot(v1, x_axis)) - math.atan2(Vector3.dot(v2, y_axis), Vector3.dot(v2, x_axis))

		if LevelEditor:rotation_snap_enabled() then
			radians = radians - radians % LevelEditor._rotation_snap
		end

		local delta_rotation = Quaternion(rotation_normal, radians)

		local pivot = self:position()
		local translate_to_origin = Matrix4x4.from_translation(-pivot)
		local apply_delta_rotation = Matrix4x4.from_quaternion(delta_rotation)
		local translate_back_to_origin = Matrix4x4.from_translation(pivot)

		-- FIXME Rotate selected objects
		local objects = LevelEditor._selection:objects()
		for k, v in pairs(objects) do
			local nv, nq, nm = Device.temp_count()
			local start_pose = self._poses_start[k]:unbox()
			local new_pose = Matrix4x4.multiply(start_pose, translate_to_origin)
			new_pose = Matrix4x4.multiply(new_pose, apply_delta_rotation)
			new_pose = Matrix4x4.multiply(new_pose, translate_back_to_origin)
			v:set_local_position(Matrix4x4.translation(new_pose))
			v:set_local_rotation(Matrix4x4.rotation(new_pose))
			Device.set_temp_count(nv, nq, nm)
		end
	end
end

ScaleTool = class(ScaleTool)

function ScaleTool:init()
	-- Data
	self._rotation    = QuaternionBox(Quaternion.identity()) -- Rotation of the gizmo.
	self._position    = Vector3Box(Vector3.zero())           -- Position of the gizmo.
	self._drag_offset = Vector3Box(Vector3.zero())
	self._start_positions = {} -- Initial positions of all selected objects.
	self._start_scales = {}    -- Initial scales of all selected objects.
	self._selected    = nil    -- Set of axes that have been selected.
	self.SCALE_MIN    = 0.01   -- Minimum absolute scale value for any given object.
	-- States
	self._state = "idle"
end

function ScaleTool:position()
	return self._position:unbox()
end

function ScaleTool:rotation()
	return self._rotation:unbox()
end

function ScaleTool:set_position(pos)
	self._position:store(pos)
end

function ScaleTool:set_rotation(rot)
	self._rotation:store(rot)
end

function ScaleTool:x_axis()
	return Quaternion.right(self:rotation())
end

function ScaleTool:y_axis()
	return Quaternion.forward(self:rotation())
end

function ScaleTool:z_axis()
	return Quaternion.up(self:rotation())
end

function ScaleTool:axis_selected()
	return self._selected == "x"
		or self._selected == "y"
		or self._selected == "z"
		or self._selected == "xy"
		or self._selected == "yz"
		or self._selected == "xz"
		or self._selected == "xyz"
end

function ScaleTool:is_idle()
	return self._state == "idle"
end

function ScaleTool:is_scaling()
	return self._state == "scaling"
end

function ScaleTool:set_state(state)
	assert(state == "idle" or state == "scaling")
	self._state = state
end

function ScaleTool:set_pose(pose)
	self._position:store(Matrix4x4.translation(pose))
	self._rotation:store(Matrix4x4.rotation(pose))
end

function ScaleTool:world_pose()
	return Matrix4x4.from_quaternion_translation(self:rotation(), self:position())
end

function ScaleTool:update(dt, x, y)
	local selected = LevelEditor._selection:last_selected_object()
	if not selected then
		return
	end

	local function transform(tm, offset)
		local m = Matrix4x4.copy(tm)
		Matrix4x4.set_translation(m, Matrix4x4.transform(tm, offset))
		return m
	end

	self:set_pose(selected:world_pose())

	local tm = self:world_pose()
	local p = self:position()
	local axis_len = LevelEditor:camera():screen_length_to_world_length(self:position(), Gizmo.size)
	local cam_forward = LevelEditor:camera():forward()
	local cam_to_gizmo = Vector3.normalize(p - LevelEditor:camera():local_position())

	if self:is_idle() then
		-- Select axis
		local pos, dir = LevelEditor:camera():camera_ray(x, y)

		local axis = {
			{ axis_enabled(self:x_axis(), cam_to_gizmo) , 1, Math.ray_obb_intersection(pos, dir, transform(tm, axis_len*Vector3(0.5, 0.0, 0.0)), axis_len*Vector3(0.50, 0.07, 0.07))    },
			{ axis_enabled(self:y_axis(), cam_to_gizmo) , 1, Math.ray_obb_intersection(pos, dir, transform(tm, axis_len*Vector3(0.0, 0.5, 0.0)), axis_len*Vector3(0.07, 0.50, 0.07))    },
			{ axis_enabled(self:z_axis(), cam_to_gizmo) , 1, Math.ray_obb_intersection(pos, dir, transform(tm, axis_len*Vector3(0.0, 0.0, 0.5)), axis_len*Vector3(0.07, 0.07, 0.50))    },
			{ plane_enabled(self:z_axis(), cam_to_gizmo), 1, Math.ray_obb_intersection(pos, dir, transform(tm, axis_len*Vector3(0.25, 0.25, 0   )), axis_len*Vector3(0.25, 0.25, 0.07)) },
			{ plane_enabled(self:x_axis(), cam_to_gizmo), 1, Math.ray_obb_intersection(pos, dir, transform(tm, axis_len*Vector3(0   , 0.25, 0.25)), axis_len*Vector3(0.07, 0.25, 0.25)) },
			{ plane_enabled(self:y_axis(), cam_to_gizmo), 1, Math.ray_obb_intersection(pos, dir, transform(tm, axis_len*Vector3(0.25, 0   , 0.25)), axis_len*Vector3(0.25, 0.07, 0.25)) },
			{ 1                                         , 2, ray_gizmo_ring_intersection(pos, dir, p, axis_len*1.25, cam_forward, axis_len/Gizmo.size)                                  }
		}

		local nearest = nil
		local dist = math.huge
		local prio = math.huge
		local axis_names = { "x", "y", "z", "xy", "yz", "xz", "xyz" }
		for ii, name in ipairs(axis_names) do
			if axis[ii][1] and axis[ii][2] <= prio and axis[ii][3] ~= -1.0 and axis[ii][3] < dist then
				nearest = ii
				dist = axis[ii][3]
				prio = axis[ii][2]
			end
		end
		self._selected = nearest and axis_names[nearest] or nil
	end

	-- Drawing
	local hs = 0.05 -- Axis handle half-size
	local lines = LevelEditor._lines_no_depth
	-- Draw axes.
	DebugLine.add_line(lines, p, p + Matrix4x4.x(tm)*axis_len*(1-2*hs), axis_color(self:x_axis(), cam_to_gizmo, self._selected == "x" and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_line(lines, p, p + Matrix4x4.y(tm)*axis_len*(1-2*hs), axis_color(self:y_axis(), cam_to_gizmo, self._selected == "y" and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_line(lines, p, p + Matrix4x4.z(tm)*axis_len*(1-2*hs), axis_color(self:z_axis(), cam_to_gizmo, self._selected == "z" and Colors.axis_selected() or Colors.axis_z()))
	-- Draw axis handles.
	DebugLine.add_obb(lines, transform(tm, axis_len*Vector3(1-hs, 0   , 0   )), axis_len*Vector3(hs, hs, hs), axis_color(self:x_axis(), cam_to_gizmo, self._selected == "x" and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_obb(lines, transform(tm, axis_len*Vector3(0   , 1-hs, 0   )), axis_len*Vector3(hs, hs, hs), axis_color(self:y_axis(), cam_to_gizmo, self._selected == "y" and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_obb(lines, transform(tm, axis_len*Vector3(0   , 0   , 1-hs)), axis_len*Vector3(hs, hs, hs), axis_color(self:z_axis(), cam_to_gizmo, self._selected == "z" and Colors.axis_selected() or Colors.axis_z()))
	-- Draw plane handles.
	DebugLine.add_line(lines, p + Matrix4x4.x(tm)*axis_len*0.5, p + Matrix4x4.x(tm)*axis_len*0.5 + Matrix4x4.y(tm)*axis_len*0.5, plane_color(self:z_axis(), cam_to_gizmo, self._selected == "xy" and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_line(lines, p + Matrix4x4.y(tm)*axis_len*0.5, p + Matrix4x4.y(tm)*axis_len*0.5 + Matrix4x4.x(tm)*axis_len*0.5, plane_color(self:z_axis(), cam_to_gizmo, self._selected == "xy" and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_line(lines, p + Matrix4x4.y(tm)*axis_len*0.5, p + Matrix4x4.y(tm)*axis_len*0.5 + Matrix4x4.z(tm)*axis_len*0.5, plane_color(self:x_axis(), cam_to_gizmo, self._selected == "yz" and Colors.axis_selected() or Colors.axis_y()))
	DebugLine.add_line(lines, p + Matrix4x4.z(tm)*axis_len*0.5, p + Matrix4x4.z(tm)*axis_len*0.5 + Matrix4x4.y(tm)*axis_len*0.5, plane_color(self:x_axis(), cam_to_gizmo, self._selected == "yz" and Colors.axis_selected() or Colors.axis_z()))
	DebugLine.add_line(lines, p + Matrix4x4.x(tm)*axis_len*0.5, p + Matrix4x4.x(tm)*axis_len*0.5 + Matrix4x4.z(tm)*axis_len*0.5, plane_color(self:y_axis(), cam_to_gizmo, self._selected == "xz" and Colors.axis_selected() or Colors.axis_x()))
	DebugLine.add_line(lines, p + Matrix4x4.z(tm)*axis_len*0.5, p + Matrix4x4.z(tm)*axis_len*0.5 + Matrix4x4.x(tm)*axis_len*0.5, plane_color(self:y_axis(), cam_to_gizmo, self._selected == "xz" and Colors.axis_selected() or Colors.axis_z()))
	-- Draw camera plane handle.
	DebugLine.add_circle(lines, p, axis_len*1.25, cam_forward, self._selected == "xyz" and Colors.axis_selected() or Colors.grid())
end

function ScaleTool:mouse_move(x, y)
	if self:is_idle() then
		LevelEditor.select_tool:mouse_move(x, y)
	elseif self:axis_selected() then
		local end_scale = self:drag_offset(x, y)
		local start_scale = self._drag_offset:unbox()
		local scale_ratio = Vector3(end_scale.x/start_scale.x
			, end_scale.y/start_scale.y
			, end_scale.z/start_scale.z
			)

		-- Apply transformation to all selected objects.
		local selection = LevelEditor._selection:objects()
		for ii, obj in pairs(selection) do
			local nv, nq, nm = Device.temp_count()
			-- Apply scale.
			local obj_scale = self._start_scales[ii]:unbox()
			obj_scale.x = math.max(self.SCALE_MIN, obj_scale.x * scale_ratio.x)
			obj_scale.y = math.max(self.SCALE_MIN, obj_scale.y * scale_ratio.y)
			obj_scale.z = math.max(self.SCALE_MIN, obj_scale.z * scale_ratio.z)
			obj:set_local_scale(LevelEditor:snap(self:world_pose(), obj_scale) or obj_scale)

			-- Apply translation. Selected objects new positions are proportional to
			-- their distance from the gizmo times the scale factor.
			local obj_position = self._start_positions[ii]:unbox()
			local gizmo_position = self:position()
			local gizmo_obj_distance = obj_position - gizmo_position
			gizmo_obj_distance.x = gizmo_obj_distance.x * scale_ratio.x
			gizmo_obj_distance.y = gizmo_obj_distance.y * scale_ratio.y
			gizmo_obj_distance.z = gizmo_obj_distance.z * scale_ratio.z
			local obj_new_position = gizmo_position + gizmo_obj_distance
			obj:set_local_position(LevelEditor:snap(self:world_pose(), obj_new_position) or obj_new_position)
			Device.set_temp_count(nv, nq, nm)
		end
	end
end

function ScaleTool:mouse_down(x, y)
	if self:is_idle() then
		if self:axis_selected() and LevelEditor._selection:last_selected_object() then
			self._drag_offset:store(self:drag_offset(x, y))

			-- Store initial positions and scales for all selected objects.
			local selection = LevelEditor._selection:objects()
			for _, obj in pairs(selection) do
				local nv, nq, nm = Device.temp_count()
				self._start_positions[#self._start_positions + 1] = Vector3Box(obj:local_position())
				self._start_scales[#self._start_scales + 1] = Vector3Box(obj:local_scale())
				Device.set_temp_count(nv, nq, nm)
			end

			self:set_state("scaling")
		else
			LevelEditor.select_tool:mouse_down(x, y)
		end
	end
end

function ScaleTool:mouse_up(x, y)
	if self:is_scaling() then
		LevelEditor._selection:send_move_objects()

		self._drag_offset:store(Vector3(1, 1, 1))
		self._start_positions = {}
		self._start_scales = {}
	else
		LevelEditor.select_tool:mouse_up(x, y)
	end

	self:set_state("idle")
end

function ScaleTool:is_axis_selected(axis)
	return string.find(self._selected, axis)
end

function ScaleTool:drag_axis()
	if self._selected == "x" then return self:x_axis()
	elseif self._selected == "y" then return self:y_axis()
	elseif self._selected == "z" then return self:z_axis()
	else return nil end
end

function ScaleTool:drag_plane()
	local camera_dir = LevelEditor:camera():forward()
	if self._selected == "xy" then return self:position(), self:z_axis()
	elseif self._selected == "yz" then return self:position(), self:x_axis()
	elseif self._selected == "xz" then return self:position(), self:y_axis()
	elseif self._selected == "xyz" then return self:position(), -camera_dir
	else return nil end
end

function ScaleTool:drag_offset(x, y)
	local drag_axis = self:drag_axis()
	local drag_plane = self:drag_plane()
	local pos, dir = LevelEditor:camera():camera_ray(x, y)
	local distance = 1

	if drag_axis ~= nil then
		local _, dist = line_line(pos, pos + dir, self:position(), self:position() + drag_axis)
		distance = dist and math.max(0, dist) or 1
	elseif drag_plane ~= nil then
		local dist = Math.ray_plane_intersection(pos, dir, self:drag_plane())
		if dist ~= -1.0 then
			local point_on_plane = pos + dir*dist
			distance = Vector3.distance(point_on_plane, self:position())
		end
	end

	local scale = Vector3(1, 1, 1)
	for _, a in ipairs{"x", "y", "z"} do
		if self:is_axis_selected(a) then
			if a == "x" then scale.x = distance end
			if a == "y" then scale.y = distance end
			if a == "z" then scale.z = distance end
		end
	end
	return scale
end

LevelEditor = LevelEditor or {}

function LevelEditor:init()
	self._world = Device.create_world()
	World.disable_unit_callbacks(self._world)
	self._pw = World.physics_world(self._world)
	self._rw = World.render_world(self._world)
	self._sg = World.scene_graph(self._world)
	self._lines_no_depth = World.create_debug_line(self._world, false)
	self._lines = World.create_debug_line(self._world, true)
	self._camera = Camera(self._world, World.spawn_unit(self._world, "core/units/camera"))
	self._mouse = { x = 0, y = 0, x_last = 0, y_last = 0, button = { left = false, middle = false, right = false }, wheel = { delta = 0 }}
	self._keyboard = { ctrl = false, shift = false, alt = false }
	self._grid = { size = 1 }
	self._rotation_snap = 15.0 * math.pi / 180.0
	self._objects = {}
	self._selection = Selection()
	self._actor_debug_drawing_enabled = false
	self._show_grid = true
	self._snap_to_grid = false
	self._snap_mode = "relative"
	self._reference_system = "local"
	self._spawn_height = 0.0
	self._screen_gui = World.create_screen_gui(self._world)

	self.select_tool = SelectTool()
	self.place_tool = PlaceTool()
	self.move_tool = MoveTool()
	self.rotate_tool = RotateTool()
	self.scale_tool = ScaleTool()
	self.tool = self.move_tool
	self.debug = false

	-- Adjust camera position and orientation.
	local pos = Vector3(20, -20, 20)
	local zero_pos = Vector3.zero() - pos
	local len = math.abs(Vector3.length(zero_pos))
	local dir = Vector3.normalize(zero_pos)
	self._camera._target_distance = len
	local tr = SceneGraph.instance(self._sg, self._camera:unit())
	SceneGraph.set_local_rotation(self._sg, tr, Quaternion.look(dir))
	SceneGraph.set_local_position(self._sg, tr, pos)
end

function LevelEditor:update(dt)
	World.update(self._world, dt)

	if self._show_grid then
		draw_world_origin_grid(self._lines, 10, self._grid.size)
	end

	self._mouse.dx = self._mouse.x - self._mouse.x_last
	self._mouse.dy = self._mouse.y - self._mouse.y_last
	self._mouse.x_last = self._mouse.x
	self._mouse.y_last = self._mouse.y

	self._camera:mouse_wheel(self._mouse.wheel.delta)
	self._camera:update(dt, self._mouse.x, self._mouse.y, self._mouse.dx, self._mouse.dy)

	self:draw_camera_compass()

	if self._camera:is_idle() then
		self.tool:mouse_move(self._mouse.x, self._mouse.y)
	end
	self.tool:update(dt, self._mouse.x, self._mouse.y)
	World.update_render_transforms(self._world)

	self._mouse.dx = 0
	self._mouse.dy = 0
	self._mouse.wheel.delta = 0

	if self._camera:is_idle() and self.tool == self.place_tool then
		local pos, dir = self._camera:camera_ray(self._mouse.x, self._mouse.y)
		local selected_object, t = raycast(self._objects, pos, dir, false)
		self._spawn_height = selected_object and (pos + dir * t).z or 0
	end

	-- Draw level objects
	for k, v in pairs(self._objects) do
		self._objects[k]:draw()
	end
end

function LevelEditor:render(dt)
	DebugLine.submit(self._lines)
	DebugLine.reset(self._lines)
	DebugLine.submit(self._lines_no_depth)
	DebugLine.reset(self._lines_no_depth)

	Device.render(self._world, self._camera:unit())
end

function LevelEditor:shutdown()
	World.destroy_gui(self._world, self._screen_gui)
	World.destroy_debug_line(self._world, self._lines)
	World.destroy_debug_line(self._world, self._lines_no_depth)
	Device.destroy_world(self._world)
end

function LevelEditor:reset()
	LevelEditor:shutdown()
	LevelEditor:init()
end

function LevelEditor:set_mouse_state(x, y, left, middle, right)
	local resol_x, resol_y = Device.resolution()
	self._mouse.x = x
	self._mouse.y = resol_y - y
	self._mouse.left = left
	self._mouse.middle = middle
	self._mouse.right = right
end

function LevelEditor:mouse_wheel(delta)
	self._mouse.wheel.delta = self._mouse.wheel.delta + delta;
end

function LevelEditor:mouse_down(x, y)
	local resol_x, resol_y = Device.resolution()
	if self._camera:is_idle() then
		self.tool:mouse_down(x, resol_y - y)
	end
end

function LevelEditor:mouse_up(x, y)
	local resol_x, resol_y = Device.resolution()
	if self._camera:is_idle() then
		self.tool:mouse_up(x, resol_y - y)
	end
end

function LevelEditor:key_down(key)
	if (key == "w") then self._keyboard.wkey = true end
	if (key == "a") then self._keyboard.akey = true end
	if (key == "s") then self._keyboard.skey = true end
	if (key == "d") then self._keyboard.dkey = true end
	if (key == "ctrl_left") then self._keyboard.ctrl = true end
	if (key == "shift_left") then self._keyboard.shift = true end
	if (key == "alt_left") then self._keyboard.alt = true end
end

function LevelEditor:key_up(key)
	if (key == "w") then self._keyboard.wkey = false end
	if (key == "a") then self._keyboard.akey = false end
	if (key == "s") then self._keyboard.skey = false end
	if (key == "d") then self._keyboard.dkey = false end
	if (key == "ctrl_left") then self._keyboard.ctrl = false end
	if (key == "shift_left") then self._keyboard.shift = false end
	if (key == "alt_left") then self._keyboard.alt = false end
end

function LevelEditor:camera()
	return self._camera
end

function LevelEditor:set_tool(tool)
	if self.tool == tool then
		return
	end

	if self.tool.on_leave ~= nil then
		self.tool:on_leave()
	end

	self.tool = tool

	if self.tool.on_enter ~= nil then
		self.tool:on_enter()
	end
end

function LevelEditor:multiple_selection_enabled()
	return self._keyboard.shift
end

function LevelEditor:snap_to_grid_enabled()
	return self._snap_to_grid ~= self._keyboard.ctrl
end

function LevelEditor:rotation_snap_enabled()
	return self._snap_to_grid ~= self._keyboard.ctrl
end

function LevelEditor:enable_show_grid(enabled)
	self._show_grid = enabled
end

function LevelEditor:enable_snap_to_grid(enabled)
	self._snap_to_grid = enabled
end

function LevelEditor:enable_debug_render_world(enabled)
	RenderWorld.enable_debug_drawing(self._rw, enabled)
end

function LevelEditor:enable_debug_physics_world(enabled)
	PhysicsWorld.enable_debug_drawing(self._pw, enabled)
end

function LevelEditor:enable_actor_debug_drawing(enabled)
	self._actor_debug_drawing_enabled = enabled
end

function LevelEditor:set_snap_mode(mode)
	assert(mode == "absolute" or mode == "relative")
	self._snap_mode = mode
end

function LevelEditor:set_reference_system(system)
	assert(system == "local" or system == "world")
	self._reference_system = system
end

function LevelEditor:set_grid_size(size)
	self._grid.size = size
end

function LevelEditor:set_rotation_snap(angle)
	self._rotation_snap = angle
end

function LevelEditor:grid_pose(tm)
	local pose = Matrix4x4.copy(tm)
	if self._snap_mode == "absolute" then
		Matrix4x4.set_translation(pose, Vector3.zero())
	end
	return pose
end

function LevelEditor:snap(grid_tm, pos)
	local grid_pose = LevelEditor:grid_pose(grid_tm)

	if not self:snap_to_grid_enabled() then
		return nil
	end

	return snap_vector(grid_pose, pos, LevelEditor._grid.size)
end

function LevelEditor:find_spawn_point(x, y)
	local pos, dir = self._camera:camera_ray(x, y)
	local spawn_height = LevelEditor._spawn_height
	local point = Vector3(0, 0, spawn_height)
	local normal = Vector3.up()
	local t = Math.ray_plane_intersection(pos, dir, point, normal)
	local target = t == -1.0 and point or pos + dir * t
	local result = LevelEditor:snap(Matrix4x4.identity(), target) or target
	if self.debug then
		-- Debug
		DebugLine.add_sphere(self._lines_no_depth
			, target
			, 0.1
			, Color4.green()
			)
		DebugLine.add_sphere(self._lines_no_depth
			, result
			, 0.1
			, Color4.red()
			)
	end
	return result
end

function LevelEditor:draw_grid(tm, center, size, axis)
	local color = self:snap_to_grid_enabled() and Colors.grid() or Colors.grid_disabled()
	draw_grid(self._lines, tm, center, size, axis, color)
end

function LevelEditor:spawn_unit(id, name, pos)
	local unit = World.spawn_unit(self._world, name, pos)
	local unit_box = UnitBox(self._world, id, unit, name)
	self._objects[id] = unit_box
	return unit_box
end

function LevelEditor:spawn_unit_at(id, name, px, py, pz)
	local nv, nq, nm = Device.temp_count()
	local unit_box = self:spawn_unit(id, name, Vector3(px, py, pz))
	Device.set_temp_count(nv, nq, nm)
	return unit_box
end

function LevelEditor:spawn_empty_unit(id)
	local unit = World.spawn_empty_unit(self._world)
	local unit_box = UnitBox(self._world, id, unit, nil)
	self._objects[id] = unit_box
	return unit_box
end

function LevelEditor:spawn_skydome(name)
	World.spawn_skydome(self._world, name)
end

function LevelEditor:spawn_sound(id, name, pos, rot, range, volume, loop)
	local sound = SoundObject(self._world, id, name, range, volume, loop)
	sound:set_local_position(pos)
	sound:set_local_rotation(rot)
	self._objects[id] = sound
	return sound
end

function LevelEditor:spawn_sound_at(id, name, px, py, pz, rx, ry, rz, rw, range, volume, loop)
	local nv, nq, nm = Device.temp_count()
	local sound = self:spawn_sound(id
		, name
		, Vector3(px, py, pz)
		, Quaternion.from_elements(rx, ry, rz, rw)
		, range
		, volume
		, loop
		)
	Device.set_temp_count(nv, nq, nm)
	return sound
end

function LevelEditor:add_transform_component(id, component_id, px, py, pz, rx, ry, rz, rw, sx, sy, sz)
	local nv, nq, nm = Device.temp_count()
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if SceneGraph.instance(self._sg, unit_id) == nil then
		SceneGraph.create(self._sg
			, unit_id
			, Vector3(px, py, pz)
			, Quaternion.from_elements(rx, ry, rz, rw)
			, Vector3(sx, sy, sz)
			)
	end
	Device.set_temp_count(nv, nq, nm)
end

function LevelEditor:add_camera_component(id, component_id, projection, fov, far_range, near_range, orthographic_size)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id();
	if World.camera_instance(self._world, unit_id) ~= nil then return end
	local camera = World.camera_create(self._world, unit_id, projection, fov, far_range, near_range)
	World.camera_set_orthographic_size(self._world, camera, orthographic_size)
end

function LevelEditor:add_mesh_component(id, component_id, mesh_resource, geometry_name, visible, cast_shadows, render_layer)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.mesh_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.mesh_create(self._rw, unit_id, mesh_resource, geometry_name, "core/components/noop", visible)
	unit_box:set_mesh(mesh_resource, geometry_name, visible, cast_shadows, render_layer)
end

function LevelEditor:add_sprite_component(id, component_id, sprite_resource, material_resource, layer, depth, visible, flip_x, flip_y)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id();
	if RenderWorld.sprite_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.sprite_create(self._rw, unit_id, sprite_resource, material_resource, layer, depth, visible)
	unit_box:set_sprite(sprite_resource, material_resource, layer, depth, visible, flip_x, flip_y)
end

function LevelEditor:add_light_component(id, component_id, type, range, intensity, spot_angle, cr, cg, cb, shadow_bias, shadow_bias_normal, cast_shadows, cookie, cookie_scale, cookie_x, cookie_y)
	local nv, nq, nm = Device.temp_count()
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	local light = RenderWorld.light_instance(self._rw, unit_id)
	if light == nil then
		RenderWorld.light_create(self._rw, unit_id, type, range, intensity, spot_angle, Vector3(cr, cg, cb))
		light = RenderWorld.light_instance(self._rw, unit_id)
	end
	RenderWorld.light_set_shadow_bias(self._rw, light, shadow_bias, shadow_bias_normal)
	Device.set_temp_count(nv, nq, nm)
end

function LevelEditor:add_animation_state_machine_component(id, component_id, state_machine_resource)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	local animation_state_machine = World.animation_state_machine(self._world)
	if AnimationStateMachine.instance(animation_state_machine, unit_id) ~= nil then return end
	AnimationStateMachine.create(animation_state_machine, unit_id, state_machine_resource)
	unit_box:invalidate_obb()
end

function LevelEditor:add_mover_component(id, component_id, height, radius, max_slope_angle, filter)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if PhysicsWorld.mover_instance(self._pw, unit_id, height, radius, max_slope_angle, filter) ~= nil then return end
	PhysicsWorld.mover_create(self._pw, unit_id, height, radius, max_slope_angle, filter)
end

function LevelEditor:add_actor_component(id, component_id, shape
	, px, py, pz
	, rx, ry, rz, rw
	, hx, hy, hz
	, radius, height
	, mesh_resource, geometry
	)
	local unit_id = self._objects[id]:unit_id()
	local actor = PhysicsWorld.actor_instance(self._pw, unit_id)
	local nv, nq, nm = Device.temp_count()
	local position = Vector3(px, py, pz)
	local rotation = Quaternion.from_elements(rx, ry, rz, rw)
	local half_extents = Vector3(hx, hy, hz)
	if actor then
		PhysicsWorld.actor_set_collider_params(self._pw, actor, {
			shape = shape,
			position = position,
			rotation = rotation,
			half_extents = half_extents,
			radius = radius,
			height = height,
			mesh_resource = mesh_resource,
			geometry = geometry
		})
	elseif shape == "sphere" then
		PhysicsWorld.actor_create_sphere(self._pw, unit_id, radius, position, rotation)
	elseif shape == "capsule" then
		PhysicsWorld.actor_create_capsule(self._pw, unit_id, radius, height, position, rotation)
	elseif shape == "box" then
		PhysicsWorld.actor_create_box(self._pw, unit_id, half_extents, position, rotation)
	elseif shape == "convex_hull" or shape == "mesh" then
		actor = PhysicsWorld.actor_create_box(self._pw, unit_id, Vector3(0.5, 0.5, 0.5), position, rotation)
		PhysicsWorld.actor_set_collider_params(self._pw, actor, {
			shape = shape,
			position = position,
			rotation = rotation,
			mesh_resource = mesh_resource,
			geometry = geometry
		})
	end
	self._objects[id]:freeze()
	Device.set_temp_count(nv, nq, nm)
end

function LevelEditor:add_joint_component(id
	, component_id
	, joint_type
	, px, py, pz
	, rx, ry, rz, rw
	, other_actor_unit_id
	, opx, opy, opz
	, orx, ory, orz, orw
	, enable_collisions
	)
	local nv, nq, nm = Device.temp_count()
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	local actor = nil
	if PhysicsWorld.joint_instance(self._pw, unit_id) == nil then
		actor = PhysicsWorld.actor_instance(self._pw, unit_id)
	end

	local other_actor = nil
	local can_create = actor ~= nil
	if can_create and other_actor_unit_id ~= nil then
		local other_actor_unit_box = self._objects[other_actor_unit_id]
		can_create = other_actor_unit_box ~= nil
		if can_create then
			other_actor = PhysicsWorld.actor_instance(self._pw, other_actor_unit_box:unit_id())
			can_create = other_actor ~= nil
		end
	end

	if can_create then
		local jt = nil
		if joint_type == "fixed_joint" then
			jt = JointType.FIXED
		elseif joint_type == "hinge_joint" then
			jt = JointType.HINGE
		elseif joint_type == "spherical_joint" then
			jt = JointType.SPHERICAL
		elseif joint_type == "limb_joint" then
			jt = JointType.LIMB
		elseif joint_type == "spring_joint" then
			jt = JointType.SPRING
		elseif joint_type == "d6_joint" then
			jt = JointType.D6
		else
			assert(false)
		end

		if joint_type == "fixed_joint" then
			if other_actor ~= nil then
				local actor_world_pose = PhysicsWorld.actor_world_pose(self._pw, actor)
				local other_actor_world_pose = PhysicsWorld.actor_world_pose(self._pw, other_actor)
				PhysicsWorld.joint_create(self._pw
					, jt
					, actor
					, Matrix4x4.identity()
					, other_actor
					, Matrix4x4.multiply(Matrix4x4.invert(other_actor_world_pose), actor_world_pose)
					, enable_collisions
					)
			else
				PhysicsWorld.joint_create(self._pw
					, jt
					, actor
					, Matrix4x4.identity()
					, other_actor
					, PhysicsWorld.actor_world_pose(self._pw, actor)
					, enable_collisions
					)
			end
		else
			local pose = Matrix4x4.from_quaternion_translation(Quaternion.from_elements(rx, ry, rz, rw)
				, Vector3(px, py, pz)
				)
			local other_pose = Matrix4x4.from_quaternion_translation(Quaternion.from_elements(orx, ory, orz, orw)
				, Vector3(opx, opy, opz)
				)
			PhysicsWorld.joint_create(self._pw, jt, actor, pose, other_actor, other_pose, enable_collisions)
		end
	end

	Device.set_temp_count(nv, nq, nm)
end

function LevelEditor:add_lod_group_component(id, component_id, level, mode, mesh_renderer_ids, screen_sizes)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	local lod_group = RenderWorld.lod_group_instance(self._rw, unit_id)

	local mesh_units = {}
	for i = 1, #mesh_renderer_ids do
		local mesh_renderer_id = mesh_renderer_ids[i]
		if mesh_renderer_id ~= "00000000-0000-0000-0000-000000000000" then
			local mesh_unit_box = self._objects[mesh_renderer_id]
			if mesh_unit_box == nil then
				return
			end

			mesh_units[i] = mesh_unit_box:unit_id()
		else
			mesh_units[i] = false
		end
	end

	if lod_group ~= nil then
		RenderWorld.lod_group_destroy(self._rw, lod_group)
	end

	RenderWorld.lod_group_create(self._rw, unit_id, level, mode, mesh_units, screen_sizes)
end

function LevelEditor:add_fog_component(id, component_id)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.fog_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.fog_create(self._rw, unit_id)
end

function LevelEditor:add_global_lighting_component(id, component_id)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.global_lighting_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.global_lighting_create(self._rw, unit_id)
end

function LevelEditor:add_bloom_component(id, component_id)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.bloom_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.bloom_create(self._rw, unit_id)
end

function LevelEditor:add_color_grading_component(id, component_id)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.color_grading_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.color_grading_create(self._rw, unit_id)
end

function LevelEditor:add_tonemap_component(id, component_id)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.tonemap_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.tonemap_create(self._rw, unit_id)
end

function LevelEditor:add_vignette_component(id, component_id)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()
	if RenderWorld.vignette_instance(self._rw, unit_id) ~= nil then return end
	RenderWorld.vignette_create(self._rw, unit_id)
end

function LevelEditor:unit_destroy_component_type(id, component_type)
	local unit_box = self._objects[id]
	local unit_id = unit_box:unit_id()

	if component_type == "transform" then
		local inst = SceneGraph.instance(self._sg, unit_id)
		if inst then SceneGraph.destroy(self._sg, inst) end
	elseif component_type == "camera" then
		local inst = World.camera_instance(self._world, unit_id)
		if inst then World.camera_destroy(self._world, inst) end
	elseif component_type == "mesh_renderer" then
		local inst = RenderWorld.mesh_instance(self._rw, unit_id)
		if inst then RenderWorld.mesh_destroy(self._rw, inst) end
	elseif component_type == "sprite_renderer" then
		local inst = RenderWorld.sprite_instance(self._rw, unit_id)
		if inst then RenderWorld.sprite_destroy(self._rw, inst) end
	elseif component_type == "light" then
		local inst = RenderWorld.light_instance(self._rw, unit_id)
		if inst then RenderWorld.light_destroy(self._rw, inst) end
	elseif component_type == "decal" then
		local inst = RenderWorld.decal_instance(self._rw, unit_id)
		if inst then
			RenderWorld.decal_destroy(self._rw, inst)
			unit_box:invalidate_obb()
		end
	elseif component_type == "fog" then
		local inst = RenderWorld.fog_instance(self._rw, unit_id)
		if inst then RenderWorld.fog_destroy(self._rw, inst) end
	elseif component_type == "global_lighting" then
		local inst = RenderWorld.global_lighting_instance(self._rw, unit_id)
		if inst then RenderWorld.global_lighting_destroy(self._rw, inst) end
	elseif component_type == "bloom" then
		local inst = RenderWorld.bloom_instance(self._rw, unit_id)
		if inst then RenderWorld.bloom_destroy(self._rw, inst) end
	elseif component_type == "color_grading" then
		local inst = RenderWorld.color_grading_instance(self._rw, unit_id)
		if inst then RenderWorld.color_grading_destroy(self._rw, inst) end
	elseif component_type == "tonemap" then
		local inst = RenderWorld.tonemap_instance(self._rw, unit_id)
		if inst then RenderWorld.tonemap_destroy(self._rw, inst) end
	elseif component_type == "vignette" then
		local inst = RenderWorld.vignette_instance(self._rw, unit_id)
		if inst then RenderWorld.vignette_destroy(self._rw, inst) end
	elseif component_type == "script" then
		-- Nothing to do.
	elseif component_type == "collider" then
		local actor = PhysicsWorld.actor_instance(self._pw, unit_id)
		if actor then PhysicsWorld.actor_destroy(self._pw, actor) end
	elseif component_type == "actor" then
		local actor = PhysicsWorld.actor_instance(self._pw, unit_id)
		if actor then PhysicsWorld.actor_destroy(self._pw, actor) end
	elseif component_type == "mover" then
		local inst = PhysicsWorld.mover_instance(self._pw, unit_id)
		if inst then PhysicsWorld.mover_destroy(self._pw, inst) end
	elseif component_type == "joint"
		or component_type == "fixed_joint"
		or component_type == "hinge_joint"
		or component_type == "spring_joint"
		or component_type == "spherical_joint"
		or component_type == "d6_joint"
		or component_type == "limb_joint" then
		local inst = PhysicsWorld.joint_instance(self._pw, unit_id)
		if inst then PhysicsWorld.joint_destroy(self._pw, inst) end
	elseif component_type == "lod_group" then
		local inst = RenderWorld.lod_group_instance(self._rw, unit_id)
		if inst then RenderWorld.lod_group_destroy(self._rw, inst) end
	elseif component_type == "animation_state_machine" then
		-- Nothing to do.
	else
		assert(false)
	end
end

function LevelEditor:move_object(id, px, py, pz, rx, ry, rz, rw, sx, sy, sz)
	local nv, nq, nm = Device.temp_count()
	local unit_box = self._objects[id]
	unit_box:set_local_position(Vector3(px, py, pz))
	unit_box:set_local_rotation(Quaternion.from_elements(rx, ry, rz, rw))
	unit_box:set_local_scale(Vector3(sx, sy, sz))
	Device.set_temp_count(nv, nq, nm)
end

function LevelEditor:set_object_hidden(id, hidden)
	local obj = self._objects[id]
	obj:set_hidden(hidden)

	if hidden and self._selection:has(id) then
		self._selection:remove(id)
	end
end

function LevelEditor:set_object_selectable(id, selectable)
	local obj = self._objects[id]
	obj:set_selectable(selectable)

	if not selectable and self._selection:has(id) then
		self._selection:remove(id)
	end
end

function LevelEditor:set_placeable(placeable_type, name)
	self.place_tool:set_placeable(placeable_type, name)
end

function LevelEditor:destroy(id)
	local object = self._objects[id]
	if object == nil then return end
	if UnitManager.alive(object:unit_id()) then
		object:destroy()
	end
	self._objects[id] = nil
	self._selection:remove(id)
	self._selection:send()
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

function LevelEditor:align_to_camera_view()
	local selected = self._selection:last_selected_object()
	if not selected or not selected:is_spatial() then
		return
	end

	local camera_pose = self._camera:local_pose()
	local target_pose = camera_pose
	if selected:is_light() or selected:is_decal() then
		target_pose = Matrix4x4.from_axes(Matrix4x4.x(camera_pose)
			, Matrix4x4.z(camera_pose)
			, -Matrix4x4.y(camera_pose)
			, Matrix4x4.translation(camera_pose)
			)
	end

	local anchor_pose = Matrix4x4.from_quaternion_translation(selected:local_rotation(), selected:local_position())
	local delta_pose = Matrix4x4.multiply(Matrix4x4.invert(anchor_pose), target_pose)

	local objects = self._selection:objects()
	for _, obj in pairs(objects) do
		if obj:is_spatial() then
			local nv, nq, nm = Device.temp_count()
			local object_pose = Matrix4x4.from_quaternion_translation(obj:local_rotation(), obj:local_position())
			local new_pose = Matrix4x4.multiply(object_pose, delta_pose)
			obj:set_local_position(Matrix4x4.translation(new_pose))
			obj:set_local_rotation(Matrix4x4.rotation(new_pose))
			Device.set_temp_count(nv, nq, nm)
		end
	end

	self._selection:send_move_objects()
end

function LevelEditor:frame_objects(ids, direction)
	local num_objects = #ids

	if num_objects == 0 then
		return
	end

	-- Compute AABB from OBB.
	local obb_tm, obb_he = self._objects[ids[1]]:obb()
	if Vector3.equal(obb_he, Vector3.zero()) then
		obb_he = Vector3(0.5, 0.5, 0.5)
	end

	local v0, v1, v2, v3, v4, v5, v6, v7 = Math.obb_vertices(obb_tm, obb_he)

	local aabb_center = Vector3.zero()
	local aabb_min = v0
	local aabb_max = v0

	aabb_min = Vector3.min(aabb_min, v1)
	aabb_min = Vector3.min(aabb_min, v2)
	aabb_min = Vector3.min(aabb_min, v3)
	aabb_min = Vector3.min(aabb_min, v4)
	aabb_min = Vector3.min(aabb_min, v5)
	aabb_min = Vector3.min(aabb_min, v6)
	aabb_min = Vector3.min(aabb_min, v7)

	aabb_max = Vector3.max(aabb_max, v1)
	aabb_max = Vector3.max(aabb_max, v2)
	aabb_max = Vector3.max(aabb_max, v3)
	aabb_max = Vector3.max(aabb_max, v4)
	aabb_max = Vector3.max(aabb_max, v5)
	aabb_max = Vector3.max(aabb_max, v6)
	aabb_max = Vector3.max(aabb_max, v7)

	for i = 2, num_objects do
		local nv, nq, nm = Device.temp_count()
		obb_tm, obb_he = self._objects[ids[i]]:obb()
		if Vector3.equal(obb_he, Vector3.zero()) then
			obb_he = Vector3(0.5, 0.5, 0.5)
		end

		v0, v1, v2, v3, v4, v5, v6, v7 = Math.obb_vertices(obb_tm, obb_he)

		aabb_min = Vector3.min(aabb_min, v1)
		aabb_min = Vector3.min(aabb_min, v2)
		aabb_min = Vector3.min(aabb_min, v3)
		aabb_min = Vector3.min(aabb_min, v4)
		aabb_min = Vector3.min(aabb_min, v5)
		aabb_min = Vector3.min(aabb_min, v6)
		aabb_min = Vector3.min(aabb_min, v7)

		aabb_max = Vector3.max(aabb_max, v1)
		aabb_max = Vector3.max(aabb_max, v2)
		aabb_max = Vector3.max(aabb_max, v3)
		aabb_max = Vector3.max(aabb_max, v4)
		aabb_max = Vector3.max(aabb_max, v5)
		aabb_max = Vector3.max(aabb_max, v6)
		aabb_max = Vector3.max(aabb_max, v7)
		Device.set_temp_count(nv, nq, nm)
	end

	aabb_center = Vector3.multiply(aabb_max + aabb_min, 0.5)
	obb_tm, obb_he = Matrix4x4.from_translation(aabb_center), aabb_max - aabb_center

	if direction == "objects_to_camera" then
		local obb_radius = Vector3.distance(aabb_center, aabb_center + obb_he)
		local camera_pose = self._camera:local_pose()
		local camera_position = Matrix4x4.translation(camera_pose)
		local camera_forward = Matrix4x4.y(camera_pose)
		local camera_target_distance = obb_radius*3
		local target_position = camera_position + camera_forward*camera_target_distance
		local delta = target_position - aabb_center

		for _, id in pairs(ids) do
			local nv, nq, nm = Device.temp_count()
			local obj = self._objects[id]
			if obj:is_spatial() then
				obj:set_local_position(obj:local_position() + delta)
			end
			Device.set_temp_count(nv, nq, nm)
		end

		self._selection:send_move_objects()
		self._camera._target_distance = camera_target_distance
		self._camera:send_state()
	else
		self._camera:frame_obb(obb_tm, obb_he)
	end
end

function LevelEditor:draw_camera_compass()
	-- Draw origin axes.
	local camera = self._camera:camera()
	local camera_pose = self._camera:local_pose()
	local camera_position = Matrix4x4.translation(camera_pose)
	local camera_forward = Matrix4x4.y(camera_pose)
	local axis_len = 40
	local axis_tip_radius = 8
	local gizmo_margin_right = 8
	local len = self._camera:screen_length_to_world_length(camera_position + camera_forward, axis_len)
	local x_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward + len*Vector3(1, 0, 0))
	local y_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward + len*Vector3(0, 1, 0))
	local z_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward + len*Vector3(0, 0, 1))
	local o_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward)
	local neg_x_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward + len*Vector3(-1, 0, 0))
	local neg_y_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward + len*Vector3(0, -1, 0))
	local neg_z_screen = World.camera_world_to_screen(self._world, camera, camera_position + camera_forward + len*Vector3(0, 0, -1))
	local resol_x, resol_y = Device.resolution()
	local gizmo_origin_x = resol_x * 0.5 - (axis_len + axis_tip_radius + gizmo_margin_right)
	local gizmo_origin_y = resol_y * 0.5 - (axis_len + axis_tip_radius + gizmo_margin_right)
	local screen_translation = Vector2(gizmo_origin_x, gizmo_origin_y)

	local x_axis_alpha = math.max(0.6, 1 - (1 + Vector3.dot(Vector3(1, 0, 0), camera_forward)) * 0.5)
	local y_axis_alpha = math.max(0.6, 1 - (1 + Vector3.dot(Vector3(0, 1, 0), camera_forward)) * 0.5)
	local z_axis_alpha = math.max(0.6, 1 - (1 + Vector3.dot(Vector3(0, 0, 1), camera_forward)) * 0.5)
	local neg_x_axis_alpha = math.max(0.4, 1 - (1 + Vector3.dot(Vector3(-1, 0, 0), camera_forward)) * 0.5)
	local neg_y_axis_alpha = math.max(0.4, 1 - (1 + Vector3.dot(Vector3(0, -1, 0), camera_forward)) * 0.5)
	local neg_z_axis_alpha = math.max(0.4, 1 - (1 + Vector3.dot(Vector3(0, 0, -1), camera_forward)) * 0.5)

	function draw_circle(gui, center, radius, color)
		local segments = 36
		for i=1,segments do
			local nv, nq, nm = Device.temp_count()
			local x0 = math.cos(2 * math.pi * ((i - 1) / segments)) * radius
			local y0 = math.sin(2 * math.pi * ((i - 1) / segments)) * radius
			local x1 = math.cos(2 * math.pi * ((i - 0) / segments)) * radius
			local y1 = math.sin(2 * math.pi * ((i - 0) / segments)) * radius

			Gui.triangle(gui
				, center
				, center + Vector2(x0, y0)
				, center + Vector2(x1, y1)
				, color
				, center.z
				)
			Device.set_temp_count(nv, nq, nm)
		end
	end

	local x_axis_color = Color4.lerp_alpha(Colors.axis_x(), x_axis_alpha)
	local y_axis_color = Color4.lerp_alpha(Colors.axis_y(), y_axis_alpha)
	local z_axis_color = Color4.lerp_alpha(Colors.axis_z(), z_axis_alpha)
	local neg_x_axis_color = Color4.lerp_alpha(Colors.axis_x(), neg_x_axis_alpha)
	local neg_y_axis_color = Color4.lerp_alpha(Colors.axis_y(), neg_y_axis_alpha)
	local neg_z_axis_color = Color4.lerp_alpha(Colors.axis_z(), neg_z_axis_alpha)

	-- Draw tips.
	draw_circle(self._screen_gui, x_screen + screen_translation, axis_tip_radius, x_axis_color)
	draw_circle(self._screen_gui, y_screen + screen_translation, axis_tip_radius, y_axis_color)
	draw_circle(self._screen_gui, z_screen + screen_translation, axis_tip_radius, z_axis_color)
	draw_circle(self._screen_gui, neg_x_screen + screen_translation, axis_tip_radius, neg_x_axis_color)
	draw_circle(self._screen_gui, neg_y_screen + screen_translation, axis_tip_radius, neg_y_axis_color)
	draw_circle(self._screen_gui, neg_z_screen + screen_translation, axis_tip_radius, neg_z_axis_color)

	function draw_segment(gui, a, b, depth, color)
		local thickness = 1
		local ab_segment = a - b
		local ab_normal = Vector3.normalize(Vector2(ab_segment.y, -ab_segment.x))

		-- Draw segment top-half.
		Gui.triangle(gui
			, a + ab_normal * thickness
			, a - ab_normal * thickness
			, b + ab_normal * thickness
			, color
			, depth
			)
		-- Draw segment bottom-half.
		Gui.triangle(gui
			, a - ab_normal * thickness
			, b - ab_normal * thickness
			, b + ab_normal * thickness
			, color
			, depth
			)
	end

	-- Draw axes.
	draw_segment(self._screen_gui
		, o_screen + screen_translation
		, x_screen + screen_translation + Vector3.normalize(o_screen - x_screen) * axis_tip_radius
		, x_screen.z
		, x_axis_color
		)
	draw_segment(self._screen_gui
		, o_screen + screen_translation
		, y_screen + screen_translation + Vector3.normalize(o_screen - y_screen) * axis_tip_radius
		, y_screen.z
		, y_axis_color
		)
	draw_segment(self._screen_gui
		, o_screen + screen_translation
		, z_screen + screen_translation + Vector3.normalize(o_screen - z_screen) * axis_tip_radius
		, z_screen.z
		, z_axis_color
		)

	-- Draw labels.
	Gui.text(self._screen_gui
		, x_screen + screen_translation - Vector2(axis_tip_radius * 0.5, axis_tip_radius * 0.5)
		, 14
		, "X"
		, "core/game/hud/debug"
		, "core/game/hud/debug"
		, Color4.black()
		)
	Gui.text(self._screen_gui
		, y_screen + screen_translation - Vector2(axis_tip_radius * 0.5, axis_tip_radius * 0.5)
		, 14
		, "Y"
		, "core/game/hud/debug"
		, "core/game/hud/debug"
		, Color4.black()
		)
	Gui.text(self._screen_gui
		, z_screen + screen_translation - Vector2(axis_tip_radius * 0.5, axis_tip_radius * 0.5)
		, 14
		, "Z"
		, "core/game/hud/debug"
		, "core/game/hud/debug"
		, Color4.black()
		)
end
