-- Copyright (c) 2012-2026 Daniele Bartolini et al.
-- SPDX-License-Identifier: MIT

CoreComponentsNoop = CoreComponentsNoop or {}

function CoreComponentsNoop.spawned(world, units)
end

function CoreComponentsNoop.unspawned(world, units)
end

function CoreComponentsNoop.update(world, dt)
end

return CoreComponentsNoop
