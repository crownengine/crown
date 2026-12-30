-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/lua/class"

UnitUtils = UnitUtils or {}

function UnitUtils.collect_children(scene_graph, unit_id, children)
	local transform = SceneGraph.instance(scene_graph, unit_id)
	if transform == nil then return end

	local cur_child = SceneGraph.first_child(scene_graph, transform)
	while cur_child ~= nil do
		local child_id = SceneGraph.owner(scene_graph, cur_child)
		UnitUtils.collect_children(scene_graph, child_id, children)
		cur_child = SceneGraph.next_sibling(scene_graph, cur_child)
	end

	table.insert(children, unit_id)
end

function UnitUtils.freeze(world, unit_id)
	local physics_world = World.physics_world(world)
	local scene_graph = World.scene_graph(world)
	local children = {}
	UnitUtils.collect_children(scene_graph, unit_id, children)

	for _, child_id in ipairs(children) do
		local actor = PhysicsWorld.actor_instance(physics_world, child_id)
		if actor ~= nil then
			PhysicsWorld.actor_set_kinematic(physics_world, actor, true)
			PhysicsWorld.actor_disable_collision(physics_world, actor)
		end
	end
end

function UnitUtils.destroy_tree(world, unit_id)
	World.destroy_unit(world, unit_id)
end

UnitBox = class(UnitBox)

local UNITBOX_EXACT_TREE_LIMIT = 1024

function UnitBox:init(world, id, unit_id, prefab)
	self._world = world
	self._id = id
	self._unit_id = unit_id
	self._prefab = prefab
	self._selected = false
	self._hidden = false
	self._selectable = true
	self._mesh_visible = true
	self._sprite_visible = true
	self._decal_visible = true
	self._obb = { pose = Matrix4x4Box(), half_extents = Vector3Box(), dirty = true }
	self._children = nil

	self:freeze()
end

function UnitBox:invalidate_obb()
	self._obb.dirty = true
end

function UnitBox:invalidate_children()
	self._children = nil
	self:invalidate_obb()
end

function UnitBox:children()
	if self._children == nil then
		self._children = {}
		UnitUtils.collect_children(World.scene_graph(self._world), self._unit_id, self._children)
	end

	return self._children
end

function UnitBox:uses_bounds_proxy()
	return #self:children() > UNITBOX_EXACT_TREE_LIMIT
end

function UnitBox:freeze()
	UnitUtils.freeze(self._world, self._unit_id)
end

function UnitBox:id()
	return self._id
end

function UnitBox:prefab()
	return self._prefab
end

function UnitBox:is_light()
	return self._prefab == "core/units/light"
end

function UnitBox:is_decal()
	return self._prefab == "core/units/decal"
end

function UnitBox:unit_id()
	return self._unit_id
end

function UnitBox:destroy()
	UnitUtils.destroy_tree(self._world, self._unit_id)
end

function UnitBox:is_spatial()
	return SceneGraph.instance(World.scene_graph(self._world), self._unit_id) ~= nil
end

function UnitBox:is_selectable()
	return self._selectable and not self._hidden
end

function UnitBox:set_selectable(selectable)
	self._selectable = selectable
	if not selectable then
		self:on_selected(false)
	end
end

function UnitBox:set_hidden(hidden)
	if self._hidden == hidden then
		return
	end

	self._hidden = hidden
	if hidden then
		self:on_selected(false)
	end

	local render_world = World.render_world(self._world)
	for _, child_id in ipairs(self:children()) do
		local mesh = RenderWorld.mesh_instance(render_world, child_id)
		if mesh then
			local visible = child_id ~= self._unit_id or self._mesh_visible
			RenderWorld.mesh_set_visible(render_world, mesh, visible and not self._hidden)
		end

		local sprite = RenderWorld.sprite_instance(render_world, child_id)
		if sprite then
			local visible = child_id ~= self._unit_id or self._sprite_visible
			RenderWorld.sprite_set_visible(render_world, sprite, visible and not self._hidden)
		end

		local decal = RenderWorld.decal_instance(render_world, child_id)
		if decal then
			local visible = child_id ~= self._unit_id or self._decal_visible
			RenderWorld.decal_set_visible(render_world, decal, visible and not self._hidden)
		end
	end
end

function UnitBox:local_position()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.local_position(scene_graph, tr) or Vector3.zero()
end

function UnitBox:local_rotation()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.local_rotation(scene_graph, tr) or Quaternion.identity()
end

function UnitBox:local_scale()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.local_scale(scene_graph, tr) or Vector3(1, 1, 1)
end

function UnitBox:local_pose()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.local_pose(scene_graph, tr) or Matrix4x4.identity()
end

function UnitBox:world_position()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.world_position(scene_graph, tr) or Vector3.zero()
end

function UnitBox:world_rotation()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.world_rotation(scene_graph, tr) or Quaternion.identity()
end

function UnitBox:world_scale()
	return Vector3(1, 1, 1)
end

function UnitBox:world_pose()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	return tr and SceneGraph.world_pose(scene_graph, tr) or Matrix4x4.identity()
end

function UnitBox:set_local_position(pos)
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	if tr then
		SceneGraph.set_local_position(scene_graph, tr, pos)
		self:invalidate_obb()
	end

	local physics_world = World.physics_world(self._world)
	local mover = PhysicsWorld.mover_instance(physics_world, self._unit_id)
	if mover then
		local world_position = SceneGraph.world_position(scene_graph, tr)
		PhysicsWorld.mover_set_position(physics_world, mover, world_position)
	end
end

function UnitBox:set_local_rotation(rot)
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	if tr then
		SceneGraph.set_local_rotation(scene_graph, tr, rot)
		self:invalidate_obb()
	end
end

function UnitBox:set_local_scale(scale)
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	if tr then
		SceneGraph.set_local_scale(scene_graph, tr, scale)
		self:invalidate_obb()
	end
end

function UnitBox:set_local_pose(pose)
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	if tr then
		SceneGraph.set_local_pose(scene_graph, tr, pose)
		self:invalidate_obb()
	end
end

function UnitBox:set_parent(parent_id)
	local nv, nq, nm = Device.temp_count()
	local scene_graph = World.scene_graph(self._world)
	local tr = SceneGraph.instance(scene_graph, self._unit_id)
	local parent_unit = LevelEditor._objects[parent_id]:unit_id()
	local parent_tr = SceneGraph.instance(scene_graph, parent_unit)

	if tr and parent_tr then
		SceneGraph.link(scene_graph
			, parent_tr
			, tr
			, self:local_position()
			, self:local_rotation()
			, self:local_scale()
			)

		local parent = LevelEditor._objects[parent_id]
		if parent and parent.invalidate_children then
			parent:invalidate_children()
		end
		self:invalidate_children()
	end
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:on_selected(selected)
	-- Large unit trees are highlighted with a debug OBB instead of marking every child mesh in
	-- RenderWorld.selection(), which is too expensive per frame.
	if not self:uses_bounds_proxy() then
		local render_world = World.render_world(self._world)
		for _, child_id in ipairs(self:children()) do
			RenderWorld.selection(render_world, child_id, selected);
		end
	end

	self._selected = selected
end

-- Returns the oriented bounding box of all renderable components in the tree.
function UnitBox:obb()
	if self._obb.dirty then
		local nv, nq, nm = Device.temp_count()
		self._obb.pose:store(self:world_pose())
		self._obb.half_extents:store(Vector3.zero())
		Device.set_temp_count(nv, nq, nm)

		local render_world = World.render_world(self._world)
		for _, child_id in ipairs(self:children()) do
			local mesh = RenderWorld.mesh_instance(render_world, child_id)
			local sprite = RenderWorld.sprite_instance(render_world, child_id)
			local decal = RenderWorld.decal_instance(render_world, child_id)
			if mesh or sprite or decal then
				local tm, he = self._obb.pose:unbox(), self._obb.half_extents:unbox()
				if mesh then
					tm, he = Math.obb_merge(tm, he, RenderWorld.mesh_obb(render_world, mesh))
				end
				if sprite then
					tm, he = Math.obb_merge(tm, he, RenderWorld.sprite_obb(render_world, sprite))
				end
				if decal then
					tm, he = Math.obb_merge(tm, he, RenderWorld.decal_obb(render_world, decal))
				end
				self._obb.pose:store(tm)
				self._obb.half_extents:store(he)
				Device.set_temp_count(nv, nq, nm)
			end
		end

		self._obb.dirty = false
	end

	return self._obb.pose:unbox(), self._obb.half_extents:unbox()
end

function UnitBox:raycast_mesh_and_decal_tree(pos, dir)
	local t_min = math.huge

	local render_world = World.render_world(self._world)
	for _, child_id in ipairs(self:children()) do
		local mesh = RenderWorld.mesh_instance(render_world, child_id)
		if mesh then
			local t = RenderWorld.mesh_cast_ray(render_world, mesh, pos, dir)
			if t ~= -1.0 then
				t_min = math.min(t, t_min)
			end
		end

		local decal = RenderWorld.decal_instance(render_world, child_id)
		if decal then
			local nv, nq, nm = Device.temp_count()
			local t = Math.ray_obb_intersection(pos, dir, RenderWorld.decal_obb(render_world, decal))
			if t ~= -1.0 then
				t_min = math.min(t, t_min)
			end
			Device.set_temp_count(nv, nq, nm)
		end
	end

	return t_min == math.huge and -1.0 or t_min
end

function UnitBox:raycast_sprite_tree(pos, dir)
	local t_min = math.huge

	local render_world = World.render_world(self._world)
	for _, child_id in ipairs(self:children()) do
		local sprite = RenderWorld.sprite_instance(render_world, child_id)
		if sprite then
			local t = RenderWorld.sprite_cast_ray(render_world, sprite, pos, dir)
			if t ~= -1.0 then
				t_min = math.min(t, t_min)
			end
		end
	end

	return t_min == math.huge and -1.0 or t_min
end

function UnitBox:raycast(pos, dir)
	if not self:is_selectable() then
		return -1.0
	end

	local obb_tm, obb_he = self:obb()
	local obb_t = Math.ray_obb_intersection(pos, dir, obb_tm, obb_he)
	if obb_t == -1.0 then
		return -1.0
	end
	if self:uses_bounds_proxy() then
		return obb_t
	end

	local t = self:raycast_mesh_and_decal_tree(pos, dir)
	if t ~= -1.0 then
		return t
	end

	return self:raycast_sprite_tree(pos, dir)
end

function UnitBox:draw()
	if self._hidden or not self._selected then
		return
	end

	if self:uses_bounds_proxy() then
		local obb_tm, obb_he = self:obb()
		DebugLine.add_obb(LevelEditor._lines_no_depth, obb_tm, obb_he, Color4(255, 255*0.37, 255*0.05, 255))
	end

	local render_world = World.render_world(self._world)
	local light = RenderWorld.light_instance(render_world, self._unit_id)
	if light then
		RenderWorld.light_debug_draw(render_world, light, LevelEditor._lines, false)
	end

	local decal = RenderWorld.decal_instance(render_world, self._unit_id)
	if decal then
		local nv, nq, nm = Device.temp_count()
		local tm, half_extents = RenderWorld.decal_obb(render_world, decal)
		local lines = LevelEditor._lines
		local color = Color4.yellow()
		DebugLine.add_obb(lines, tm, half_extents, color)

		local center = Matrix4x4.translation(tm)
		local x = Matrix4x4.x(tm)*0.1
		local y = Matrix4x4.y(tm)*0.1
		local z = Matrix4x4.z(tm)
		local tip = center - z*0.5
		local base = tip + z*0.2
		DebugLine.add_line(lines, center + z*0.5, tip, color)
		DebugLine.add_line(lines, base + x, tip, color)
		DebugLine.add_line(lines, base - x, tip, color)
		DebugLine.add_line(lines, base + y, tip, color)
		DebugLine.add_line(lines, base - y, tip, color)
		Device.set_temp_count(nv, nq, nm)
	end

	local camera = World.camera_instance(self._world, self._unit_id)
	if camera then
		local nv, nq, nm = Device.temp_count()
		local editor_camera = LevelEditor:camera()
		local editor_camera_pose = editor_camera:local_pose()
		local editor_camera_position = Matrix4x4.translation(editor_camera_pose)
		local editor_camera_forward = Matrix4x4.y(editor_camera_pose)
		local editor_camera_far = editor_camera:far_clip_distance()

		local width, height = Device.resolution()
		local v0 = World.camera_screen_to_world(self._world, camera, Vector3(0,     0,      0))
		local v1 = World.camera_screen_to_world(self._world, camera, Vector3(width, 0,      0))
		local v2 = World.camera_screen_to_world(self._world, camera, Vector3(width, height, 0))
		local v3 = World.camera_screen_to_world(self._world, camera, Vector3(0,     height, 0))
		local v4 = World.camera_screen_to_world(self._world, camera, Vector3(0,     0,      1))
		local v5 = World.camera_screen_to_world(self._world, camera, Vector3(width, 0,      1))
		local v6 = World.camera_screen_to_world(self._world, camera, Vector3(width, height, 1))
		local v7 = World.camera_screen_to_world(self._world, camera, Vector3(0,     height, 1))

		local max_vertex_depth = math.max(Vector3.dot(v0 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v1 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v2 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v3 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v4 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v5 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v6 - editor_camera_position, editor_camera_forward)
			, Vector3.dot(v7 - editor_camera_position, editor_camera_forward)
			)

		-- If any frustum vertex is beyond the editor camera's far clip, bring the entire frustum
		-- inside it.
		if max_vertex_depth > editor_camera_far then
			local far_clip_margin = 0.05
			local target_depth = (1.0 - far_clip_margin) * editor_camera_far
			target_depth = math.max(target_depth, editor_camera:near_clip_distance())
			if editor_camera:is_orthographic() then
				-- Translate the frustum along the editor camera's view axis to preserve its
				-- dimensions.
				local translation = editor_camera_forward * (target_depth - max_vertex_depth)
				v0 = v0 + translation
				v1 = v1 + translation
				v2 = v2 + translation
				v3 = v3 + translation
				v4 = v4 + translation
				v5 = v5 + translation
				v6 = v6 + translation
				v7 = v7 + translation
			else
				-- Scale the frustum uniformly about the editor camera to preserve its proportions.
				local scale = target_depth / max_vertex_depth
				v0 = editor_camera_position + (v0 - editor_camera_position) * scale
				v1 = editor_camera_position + (v1 - editor_camera_position) * scale
				v2 = editor_camera_position + (v2 - editor_camera_position) * scale
				v3 = editor_camera_position + (v3 - editor_camera_position) * scale
				v4 = editor_camera_position + (v4 - editor_camera_position) * scale
				v5 = editor_camera_position + (v5 - editor_camera_position) * scale
				v6 = editor_camera_position + (v6 - editor_camera_position) * scale
				v7 = editor_camera_position + (v7 - editor_camera_position) * scale
			end
		end

		local color = Color4(255, 255, 0, 255)
		local lines = LevelEditor._lines
		DebugLine.add_line(lines, v0, v1, color)
		DebugLine.add_line(lines, v1, v2, color)
		DebugLine.add_line(lines, v2, v3, color)
		DebugLine.add_line(lines, v3, v0, color)
		DebugLine.add_line(lines, v4, v5, color)
		DebugLine.add_line(lines, v5, v6, color)
		DebugLine.add_line(lines, v6, v7, color)
		DebugLine.add_line(lines, v7, v4, color)
		DebugLine.add_line(lines, v0, v4, color)
		DebugLine.add_line(lines, v1, v5, color)
		DebugLine.add_line(lines, v2, v6, color)
		DebugLine.add_line(lines, v3, v7, color)

		Device.set_temp_count(nv, nq, nm)
	end

	local physics_world = World.physics_world(self._world)
	if LevelEditor._actor_debug_drawing_enabled then
		local actor = PhysicsWorld.actor_instance(physics_world, self._unit_id)
		if actor then
			PhysicsWorld.actor_debug_draw(physics_world, actor, LevelEditor._lines)
		end
	end

	local mover = PhysicsWorld.mover_instance(physics_world, self._unit_id)
	if mover then
		PhysicsWorld.mover_debug_draw(physics_world, mover, LevelEditor._lines)
	end
end

function UnitBox:set_light(type, range, intensity, angle, cr, cg, cb, bias, bias_normal, cast_shadows, cookie, cookie_scale, cookie_x, cookie_y)
	local nv, nq, nm = Device.temp_count()
	local render_world = World.render_world(self._world)
	local light = RenderWorld.light_instance(render_world, self._unit_id)
	if light then
		RenderWorld.light_set_type(render_world, light, type)
		RenderWorld.light_set_color(render_world, light, Quaternion.from_elements(cr, cg, cb, 1.0))
		RenderWorld.light_set_range(render_world, light, range)
		RenderWorld.light_set_intensity(render_world, light, intensity)
		RenderWorld.light_set_spot_angle(render_world, light, angle)
		RenderWorld.light_set_shadow_bias(render_world, light, bias, bias_normal)
		RenderWorld.light_set_cast_shadows(render_world, light, cast_shadows)
		RenderWorld.light_set_cookie(render_world, light, cookie)
		RenderWorld.light_set_cookie_scale_and_offset(render_world, light, cookie_scale, Vector2(cookie_x, cookie_y))
	end
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:set_decal(texture, cr, cg, cb, opacity, sort_order, visible, cull_mask)
	self._decal_visible = visible

	local nv, nq, nm = Device.temp_count()
	local render_world = World.render_world(self._world)
	local decal = RenderWorld.decal_instance(render_world, self._unit_id)
	if decal then
		RenderWorld.decal_set_texture(render_world, decal, texture)
		RenderWorld.decal_set_color(render_world, decal, Vector3(cr, cg, cb))
		RenderWorld.decal_set_opacity(render_world, decal, opacity)
		RenderWorld.decal_set_sort_order(render_world, decal, sort_order)
	else
		decal = RenderWorld.decal_create(render_world
			, self._unit_id
			, texture
			, Vector3(cr, cg, cb)
			, opacity
			, sort_order
			)
		self:invalidate_obb()
	end
	RenderWorld.decal_set_visible(render_world, decal, visible and not self._hidden)
	RenderWorld.decal_set_cull_mask(render_world, decal, cull_mask)
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:set_animation_state_machine(state_machine_resource)
	local animation_state_machine = World.animation_state_machine(self._world)
	local state_machine = AnimationStateMachine.instance(animation_state_machine, self._unit_id)
	if state_machine then
		AnimationStateMachine.set_state_machine(animation_state_machine, state_machine, state_machine_resource)
		self:invalidate_obb()
	end
end

function UnitBox:set_mover(height, radius, max_slope_angle, cx, cy, cz)
	local nv, nq, nm = Device.temp_count()
	local physics_world = World.physics_world(self._world)
	local mover = PhysicsWorld.mover_instance(physics_world, self._unit_id)
	if mover then
		PhysicsWorld.mover_set_height(physics_world, mover, height)
		PhysicsWorld.mover_set_radius(physics_world, mover, radius)
		PhysicsWorld.mover_set_max_slope_angle(physics_world, mover, max_slope_angle)
		PhysicsWorld.mover_set_center(physics_world, mover, Vector3(cx, cy, cz))
	end
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:set_fog(cr, cg, cb, density, range_min, range_max, sun_blend, enabled)
	local nv, nq, nm = Device.temp_count()
	local render_world = World.render_world(self._world)
	local fog = RenderWorld.fog_instance(render_world, self._unit_id)
	if fog then
		RenderWorld.fog_set_color(render_world, fog, Vector3(cr, cg, cb))
		RenderWorld.fog_set_density(render_world, fog, density)
		RenderWorld.fog_set_range_min(render_world, fog, range_min)
		RenderWorld.fog_set_range_max(render_world, fog, range_max)
		RenderWorld.fog_set_sun_blend(render_world, fog, sun_blend)
		RenderWorld.fog_set_enabled(render_world, fog, enabled)
	end
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:set_global_lighting(skydome_map, skydome_intensity, ar, ag, ab, shadow_distance)
	local nv, nq, nm = Device.temp_count()
	local render_world = World.render_world(self._world)
	local gl = RenderWorld.global_lighting_instance(render_world, self._unit_id)
	if gl then
		RenderWorld.global_lighting_set_skydome_map(render_world, skydome_map)
		RenderWorld.global_lighting_set_skydome_intensity(render_world, skydome_intensity)
		RenderWorld.global_lighting_set_ambient_color(render_world, Quaternion.from_elements(ar, ag, ab, 1.0))
		RenderWorld.global_lighting_set_shadow_distance(render_world, shadow_distance)
	end
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:set_bloom(enabled, threshold, weight, intensity)
	local render_world = World.render_world(self._world)
	local bloom = RenderWorld.bloom_instance(render_world, self._unit_id)
	if bloom then
		RenderWorld.bloom_set_enabled(render_world, enabled)
		RenderWorld.bloom_set_threshold(render_world, threshold)
		RenderWorld.bloom_set_weight(render_world, weight)
		RenderWorld.bloom_set_intensity(render_world, intensity)
	end
end

function UnitBox:set_color_grading(enabled, exposure_bias, contrast, saturation, fr, fg, fb)
	local nv, nq, nm = Device.temp_count()
	local render_world = World.render_world(self._world)
	local color_grading = RenderWorld.color_grading_instance(render_world, self._unit_id)
	if color_grading then
		RenderWorld.color_grading_set_enabled(render_world, enabled)
		RenderWorld.color_grading_set_exposure_bias(render_world, exposure_bias)
		RenderWorld.color_grading_set_contrast(render_world, contrast)
		RenderWorld.color_grading_set_saturation(render_world, saturation)
		RenderWorld.color_grading_set_color_filter(render_world, Quaternion.from_elements(fr, fg, fb, 1.0))
	end
	Device.set_temp_count(nv, nq, nm)
end

function UnitBox:set_tonemap(type)
	local render_world = World.render_world(self._world)
	local tonemap = RenderWorld.tonemap_instance(render_world, self._unit_id)
	if tonemap then
		RenderWorld.tonemap_set_type(render_world, type)
	end
end

function UnitBox:set_vignette(enabled, cr, cg, cb, strength, radius, softness, roundness, center_x, center_y)
	local render_world = World.render_world(self._world)
	local vignette = RenderWorld.vignette_instance(render_world, self._unit_id)
	if vignette then
		RenderWorld.vignette_set_enabled(render_world, enabled)
		RenderWorld.vignette_set_color(render_world, Quaternion.from_elements(cr, cg, cb, strength))
		RenderWorld.vignette_set_radius(render_world, radius)
		RenderWorld.vignette_set_softness(render_world, softness)
		RenderWorld.vignette_set_roundness(render_world, roundness)
		RenderWorld.vignette_set_center(render_world, center_x, center_y)
	end
end

function UnitBox:set_lod_group(level, mode)
	local render_world = World.render_world(self._world)
	local lod_group = RenderWorld.lod_group_instance(render_world, self._unit_id)
	if lod_group then
		RenderWorld.lod_group_set_level(render_world, lod_group, level)
		RenderWorld.lod_group_set_mode(render_world, lod_group, mode)
	end
end

function UnitBox:set_mesh(mesh_resource, geometry, visible, cast_shadows, render_layer)
	self._mesh_visible = visible

	local render_world = World.render_world(self._world)
	local mesh = RenderWorld.mesh_instance(render_world, self._unit_id)
	if mesh then
		RenderWorld.mesh_set_geometry(render_world, mesh, mesh_resource, geometry)
		RenderWorld.mesh_set_material(render_world, mesh, "default", "core/components/noop")
		RenderWorld.mesh_set_visible(render_world, mesh, visible and not self._hidden)
		RenderWorld.mesh_set_cast_shadows(render_world, mesh, cast_shadows)
		RenderWorld.mesh_set_render_layer(render_world, mesh, render_layer)
		self:invalidate_obb()
	end
end

function UnitBox:set_mesh_material(slot, material_resource)
	local render_world = World.render_world(self._world)
	local mesh = RenderWorld.mesh_instance(render_world, self._unit_id)
	if mesh then
		RenderWorld.mesh_set_material(render_world, mesh, slot, material_resource)
	end
end

function UnitBox:set_sprite(sprite_resource_name, material, layer, depth, visible, flip_x, flip_y)
	self._sprite_visible = visible

	local render_world = World.render_world(self._world)
	local sprite = RenderWorld.sprite_instance(render_world, self._unit_id)
	if sprite then
		RenderWorld.sprite_set_sprite(render_world, sprite, sprite_resource_name)
		RenderWorld.sprite_set_material(render_world, sprite, material)
		RenderWorld.sprite_set_layer(render_world, sprite, layer)
		RenderWorld.sprite_set_depth(render_world, sprite, depth)
		RenderWorld.sprite_set_visible(render_world, sprite, visible and not self._hidden)
		RenderWorld.sprite_flip_x(render_world, sprite, flip_x)
		RenderWorld.sprite_flip_y(render_world, sprite, flip_y)
		self:invalidate_obb()
	end
end

function UnitBox:set_camera(projection, fov, near_range, far_range, orthographic_size)
	local camera = World.camera_instance(self._world, self._unit_id)
	if camera then
		World.camera_set_projection_type(self._world, camera, projection)
		World.camera_set_fov(self._world, camera, fov)
		World.camera_set_near_clip_distance(self._world, camera, near_range)
		World.camera_set_far_clip_distance(self._world, camera, far_range)
		World.camera_set_orthographic_size(self._world, camera, orthographic_size)
	end
end

function UnitBox:send()
	Device.console_send { type = "unit_spawned"
		, id = self._id
		, name = self:prefab()
		, position = self:local_position()
		, rotation = self:local_rotation()
		, scale = self:local_scale()
		}
end
