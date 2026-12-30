-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/editors/viewport"
require "core/editors/unit"

function LevelEditor:init()
	self._world = Device.create_world()
	World.disable_unit_callbacks(self._world)
	self:init_camera(Vector3(1, -1, 0.75), 10)
	self._unit = nil
	self._material_name = nil
	self._library_name = nil
	self._unit_name = nil

	local light_unit = World.spawn_unit(self._world, "core/units/light"
		, Vector3(1000, 0, 0)
		, Quaternion.from_axis_angle(Vector3.forward(), math.pi / 4)
		)
	local render_world = World.render_world(self._world)
	local light = RenderWorld.light_instance(render_world, light_unit)
	RenderWorld.light_set_type(render_world, light, "directional")
	RenderWorld.light_set_intensity(render_world, light, 3)
	RenderWorld.global_lighting_set_ambient_color(render_world, Color4(26, 26, 26, 255))
end

function LevelEditor:shutdown()
	self:set_material(nil)
	Device.destroy_world(self._world)
end

function LevelEditor:update(dt)
	World.update(self._world, dt)
	self:update_camera(dt)
	World.update_render_transforms(self._world)
end

function LevelEditor:render(dt)
	Device.render(self._world, self._camera:unit())
end

function LevelEditor:set_material(name, library, unit_name)
	if self._material_name == name and self._library_name == library and self._unit_name == unit_name then
		return
	end

	if self._unit then
		self._unit:destroy()
		self._unit = nil
		World.update(self._world, 0)
		Device.scoped_autoload_end()
	end

	self._material_name = name
	self._library_name = library
	self._unit_name = unit_name
	if name == nil then return end

	Device.scoped_autoload_begin()
	self._unit = UnitBox(self._world, Device.guid(), World.spawn_unit(self._world, unit_name), unit_name)
	local render_world = World.render_world(self._world)
	local mesh = RenderWorld.mesh_instance(render_world, self._unit:unit_id())
	RenderWorld.mesh_set_material(render_world, mesh, name)
	self:frame_objects()
end

function LevelEditor:material()
	if not self._unit then return nil end
	local render_world = World.render_world(self._world)
	local mesh = RenderWorld.mesh_instance(render_world, self._unit:unit_id())
	return RenderWorld.mesh_material(render_world, mesh)
end

function LevelEditor:set_uniform(name, x, y, z, w)
	local material = self:material()
	if not material then return end
	Material.set_vector4(material, name, Quaternion.from_elements(x, y, z, w))
end

function LevelEditor:set_texture(name, texture)
	local material = self:material()
	if not material then return end
	Material.set_texture(material, name, texture)
end

function LevelEditor:frame_objects()
	if not self._unit then return end
	local pose, half_extents = self._unit:obb()
	self._camera:frame_obb(pose, half_extents)
end
