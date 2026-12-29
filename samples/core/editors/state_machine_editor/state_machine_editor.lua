-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

require "core/editors/viewport"
require "core/editors/unit"

function LevelEditor:init()
	self._world = Device.create_world()
	World.disable_unit_callbacks(self._world)
	self._pw = World.physics_world(self._world)
	self._rw = World.render_world(self._world)
	self:init_camera()
	self._keyboard = { ctrl = false, shift = false, alt = false }

	self._unit = nil

	World.load_level(self._world, "core/editors/levels/empty")
end

function LevelEditor:shutdown()
	Device.destroy_world(self._world)
end

function LevelEditor:update(dt)
	World.update(self._world, dt)
	self:update_camera(dt)
end

function LevelEditor:render(dt)
	Device.render(self._world, self._camera:unit())
end

function LevelEditor:unspawn_unit()
	if not self._unit then return end
	self._unit:destroy()
end

function LevelEditor:set_unit(unit_name)
	self:unspawn_unit()
	local unit_id = World.spawn_unit(self._world, unit_name, Vector3.zero())
	self._unit = UnitBox(self._world, Device.guid(), unit_id, unit_name)
	local obb_tm, obb_he = self._unit:obb()
	self._camera:frame_obb(obb_tm, obb_he)
end

function LevelEditor:trigger_animation_event(event_name)
	local state_machine = World.animation_state_machine(self._world)
	local instance = AnimationStateMachine.instance(state_machine, self._unit:unit_id())

	if not instance then return end
	AnimationStateMachine.trigger(state_machine, instance, event_name)
end

function LevelEditor:set_variable(variable_name, value)
	local state_machine = World.animation_state_machine(self._world)
	local instance = AnimationStateMachine.instance(state_machine, self._unit:unit_id())

	if not instance then return end

	local variable_id = AnimationStateMachine.variable_id(state_machine, instance, variable_name)
	if variable_id then
		AnimationStateMachine.set_variable(state_machine, instance, variable_id, value)
	end
end
