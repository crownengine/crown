/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "core/containers/array.inl"
#include "core/containers/hash_map.inl"
#include "core/list.inl"
#include "core/math/aabb.h"
#include "core/math/color4.inl"
#include "core/math/constants.h"
#include "core/math/frustum.inl"
#include "core/math/intersection.h"
#include "core/math/matrix4x4.inl"
#include "core/math/obb.inl"
#include "core/math/sphere.inl"
#include "core/math/vector2.inl"
#include "core/memory/temp_allocator.inl"
#include "core/strings/string_id.inl"
#include "core/profiler.h"
#include "core/profiler.inl"
#include "device/log.h"
#include "device/pipeline.h"
#include "resource/mesh_resource.h"
#include "resource/mesh_animation_resource.inl"
#include "resource/mesh_skeleton_resource.h"
#include "resource/render_config_resource.h"
#include "resource/resource_loader.h"
#include "resource/resource_manager.h"
#include "resource/sprite_resource.inl"
#include "resource/texture_resource.h"
#include "world/debug_line.h"
#include "world/material.h"
#include "world/material_manager.h"
#include "world/render_world.h"
#include "world/scene_graph.h"
#include "world/shader_manager.h"
#include "world/unit_manager.h"
#include <algorithm> // std::sort
#include <bgfx/bgfx.h>
#include <bx/math.h>
#include <float.h> // FLT_MAX

LOG_SYSTEM(RENDER_WORLD, "render_world")

namespace crown
{
CE_STATIC_ASSERT(sizeof(RenderWorld::LightManager::ShaderData) == LIGHT_SIZE * sizeof(Vector4));

struct LightSort
{
	const f32 *keys;

	bool operator()(const u32 &in_a, const u32 &in_b) const
	{
		return keys[in_a] < keys[in_b];
	}
};

static const struct
{
	f32 depth_bias;
	f32 normal_bias;
} s_bias_scale[LightType::COUNT] =
{
	{ 0.25f,  2.0f },
	{ 1.0f,  10.0f },
	{ 0.25f,  5.0f }
};

// Extract bounding sphere in local space.
static Sphere local_sphere(const RenderWorld::LightManager &lm, u32 i)
{
	Sphere s;

	if (lm._data.type[i] == LightType::OMNI) {
		s = { VECTOR3_ZERO, lm._data.shader[i].range };
	} else if (lm._data.type[i] == LightType::SPOT) {
		s = sphere::from_cone(VECTOR3_ZERO
			, VECTOR3_DOWN
			, lm._data.shader[i].range
			, lm._data.shader[i].spot_angle
			);
	} else {
		CE_FATAL("Unknown light type");
	}

	return s;
}

static Vector3 prepare_light_cookie(RenderWorld::LightManager::ShaderData &shader
	, const Matrix4x4 &world
	, const Vector4 &rect
	)
{
	Vector3 light_up = y(world);
	light_up -= shader.direction * dot(light_up, shader.direction);
	normalize(light_up);
	shader.cookie_up = {
		light_up.x,
		light_up.y,
		light_up.z,
		bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f
	};

	shader.cookie_rect = rect;
	shader.has_cookie = shader.cookie_rect.z > 0.0f ? 1.0f : 0.0f;

	return light_up;
}

static Sphere obb_sphere(const OBB &obb)
{
	const Vector3 scl = scale(obb.tm);
	const Vector3 half = {
		obb.half_extents.x * scl.x,
		obb.half_extents.y * scl.y,
		obb.half_extents.z * scl.z
	};

	Sphere s;
	s.c = translation(obb.tm);
	s.r = length(half);
	return s;
}

static const OBB s_decal_obb = { MATRIX4X4_IDENTITY, { 0.5f, 0.5f, 0.5f } };
static const Sphere s_decal_sphere = obb_sphere(s_decal_obb);

struct ConvexPolyhedron
{
	Plane3 planes[19]; // 6 receiver planes + 12 silhouette planes + 1 extrusion cap.
	u32 num_planes;
};

// Adapted from Eric Lengyel's CalculateShadowRegion(). It only supports directional lights.
// See: Foundations of Game Engine Development, vol. 2, Rendering.
static void calculate_shadow_region(ConvexPolyhedron &polyhedron
	, const Frustum &receiver
	, const Vector3 &light_dir
	, f32 max_caster_distance
	)
{
	polyhedron.num_planes = 0;

	Vector3 vertices[8];
	frustum::vertices(vertices, receiver);

	// Classify the receiver planes against the light direction. Planes facing the light are removed
	// from the shadow region, while back-facing planes are kept as finite bounds for potential
	// shadow casters.
	bool front_facing[countof(receiver.planes)];
	for (u32 i = 0; i < countof(receiver.planes); ++i) {
		front_facing[i] = dot(receiver.planes[i].n, light_dir) > 0.0f;
		if (!front_facing[i]) {
			CE_ASSERT(polyhedron.num_planes < countof(polyhedron.planes), "Too many shadow region planes");
			polyhedron.planes[polyhedron.num_planes++] = receiver.planes[i];
		}
	}

	// Each frustum edge is bounded by two receiver planes. The edge vertices are ordered so that
	// cross(v1 - v0, light_dir) points toward our Plane3 inside half-space when the first edge
	// plane is front-facing and the second edge plane is back-facing.
	const u32 edge[][4] =
	{
		{ 0, 1, 4, 0 },
		{ 1, 2, 4, 1 },
		{ 2, 3, 4, 2 },
		{ 3, 0, 4, 3 },
		{ 4, 5, 0, 5 },
		{ 5, 6, 1, 5 },
		{ 6, 7, 2, 5 },
		{ 7, 4, 3, 5 },
		{ 0, 4, 0, 3 },
		{ 1, 5, 1, 0 },
		{ 2, 6, 2, 1 },
		{ 3, 7, 3, 2 }
	};
	CE_STATIC_ASSERT(countof(edge) == 12);

	// Add one extruded plane for every silhouette edge.
	for (u32 i = 0; i < countof(edge); ++i) {
		const u32 p0 = edge[i][2];
		const u32 p1 = edge[i][3];

		if (front_facing[p0] ^ front_facing[p1]) {
			const bool reverse_edge = !front_facing[p0];
			const Vector3 &v0 = vertices[edge[i][reverse_edge ? 1 : 0]];
			const Vector3 &v1 = vertices[edge[i][reverse_edge ? 0 : 1]];
			Vector3 normal = cross(v1 - v0, light_dir);

			const f32 SHADOW_REGION_EPSILON = 0.000001f;
			if (length_squared(normal) > SHADOW_REGION_EPSILON*SHADOW_REGION_EPSILON) {
				normalize(normal);

				Plane3 plane = plane3::from_point_and_normal(v0, normal);
				CE_ASSERT(polyhedron.num_planes < countof(polyhedron.planes), "Too many shadow region planes");
				polyhedron.planes[polyhedron.num_planes++] = plane;
			}
		}
	}

	f32 min_light_distance = dot(light_dir, vertices[0]);
	for (u32 i = 1; i < countof(vertices); ++i)
		min_light_distance = min(min_light_distance, dot(light_dir, vertices[i]));

	CE_ASSERT(polyhedron.num_planes < countof(polyhedron.planes), "Too many shadow region planes");
	polyhedron.planes[polyhedron.num_planes++] = {
		light_dir,
		min_light_distance - max_caster_distance
	};
}

namespace culling_set
{
	static void reserve(CullingSet &set, u32 num)
	{
		array::reserve(set.sphere_w, num);
		array::reserve(set.obb_w, num);
		array::reserve(set.id, num);
		array::reserve(set.type, num);
		array::reserve(set.visible, num);
		array::reserve(set.render, num);
	}

	// Visible objects are added at sync time, so include pending instances.
	static void reserve_objects(RenderWorld &rw, u32 num)
	{
		const u32 count = rw._mesh_manager._data.size
			+ rw._sprite_manager._data.size
			+ rw._lod_group_manager._data.size
			+ rw._decal_manager._data.size
			;
		reserve(rw._cullable_objects, count + num);
	}

	static u32 find_object(const CullingSet &set, CullableType::Enum type, u32 object_id)
	{
		u32 num_objects = array::size(set.id);

		u32 i;
		for (i = 0; i < num_objects; ++i) {
			if (set.id[i] == object_id && set.type[i] == type)
				break;
		}

		if (i == num_objects)
			return UINT32_MAX;
		return i;
	}

	static void add(CullingSet &set, const Cullable &object)
	{
		Sphere sw;
		sphere::transform(sw, object.sphere, object.world);

		OBB obbw;
		obb::transform(obbw, object.obb, object.world);

		array::push_back(set.sphere_w, sw);
		array::push_back(set.obb_w, obbw);
		array::push_back(set.id, object.id);
		array::push_back(set.type, object.type);
		array::push_back(set.visible, UINT32_MAX);
	}

	static void clear(CullingSet &set)
	{
		array::clear(set.sphere_w);
		array::clear(set.obb_w);
		array::clear(set.id);
		array::clear(set.type);
		array::clear(set.visible);
		array::clear(set.render);
	}

	static void remove(CullingSet &set, CullableType::Enum type, u32 object_id)
	{
		u32 ind = find_object(set, type, object_id);
		if (ind == UINT32_MAX)
			return;

		u32 last = array::size(set.id) - 1;

		set.id[ind]       = set.id[last];
		set.type[ind]     = set.type[last];
		set.visible[ind]  = set.visible[last];
		set.sphere_w[ind] = set.sphere_w[last];
		set.obb_w[ind]    = set.obb_w[last];

		array::pop_back(set.id);
		array::pop_back(set.type);
		array::pop_back(set.visible);
		array::pop_back(set.sphere_w);
		array::pop_back(set.obb_w);
	}

	// Fix culling set indices when an instance at index inst is destroyed and the last instance is
	// moved into its slot.
	static void fixup(CullingSet &set, CullableType::Enum type, u32 inst, u32 last)
	{
		// Remove any entry that still points at the destroyed index.
		culling_set::remove(set, type, inst);

		// If we destroyed the last element, there is nothing else to fix.
		if (inst == last)
			return;

		// Any entry that referred to the former last index must now point to inst.
		const u32 num = array::size(set.id);
		for (u32 i = 0; i < num; ++i) {
			if (set.id[i] == last && set.type[i] == type)
				set.id[i] = inst;
		}
	}

	static void sync_dirty(CullingSet &set, const RenderWorld &rw)
	{
		ENTER_PROFILE_SCOPE("culling_set::sync_dirty");

		const RenderWorld::MeshManager::MeshInstanceData &mid = rw._mesh_manager._data;
		const RenderWorld::SpriteManager::SpriteInstanceData &sid = rw._sprite_manager._data;
		const RenderWorld::LodGroupManager::LodGroupInstanceData &lgid = rw._lod_group_manager._data;
		const RenderWorld::LightManager::LightInstanceData &lid = rw._light_manager._data;
		const RenderWorld::DecalManager::DecalInstanceData &did = rw._decal_manager._data;
		const u32 num_objects = array::size(set.id);
		for (u32 i = 0; i < num_objects; ++i) {
			const u32 object_id = set.id[i];

			switch (set.type[i]) {
			case CullableType::MESH:
				CE_ASSERT(object_id < mid.size, "Index out of bounds");
				if ((mid.flags[object_id] & RenderableFlags::DIRTY) != 0) {
					sphere::transform(set.sphere_w[i], mid.sphere[object_id], mid.world[object_id]);
					obb::transform(set.obb_w[i], mid.obb[object_id], mid.world[object_id]);
				}
				break;

			case CullableType::SPRITE:
				CE_ASSERT(object_id < sid.size, "Index out of bounds");
				if ((sid.flags[object_id] & RenderableFlags::DIRTY) != 0) {
					sphere::transform(set.sphere_w[i], sid.sphere[object_id], sid.world[object_id]);
					obb::transform(set.obb_w[i], sid.obb[object_id], sid.world[object_id]);
				}
				break;

			case CullableType::LOD_GROUP:
				CE_ASSERT(object_id < lgid.size, "Index out of bounds");
				if ((lgid.flags[object_id] & RenderableFlags::DIRTY) != 0) {
					sphere::transform(set.sphere_w[i], lgid.sphere[object_id], lgid.world[object_id]);
					obb::transform(set.obb_w[i], lgid.obb[object_id], lgid.world[object_id]);
				}
				break;

			case CullableType::LIGHT:
				CE_ASSERT(object_id < lid.size, "Index out of bounds");
				if ((lid.flag[object_id] & RenderableFlags::DIRTY) != 0)
					sphere::transform(set.sphere_w[i], local_sphere(rw._light_manager, object_id), lid.world[object_id]);
				break;

			case CullableType::DECAL:
				CE_ASSERT(object_id < did.size, "Index out of bounds");
				if ((did.flags[object_id] & RenderableFlags::DIRTY) != 0) {
					sphere::transform(set.sphere_w[i], s_decal_sphere, did.world[object_id]);
					obb::transform(set.obb_w[i], s_decal_obb, did.world[object_id]);
				}
				break;
			}
		}

		LEAVE_PROFILE_SCOPE();
	}

	static void cull_spheres(CullingSet &set, const Plane3 *planes, u32 num_planes, u32 offset, u32 count)
	{
		ENTER_PROFILE_SCOPE("culling_set::cull_spheres (planes)");

		const u32 num = offset + count;
		for (u32 i = offset; i < num; ++i) {
			Sphere &sphere_w = set.sphere_w[i];

			u32 inside = UINT32_MAX;
			for (u32 j = 0; j < num_planes; ++j) {
				const Plane3 &plane = planes[j];

				f32 n_dot_c = dot(plane.n, sphere_w.c);
				inside &= u32(n_dot_c + sphere_w.r >= plane.d);
			}

			set.visible[i] = inside;
		}

		LEAVE_PROFILE_SCOPE();
	}

	static void cull_spheres(CullingSet &set, const Frustum &frustum, u32 offset, u32 count)
	{
		cull_spheres(set, frustum.planes, countof(frustum.planes), offset, count);
	}

	static void cull_spheres(CullingSet &set, const ConvexPolyhedron &polyhedron, u32 offset, u32 count)
	{
		cull_spheres(set, polyhedron.planes, polyhedron.num_planes, offset, count);
	}

	static void cull_spheres(CullingSet &set, const Sphere &sphere, u32 offset, u32 count)
	{
		ENTER_PROFILE_SCOPE("culling_set::cull_spheres (sphere)");

		const u32 num = offset + count;
		for (u32 i = offset; i < num; ++i) {
			Sphere &sphere_w = set.sphere_w[i];

			const f32 dist_sq = length_squared(sphere.c - sphere_w.c);
			const f32 r_sum = sphere.r + sphere_w.r;
			set.visible[i] = (u32)dist_sq <= (r_sum * r_sum);
		}

		LEAVE_PROFILE_SCOPE();
	}

	static void cull_obbs(CullingSet &set, const Plane3 *planes, u32 num_planes, const u32 *indices, u32 offset, u32 count)
	{
		ENTER_PROFILE_SCOPE("culling_set::cull_obbs (planes)");

		const u32 num = offset + count;
		for (u32 i = offset; i < num; ++i) {
			const u32 index = indices[i];
			const OBB &obb_w = set.obb_w[index];
			const Vector3 center = translation(obb_w.tm);
			const Vector3 axis_x = x(obb_w.tm) * obb_w.half_extents.x;
			const Vector3 axis_y = y(obb_w.tm) * obb_w.half_extents.y;
			const Vector3 axis_z = z(obb_w.tm) * obb_w.half_extents.z;

			u32 inside = UINT32_MAX;
			for (u32 j = 0; j < num_planes; ++j) {
				const Plane3 &plane = planes[j];
				const f32 radius = fabs(dot(plane.n, axis_x))
					+ fabs(dot(plane.n, axis_y))
					+ fabs(dot(plane.n, axis_z))
					;
				inside &= u32(dot(plane.n, center) + radius >= plane.d);
			}

			set.visible[i] = inside;
		}

		LEAVE_PROFILE_SCOPE();
	}

	static void cull_obbs(CullingSet &set, const ConvexPolyhedron &polyhedron, const u32 *indices, u32 offset, u32 count)
	{
		cull_obbs(set, polyhedron.planes, polyhedron.num_planes, indices, offset, count);
	}

	static void cull_obbs(CullingSet &set, const Matrix4x4 &view_proj, const u32 *indices, u32 offset, u32 count)
	{
		ENTER_PROFILE_SCOPE("culling_set::cull_obbs (view_proj)");

		const u32 num = offset + count;
		for (u32 i = offset; i < num; ++i) {
			const u32 index = indices[i];
			const OBB &obb_w = set.obb_w[index];

			Vector3 vertices[8];
			obb::to_vertices(vertices, obb_w);

			// An OBB is outside the frustum if all its vertices are outside
			// any one of the six homogeneous clip planes.
			u32 outside_left   = UINT32_MAX;
			u32 outside_right  = UINT32_MAX;
			u32 outside_bottom = UINT32_MAX;
			u32 outside_top    = UINT32_MAX;
			u32 outside_near   = UINT32_MAX;
			u32 outside_far    = UINT32_MAX;
			for (u32 j = 0; j < countof(vertices); ++j) {
				const Vector3 &v = vertices[j];
				const Vector4 vertex = { v.x, v.y, v.z, 1.0f };
				const Vector4 clip = vertex * view_proj;

				outside_left   &= u32(clip.x < -clip.w);
				outside_right  &= u32(clip.x > clip.w);
				outside_bottom &= u32(clip.y < -clip.w);
				outside_top    &= u32(clip.y > clip.w);
				outside_near   &= u32(clip.z < -clip.w);
				outside_far    &= u32(clip.z > clip.w);
			}

			set.visible[i] = (outside_left
				| outside_right
				| outside_bottom
				| outside_top
				| outside_near
				| outside_far
				) == 0;
		}

		LEAVE_PROFILE_SCOPE();
	}

	static void cull_contributions(CullingSet &set
		, const Matrix4x4 &view_proj
		, const Vector4 &viewport
		, f32 threshold
		, const u32 *indices
		, u32 offset
		, u32 count
		)
	{
		ENTER_PROFILE_SCOPE("culling_set::cull_contributions");

		const f32 viewport_max_x = viewport.x + viewport.z;
		const f32 viewport_max_y = viewport.y + viewport.w;
		const u32 num = offset + count;
		for (u32 i = offset; i < num; ++i) {
			const u32 index = indices[i];

			Vector3 vertices[8];
			obb::to_vertices(vertices, set.obb_w[index]);

			Vector4 vertices_clip[8];
			bool intersects_near = false;
			for (u32 j = 0; j < countof(vertices); ++j) {
				const Vector3 &v = vertices[j];
				const Vector4 vertex = { v.x, v.y, v.z, 1.0f };
				vertices_clip[j] = vertex * view_proj;
				const f32 near_distance = vertices_clip[j].z + vertices_clip[j].w;
				intersects_near |= near_distance <= 0.0f
					|| vertices_clip[j].w <= FLOAT_EPSILON
					;
			}

			// Unclipped corners do not bound a near-plane intersection.
			if (intersects_near) {
				set.visible[i] = UINT32_MAX;
				continue;
			}

			Vector2 min_screen = { FLT_MAX, FLT_MAX };
			Vector2 max_screen = -min_screen;
			for (u32 j = 0; j < countof(vertices_clip); ++j) {
				const Vector4 &clip = vertices_clip[j];
				const f32 inv_w = 1.0f / clip.w;
				const Vector2 screen = {
					viewport.x + viewport.z * (clip.x*inv_w + 1.0f) * 0.5f,
					viewport.y + viewport.w * (1.0f - clip.y*inv_w) * 0.5f
				};
				min_screen = min(min_screen, screen);
				max_screen = max(max_screen, screen);
			}

			min_screen.x = clamp(min_screen.x, viewport.x, viewport_max_x);
			min_screen.y = clamp(min_screen.y, viewport.y, viewport_max_y);
			max_screen.x = clamp(max_screen.x, viewport.x, viewport_max_x);
			max_screen.y = clamp(max_screen.y, viewport.y, viewport_max_y);

			const f32 size_w = max_screen.x - min_screen.x;
			const f32 size_h = max_screen.y - min_screen.y;
			set.visible[i] = size_w >= threshold || size_h >= threshold;
		}

		LEAVE_PROFILE_SCOPE();
	}

	/// Removes culled objects from @a indices and returns the number of objects left.
	/// If @a indices is NULL, uses [0, @a count) as input.
	static u32 remove_culled(CullingSet &set
		, const u32 *indices = NULL
		, u32 count = UINT32_MAX
		)
	{
		if (count == UINT32_MAX)
			count = array::size(set.id);

		u32 num_visible = 0;
		if (indices == NULL)
			array::resize(set.render, count);

		for (u32 i = 0; i < count; ++i) {
			if (set.visible[i] != 0)
				set.render[num_visible++] = indices != NULL ? indices[i] : i;
		}

		array::resize(set.render, num_visible);
		return num_visible;
	}

} // namespace culling_set

static void unit_destroyed_callback_bridge(UnitId unit, void *user_ptr)
{
	((RenderWorld *)user_ptr)->unit_destroyed_callback(unit);
}

RenderWorld::RenderWorld(Allocator &a
	, ResourceManager &rm
	, ShaderManager &sm
	, MaterialManager &mm
	, UnitManager &um
	, Pipeline &pl
	, SceneGraph &sg
	)
	: _marker(RENDER_WORLD_MARKER)
	, _resource_manager(&rm)
	, _shader_manager(&sm)
	, _material_manager(&mm)
	, _unit_manager(&um)
	, _pipeline(&pl)
	, _scene_graph(&sg)
	, _time_origin(pl._elapsed_time)
	, _debug_drawing(false)
	, _mesh_manager(a, this)
	, _sprite_manager(a, this)
	, _lod_group_manager(a, this)
	, _light_manager(a, this)
	, _decal_manager(a, this)
	, _cullable_objects(a)
	, _cullable_shadow_casters(a)
	, _cullable_lights(a)
	, _fog_unit(UNIT_INVALID)
	, _global_lighting_unit(UNIT_INVALID)
	, _bloom_unit(UNIT_INVALID)
	, _color_grading_unit(UNIT_INVALID)
	, _vignette_unit(UNIT_INVALID)
{
	_unit_destroy_callback.destroy = unit_destroyed_callback_bridge;
	_unit_destroy_callback.user_data = this;
	_unit_destroy_callback.node.next = NULL;
	_unit_destroy_callback.node.prev = NULL;
	um.register_destroy_callback(&_unit_destroy_callback);

	// Fog.
	memset(&_fog_desc, 0, sizeof(_fog_desc));

	// Global lighting.
	memset((void *)&_global_lighting_desc, 0, sizeof(_global_lighting_desc));
	_global_lighting_desc.shadow_distance = GLOBAL_LIGHTING_DEFAULT_SHADOW_DISTANCE;

	// Bloom.
	memset((void *)&_bloom_desc, 0, sizeof(_bloom_desc));

	// Color grading.
	memset((void *)&_color_grading_desc, 0, sizeof(_color_grading_desc));
	_color_grading_desc.contrast = 1.0f;
	_color_grading_desc.saturation = 1.0f;
	_color_grading_desc.color_filter = COLOR4_WHITE;

	// Tonemap.
	memset((void *)&_tonemap_desc, 0, sizeof(_tonemap_desc));
	_tonemap_desc.type = TonemapType::REINHARD;

	// Vignette.
	memset((void *)&_vignette_desc, 0, sizeof(_vignette_desc));
	_vignette_desc.radius = 0.6f;
	_vignette_desc.softness = 0.6f;
	_vignette_desc.roundness = 2.0f;
	_vignette_desc.color = COLOR4_BLACK;
	_vignette_desc.color.w = 0.8f;
	_vignette_desc.center = { 0.5f, 0.5f };
}

RenderWorld::~RenderWorld()
{
	_unit_manager->unregister_destroy_callback(&_unit_destroy_callback);

	_mesh_manager.destroy();
	_sprite_manager.destroy();
	_lod_group_manager.destroy();
	_light_manager.destroy();
	_decal_manager.destroy();

	_marker = 0;
}

MeshId RenderWorld::mesh_create(UnitId unit, const MeshRendererDesc &mrd)
{
	u32 unit_index = 0;
	_mesh_manager.create_instances(&mrd, 1, &unit, &unit_index);
	return mesh_instance(unit);
}

void RenderWorld::mesh_destroy(MeshId mesh)
{
	_lod_group_manager.detach_mesh(mesh);
	_mesh_manager.destroy(mesh);
}

MeshId RenderWorld::mesh_instance(UnitId unit)
{
	return _mesh_manager.mesh(unit);
}

void RenderWorld::mesh_set_geometry(MeshId mesh, StringId64 mesh_resource, StringId32 geometry)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	const MeshResource *mr = (MeshResource *)_resource_manager->get(RESOURCE_TYPE_MESH, mesh_resource);
	_mesh_manager.set_geometry(mesh_i, mr, geometry);
}

static void mesh_update_bounds(RenderWorld &render_world, u32 mesh_i)
{
	RenderWorld::MeshManager &mesh_manager = render_world._mesh_manager;
	RenderWorld::MeshManager::MeshInstanceData &mesh_data = mesh_manager._data;
	const MeshGeometry *geometry = mesh_data.geometry[mesh_i];
	const MeshAnimationBounds *bounds = NULL;
	const AnimationSkeletonInstance *skeleton = mesh_data.skeleton[mesh_i];
	if (skeleton != NULL) {
		const MeshResource *mesh_resource = (const MeshResource *)render_world._resource_manager->get(RESOURCE_TYPE_MESH, skeleton->mesh_resource);
		if (mesh_data.resource[mesh_i] == mesh_resource) {
			const StringId32 geometry_name = mesh_data.geometry_name[mesh_i];
			for (u32 i = 0; i < skeleton->num_bounds; ++i) {
				if (skeleton->geometry_names[i] == geometry_name) {
					bounds = &skeleton->bounds[i];
					break;
				}
			}
		}
	}

	mesh_data.obb[mesh_i] = bounds != NULL ? bounds->obb : geometry->obb;
	mesh_data.sphere[mesh_i] = bounds != NULL ? bounds->sphere : geometry->sphere;
	mesh_data.flags[mesh_i] |= RenderableFlags::DIRTY;
	mesh_manager._dirty = true;

	const UnitId lod_group_unit = mesh_data.lod_group_unit[mesh_i];
	if (lod_group_unit == UNIT_INVALID)
		return;

	RenderWorld::LodGroupManager &lod_group_manager = render_world._lod_group_manager;
	const LodGroupId lod_group = lod_group_manager.lod_group(lod_group_unit);
	CE_ENSURE(is_valid(lod_group));
	lod_group_manager.update_bounds(lod_group.i);
	lod_group_manager._data.flags[lod_group.i] |= RenderableFlags::DIRTY;
	lod_group_manager._dirty = true;
}

void RenderWorld::mesh_set_skeleton(MeshId mesh, const AnimationSkeletonInstance *skeleton)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	if (skeleton != NULL) {
		const MeshResource *mesh_resource = (const MeshResource *)_resource_manager->get(RESOURCE_TYPE_MESH, skeleton->mesh_resource);
		const MeshGeometry *geometry = _mesh_manager._data.geometry[mesh_i];
		if (_mesh_manager._data.resource[mesh_i] != mesh_resource
			|| !geometry->layout.has(bgfx::Attrib::Indices)
			)
			return;
	} else if (_mesh_manager._data.skeleton[mesh_i] == NULL) {
		return;
	}

	if (skeleton != NULL)
		CE_ASSERT(skeleton->num_bones > 0 && skeleton->num_bones <= MESH_SKELETON_MAX_BONES, "Invalid skeleton size");
	_mesh_manager._data.skeleton[mesh_i] = skeleton;

	if (skeleton != NULL) {
		const UnitId unit = _mesh_manager._data.unit[mesh_i];
		const TransformId ti = _scene_graph->instance(unit);
		_scene_graph->set_local_pose(ti, MATRIX4X4_IDENTITY);
		_mesh_manager._data.world[mesh_i] = _scene_graph->world_pose(ti);
		const LodGroupId lod_group = _lod_group_manager.lod_group(unit);
		if (is_valid(lod_group))
			_lod_group_manager._data.world[lod_group.i] = _mesh_manager._data.world[mesh_i];
	}
	mesh_update_bounds(*this, mesh_i);
}

Material *RenderWorld::mesh_material(MeshId mesh, StringId32 slot)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	Material *material = slot._id != 0
		? _mesh_manager.material(mesh_i, slot)
		: _mesh_manager._data.bindings[mesh_i].material
		;
	CE_ASSERT(material != NULL, "Mesh material slot not found");
	return material;
}

void RenderWorld::mesh_set_material(MeshId mesh, StringId32 slot, StringId64 material_resource)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	_mesh_manager.set_material(mesh_i, slot, material_resource);
	_mesh_manager.update_draw_bindings(mesh_i);
}

bool RenderWorld::mesh_has_material(MeshId mesh, StringId32 slot)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	for (u32 i = mesh_i; i != UINT32_MAX; i = _mesh_manager._data.bindings[i].next) {
		if (_mesh_manager._data.slots[i] == slot)
			return true;
	}
	return false;
}

void RenderWorld::mesh_set_visible(MeshId mesh, bool visible)
{
	const u32 mesh_i = _mesh_manager.index(mesh);

	bool prev_visible = (_mesh_manager._data.flags[mesh_i] & RenderableFlags::VISIBLE) != 0;

	if (prev_visible == visible)
		return;

	if (visible)
		_mesh_manager._data.flags[mesh_i] |= RenderableFlags::VISIBLE;
	else
		_mesh_manager._data.flags[mesh_i] &= ~RenderableFlags::VISIBLE;

	_mesh_manager._data.flags[mesh_i] |= RenderableFlags::DIRTY;
	_mesh_manager._dirty = true;
}

void RenderWorld::mesh_set_cast_shadows(MeshId mesh, bool cast_shadows)
{
	const u32 mesh_i = _mesh_manager.index(mesh);

	bool prev_cast_shadows = (_mesh_manager._data.flags[mesh_i] & RenderableFlags::SHADOW_CASTER) != 0;

	if (prev_cast_shadows == cast_shadows)
		return;

	if (cast_shadows)
		_mesh_manager._data.flags[mesh_i] |= RenderableFlags::SHADOW_CASTER;
	else
		_mesh_manager._data.flags[mesh_i] &= ~RenderableFlags::SHADOW_CASTER;

	_mesh_manager._data.flags[mesh_i] |= RenderableFlags::DIRTY;
	_mesh_manager._dirty = true;
}

void RenderWorld::mesh_set_render_layer(MeshId mesh, u32 render_layer)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	_mesh_manager._data.mesh[mesh_i].render_layer = render_layer;
}

OBB RenderWorld::mesh_obb(MeshId mesh)
{
	const u32 mesh_i = _mesh_manager.index(mesh);

	const Matrix4x4 &world = _mesh_manager._data.world[mesh_i];
	const OBB &obb = _mesh_manager._data.obb[mesh_i];

	OBB o;
	o.tm = obb.tm * world;
	o.half_extents = obb.half_extents;

	return o;
}

f32 RenderWorld::mesh_cast_ray(MeshId mesh, const Vector3 &from, const Vector3 &dir)
{
	const u32 mesh_i = _mesh_manager.index(mesh);
	const MeshGeometry *mg = _mesh_manager._data.geometry[mesh_i];
	if (mg->indices.stride == sizeof(u32)) {
		return ray_mesh_intersection(from
			, dir
			, _mesh_manager._data.world[mesh_i]
			, mg->vertices.data
			, mg->vertices.stride
			, (const u32 *)mg->indices.data
			, mg->indices.num
			);
	}
	return ray_mesh_intersection(from
		, dir
		, _mesh_manager._data.world[mesh_i]
		, mg->vertices.data
		, mg->vertices.stride
		, (const u16 *)mg->indices.data
		, mg->indices.num
		);
}

SpriteId RenderWorld::sprite_create(UnitId unit, const SpriteRendererDesc &srd)
{
	u32 unit_index = 0;
	_sprite_manager.create_instances(&srd, 1, &unit, &unit_index);
	return sprite_instance(unit);
}

void RenderWorld::sprite_destroy(SpriteId sprite)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	_sprite_manager.destroy(sprite);
}

SpriteId RenderWorld::sprite_instance(UnitId unit)
{
	return _sprite_manager.sprite(unit);
}

void RenderWorld::sprite_set_sprite(SpriteId sprite, StringId64 sprite_resource_name)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	const SpriteResource *resource = (SpriteResource *)_resource_manager->get(RESOURCE_TYPE_SPRITE, sprite_resource_name);
	_sprite_manager._data.resource[sprite.i] = resource;

	_sprite_manager._data.obb[sprite.i] = resource->obb;
	_sprite_manager._data.sphere[sprite.i] = resource->sphere;
	_sprite_manager._data.flags[sprite.i] |= RenderableFlags::DIRTY;
	_sprite_manager._dirty = true;
}

Material *RenderWorld::sprite_material(SpriteId sprite)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	return _sprite_manager._data.material[sprite.i];
}

void RenderWorld::sprite_set_material(SpriteId sprite, StringId64 id)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	const MaterialResource *mat_res = (MaterialResource *)_resource_manager->get(RESOURCE_TYPE_MATERIAL, id);
	_sprite_manager._data.material[sprite.i] = _material_manager->create_material(mat_res);
#if CROWN_CAN_RELOAD
	_sprite_manager._data.material_resource[sprite.i] = mat_res;
#endif
}

void RenderWorld::sprite_set_frame(SpriteId sprite, u32 index)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	_sprite_manager._data.frame[sprite.i] = index;
}

void RenderWorld::sprite_set_visible(SpriteId sprite, bool visible)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");

	bool prev_visible = (_sprite_manager._data.flags[sprite.i] & RenderableFlags::VISIBLE) != 0;

	if (prev_visible == visible)
		return;

	if (visible)
		_sprite_manager._data.flags[sprite.i] |= RenderableFlags::VISIBLE;
	else
		_sprite_manager._data.flags[sprite.i] &= ~RenderableFlags::VISIBLE;

	_sprite_manager._data.flags[sprite.i] |= RenderableFlags::DIRTY;
	_sprite_manager._dirty = true;
}

void RenderWorld::sprite_flip_x(SpriteId sprite, bool flip)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	if (flip)
		_sprite_manager._data.flags[sprite.i] |= RenderableFlags::SPRITE_FLIP_X;
	else
		_sprite_manager._data.flags[sprite.i] &= ~RenderableFlags::SPRITE_FLIP_X;
}

void RenderWorld::sprite_flip_y(SpriteId sprite, bool flip)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	if (flip)
		_sprite_manager._data.flags[sprite.i] |= RenderableFlags::SPRITE_FLIP_Y;
	else
		_sprite_manager._data.flags[sprite.i] &= ~RenderableFlags::SPRITE_FLIP_Y;
}

void RenderWorld::sprite_set_layer(SpriteId sprite, u32 layer)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	_sprite_manager._data.layer[sprite.i] = layer;
}

void RenderWorld::sprite_set_depth(SpriteId sprite, u32 depth)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");
	_sprite_manager._data.depth[sprite.i] = depth;
}

OBB RenderWorld::sprite_obb(SpriteId sprite)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");

	OBB obb;
	obb::transform(obb
		, _sprite_manager._data.obb[sprite.i]
		, _sprite_manager._data.world[sprite.i]
		);
	return obb;
}

f32 RenderWorld::sprite_cast_ray(SpriteId sprite, const Vector3 &from, const Vector3 &dir, u32 &layer, u32 &depth)
{
	CE_ASSERT(sprite.i < _sprite_manager._data.size, "Index out of bounds");

	const SpriteManager::SpriteInstanceData &sid = _sprite_manager._data;
	const f32 *frame = sprite_resource::frame_data(sid.resource[sprite.i], sid.frame[sprite.i] % sid.resource[sprite.i]->num_frames);

	const f32 vertices[] =
	{
		frame[ 0], frame[ 1], frame[ 2],
		frame[ 5], frame[ 6], frame[ 7],
		frame[10], frame[11], frame[12],
		frame[15], frame[16], frame[17]
	};

	const u16 indices[] =
	{
		0, 1, 2,
		0, 2, 3
	};

	layer = _sprite_manager._data.layer[sprite.i];
	depth = _sprite_manager._data.depth[sprite.i];

	return ray_mesh_intersection(from
		, dir
		, _sprite_manager._data.world[sprite.i]
		, vertices
		, sizeof(Vector3)
		, indices
		, 6
		);
}

LodGroupId RenderWorld::lod_group_instance(UnitId unit)
{
	return _lod_group_manager.lod_group(unit);
}

LodGroupId RenderWorld::lod_group_create(UnitId unit, s32 level, LodFadeMode::Enum mode, const UnitId *mesh_units, const f32 *screen_sizes, u32 num_levels)
{
	CE_ASSERT(mode < LodFadeMode::COUNT, "Invalid LOD fade mode");

	const u32 level_count = max(num_levels, 1u);

	TempAllocator4096 ta;
	Array<UnitId> unit_lookup(ta);
	Array<char> data(ta);
	array::resize(unit_lookup, level_count + 1);
	array::resize(data, sizeof(LodGroupDesc) + level_count * sizeof(LodDesc));

	unit_lookup[0] = unit;
	const u32 unit_index = 0;

	LodGroupDesc *desc = (LodGroupDesc *)array::begin(data);
	desc->num_levels = level_count;
	desc->fade_mode = mode;
	desc->level = level;

	LodDesc *levels = (LodDesc *)(desc + 1);
	for (u32 i = 0; i < level_count; ++i) {
		const bool has_mesh = i < num_levels && mesh_units[i] != UNIT_INVALID;
		unit_lookup[i + 1] = has_mesh ? mesh_units[i] : UNIT_INVALID;
		levels[i].unit_index = has_mesh ? i + 1 : UINT32_MAX;
		levels[i].screen_size = i < num_levels ? screen_sizes[i] : 1.0f;
	}

	_lod_group_manager.create_instances(array::begin(data), 1, array::begin(unit_lookup), &unit_index);
	return lod_group_instance(unit);
}

void RenderWorld::lod_group_destroy(LodGroupId lod_group)
{
	CE_ASSERT(lod_group.i < _lod_group_manager._data.size, "Index out of bounds");
	_lod_group_manager.destroy(lod_group);
}

OBB RenderWorld::lod_group_obb(LodGroupId lod_group)
{
	CE_ASSERT(lod_group.i < _lod_group_manager._data.size, "Index out of bounds");
	return _lod_group_manager._data.obb[lod_group.i];
}

void RenderWorld::lod_group_set_obb(LodGroupId lod_group, const OBB &obb)
{
	CE_ASSERT(lod_group.i < _lod_group_manager._data.size, "Index out of bounds");

	_lod_group_manager._data.obb[lod_group.i] = obb;
	_lod_group_manager._data.sphere[lod_group.i] = obb_sphere(_lod_group_manager._data.obb[lod_group.i]);
	_lod_group_manager._data.flags[lod_group.i] |= RenderableFlags::DIRTY;
	_lod_group_manager._dirty = true;
}

void RenderWorld::lod_group_set_level(LodGroupId lod_group, s32 level)
{
	CE_ASSERT(lod_group.i < _lod_group_manager._data.size, "Index out of bounds");
	CE_ASSERT(level >= -1, "Level must be -1 or positive");
	_lod_group_manager._data.level[lod_group.i] = clamp(level, -1, (s32)_lod_group_manager._data.level_count[lod_group.i] - 1);
}

void RenderWorld::lod_group_set_mode(LodGroupId lod_group, LodFadeMode::Enum mode)
{
	CE_ASSERT(lod_group.i < _lod_group_manager._data.size, "Index out of bounds");
	CE_ASSERT(mode < LodFadeMode::COUNT, "Invalid LOD fade mode");

	_lod_group_manager._data.fade_mode[lod_group.i] = mode;
	_lod_group_manager._data.previous_level[lod_group.i] = UINT32_MAX;
	_lod_group_manager._data.previous_mesh[lod_group.i] = { UINT32_MAX };
	_lod_group_manager._data.fade_time[lod_group.i] = 0.0f;
}

LightId RenderWorld::light_create(UnitId unit, const LightDesc &ld)
{
	u32 unit_index = 0;
	_light_manager.create_instances(&ld, 1, &unit, &unit_index);
	return light_instance(unit);
}

void RenderWorld::light_destroy(LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager.destroy(light);
}

LightId RenderWorld::light_instance(UnitId unit)
{
	return _light_manager.light(unit);
}

Color4 RenderWorld::light_color(LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	Vector3 c = _light_manager._data.shader[light.i].color;
	return { c.x, c.y, c.z, 0.0f };
}

LightType::Enum RenderWorld::light_type(LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	return (LightType::Enum)_light_manager._data.type[light.i];
}

f32 RenderWorld::light_range(LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	return _light_manager._data.shader[light.i].range;
}

f32 RenderWorld::light_intensity(LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	return _light_manager._data.shader[light.i].intensity;
}

f32 RenderWorld::light_spot_angle(LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	return _light_manager._data.shader[light.i].spot_angle;
}

f32 RenderWorld::light_shadow_bias(f32 &normal_bias, LightId light)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	normal_bias = _light_manager._data.shader[light.i].shadow_bias_normal / s_bias_scale[_light_manager._data.type[light.i]].normal_bias;
	return _light_manager._data.shader[light.i].shadow_bias / s_bias_scale[_light_manager._data.type[light.i]].depth_bias;
}

void RenderWorld::light_set_color(LightId light, const Color4 &col)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager._data.shader[light.i].color = { col.x, col.y, col.z };
}

void RenderWorld::light_set_type(LightId light, LightType::Enum type)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");

	u32 prev_type = _light_manager._data.type[light.i];

	if (prev_type == type)
		return;

	LightManager::ShaderData &shader = _light_manager._data.shader[light.i];
	shader.shadow_bias *= s_bias_scale[type].depth_bias / s_bias_scale[prev_type].depth_bias;
	shader.shadow_bias_normal *= s_bias_scale[type].normal_bias / s_bias_scale[prev_type].normal_bias;
	_light_manager._data.type[light.i] = type;
	_light_manager._data.flag[light.i] |= RenderableFlags::DIRTY;
	_light_manager._dirty = true;
}

void RenderWorld::light_set_range(LightId light, f32 range)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager._data.shader[light.i].range = range;
	_light_manager._data.flag[light.i] |= RenderableFlags::DIRTY;
	_light_manager._dirty = true;
}

void RenderWorld::light_set_intensity(LightId light, f32 intensity)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager._data.shader[light.i].intensity = intensity;
}

void RenderWorld::light_set_spot_angle(LightId light, f32 angle)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager._data.shader[light.i].spot_angle = angle;
	_light_manager._data.flag[light.i] |= RenderableFlags::DIRTY;
	_light_manager._dirty = true;
}

void RenderWorld::light_set_shadow_bias(LightId light, f32 bias_depth, f32 bias_normal)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager._data.shader[light.i].shadow_bias = bias_depth * s_bias_scale[_light_manager._data.type[light.i]].depth_bias;
	_light_manager._data.shader[light.i].shadow_bias_normal = bias_normal * s_bias_scale[_light_manager._data.type[light.i]].normal_bias;
}

static const TextureResource *projection_texture(ResourceManager &rm, StringId64 name)
{
	if (name == RESOURCE_NAME_INVALID)
		return NULL;

	// Bundled textures require their owning package. Loose textures can autoload.
	const u32 flags = rm._resource_loader->_is_bundle
		? u32(ResourceManager::CanGetFlags::STRICT)
		: 0u
		;
	if (!rm.can_get(RESOURCE_TYPE_TEXTURE, name, flags))
		return NULL;

	return (const TextureResource *)rm.get(RESOURCE_TYPE_TEXTURE, name);
}

static ProjectionTexture projection_texture_data(const TextureResource *texture)
{
	if (texture == NULL)
		return { BGFX_INVALID_HANDLE, 0, 0, 0 };

	return { texture->handle, texture->width, texture->height, texture->generation };
}

void RenderWorld::light_set_cookie(LightId light, StringId64 cookie)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");

	const TextureResource *texture = projection_texture(*_resource_manager, cookie);
	_light_manager._data.cookie_data[light.i] = projection_texture_data(texture);
#if CROWN_CAN_RELOAD
	_light_manager._data.cookie_resource[light.i] = texture;
#endif
}

void RenderWorld::light_remove_cookie(LightId light)
{
	light_set_cookie(light, RESOURCE_NAME_INVALID);
}

void RenderWorld::light_set_cookie_scale_and_offset(LightId light, f32 scale, const Vector2 &offset)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager._data.shader[light.i].cookie_transform = {
		scale,
		offset.x,
		offset.y,
		1.0f / max(scale, 0.001f)
	};
}

void RenderWorld::light_set_cast_shadows(LightId light, bool cast_shadows)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");

	bool prev_cast_shadows = (_light_manager._data.flag[light.i] & RenderableFlags::SHADOW_CASTER) != 0;

	if (prev_cast_shadows == cast_shadows)
		return;

	if (cast_shadows)
		_light_manager._data.flag[light.i] |= RenderableFlags::SHADOW_CASTER;
	else
		_light_manager._data.flag[light.i] &= ~RenderableFlags::SHADOW_CASTER;

	_light_manager._dirty = true;
}

void RenderWorld::light_debug_draw(LightId light, DebugLine &dl, bool draw_bounds)
{
	CE_ASSERT(light.i < _light_manager._data.size, "Index out of bounds");
	_light_manager.debug_draw(light.i, 1, dl, draw_bounds);
}

DecalId RenderWorld::decal_create(UnitId unit, const DecalDesc &desc)
{
	const u32 unit_index = 0;
	_decal_manager.create_instances(&desc, 1, &unit, &unit_index);
	return decal_instance(unit);
}

void RenderWorld::decal_destroy(DecalId decal)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");
	_decal_manager.destroy(decal);
}

DecalId RenderWorld::decal_instance(UnitId unit)
{
	return _decal_manager.decal(unit);
}

void RenderWorld::decal_set_texture(DecalId decal, StringId64 texture)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");

	const TextureResource *resource = projection_texture(*_resource_manager, texture);
	_decal_manager._data.texture_data[decal.i] = projection_texture_data(resource);
#if CROWN_CAN_RELOAD
	_decal_manager._data.texture_resource[decal.i] = resource;
#endif
}

void RenderWorld::decal_set_color(DecalId decal, const Vector3 &color)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");
	_decal_manager._data.color[decal.i] = color;
}

void RenderWorld::decal_set_opacity(DecalId decal, f32 opacity)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");
	_decal_manager._data.opacity[decal.i] = clamp(opacity, 0.0f, 1.0f);
}

void RenderWorld::decal_set_sort_order(DecalId decal, u32 sort_order)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");
	_decal_manager._data.sort_order[decal.i] = sort_order;
}

void RenderWorld::decal_set_visible(DecalId decal, bool visible)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");

	const bool prev_visible = (_decal_manager._data.flags[decal.i] & RenderableFlags::VISIBLE) != 0;

	if (prev_visible == visible)
		return;

	if (visible)
		_decal_manager._data.flags[decal.i] |= RenderableFlags::VISIBLE;
	else
		_decal_manager._data.flags[decal.i] &= ~RenderableFlags::VISIBLE;

	_decal_manager._data.flags[decal.i] |= RenderableFlags::DIRTY;
	_decal_manager._dirty = true;
}

void RenderWorld::decal_set_cull_mask(DecalId decal, u32 cull_mask)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");
	_decal_manager._data.cull_mask[decal.i] = cull_mask;
}

OBB RenderWorld::decal_obb(DecalId decal)
{
	CE_ASSERT(decal.i < _decal_manager._data.size, "Index out of bounds");
	return { _decal_manager._data.world[decal.i], s_decal_obb.half_extents };
}

void RenderWorld::fog_create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const FogDesc *fogs = (FogDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];

		_fog_unit = unit;
		_fog = { 0u };
		_fog_desc = fogs[i];
	}
}

FogId RenderWorld::fog_create(UnitId unit, const FogDesc &desc)
{
	u32 unit_lookup = 0;
	fog_create_instances(&desc, 1, &unit, &unit_lookup);
	return fog_instance(unit);
}

void RenderWorld::fog_destroy(FogId fog)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc = {};
	_fog = { UINT32_MAX };
	_fog_unit = UNIT_INVALID;
}

FogId RenderWorld::fog_instance(UnitId unit)
{
	if (_fog_unit == unit)
		return _fog;

	return { UINT32_MAX };
}

void RenderWorld::fog_set_color(FogId fog, Vector3 color)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc.color = color;
}

void RenderWorld::fog_set_density(FogId fog, float density)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc.density = density;
}

void RenderWorld::fog_set_range_min(FogId fog, float range)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc.range_min = range;
}

void RenderWorld::fog_set_range_max(FogId fog, float range)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc.range_max = range;
}

void RenderWorld::fog_set_sun_blend(FogId fog, float sun_blend)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc.sun_blend = sun_blend;
}

void RenderWorld::fog_set_enabled(FogId fog, bool enable)
{
	CE_ASSERT(fog.i == _fog.i, "Instance not found");
	CE_UNUSED(fog);
	_fog_desc.enabled = (f32)enable;
}

void RenderWorld::global_lighting_create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const GlobalLightingDesc *global_lightings = (GlobalLightingDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];

		_global_lighting_desc = global_lightings[i];
		_global_lighting_unit = unit;
	}
}

GlobalLightingId RenderWorld::global_lighting_create(UnitId unit, const GlobalLightingDesc &desc)
{
	u32 unit_lookup = 0;
	global_lighting_create_instances(&desc, 1, &unit, &unit_lookup);
	return global_lighting_instance(unit);
}

GlobalLightingId RenderWorld::global_lighting_instance(UnitId unit)
{
	if (_global_lighting_unit == unit)
		return { 0 };

	return { UINT32_MAX };
}

void RenderWorld::global_lighting_destroy(u32 global_lighting)
{
	CE_UNUSED(global_lighting);
	_global_lighting_desc = {};
	_global_lighting_desc.shadow_distance = GLOBAL_LIGHTING_DEFAULT_SHADOW_DISTANCE;
	_global_lighting_unit = UNIT_INVALID;
}

void RenderWorld::global_lighting_set_skydome_map(StringId64 texture_name)
{
	_global_lighting_desc.skydome_map = texture_name;
}

void RenderWorld::global_lighting_set_skydome_intensity(f32 intensity)
{
	_global_lighting_desc.skydome_intensity = intensity;
}

void RenderWorld::global_lighting_set_ambient_color(Color4 color)
{
	_global_lighting_desc.ambient_color = { color.x, color.y, color.z };
}

void RenderWorld::global_lighting_set_shadow_distance(f32 distance)
{
	_global_lighting_desc.shadow_distance = max(distance, 0.0f);
}

void RenderWorld::bloom_create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const BloomDesc *blooms = (BloomDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];

		_bloom_desc = blooms[i];
		_bloom_unit = unit;
	}
}

BloomId RenderWorld::bloom_create(UnitId unit, const BloomDesc &desc)
{
	u32 unit_lookup = 0;
	bloom_create_instances(&desc, 1, &unit, &unit_lookup);
	return bloom_instance(unit);
}

void RenderWorld::bloom_destroy(u32 bloom)
{
	CE_UNUSED(bloom);
	_bloom_desc = {};
	_bloom_unit = UNIT_INVALID;
}

BloomId RenderWorld::bloom_instance(UnitId unit)
{
	if (_bloom_unit == unit)
		return { 0 };

	return { UINT32_MAX };
}

void RenderWorld::bloom_set_enabled(bool enabled)
{
	_bloom_desc.enabled = enabled;
}

void RenderWorld::bloom_set_weight(float weight)
{
	_bloom_desc.weight = weight;
}

void RenderWorld::bloom_set_intensity(float intensity)
{
	_bloom_desc.intensity = intensity;
}

void RenderWorld::bloom_set_threshold(float threshold)
{
	_bloom_desc.threshold = threshold;
}

void RenderWorld::color_grading_create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const ColorGradingDesc *color_gradings = (ColorGradingDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];

		_color_grading_desc = color_gradings[i];
		_color_grading_unit = unit;
	}
}

ColorGradingId RenderWorld::color_grading_create(UnitId unit, const ColorGradingDesc &desc)
{
	u32 unit_lookup = 0;
	color_grading_create_instances(&desc, 1, &unit, &unit_lookup);
	return color_grading_instance(unit);
}

void RenderWorld::color_grading_destroy(u32 color_grading)
{
	CE_UNUSED(color_grading);
	_color_grading_desc = {};
	_color_grading_desc.contrast = 1.0f;
	_color_grading_desc.saturation = 1.0f;
	_color_grading_desc.color_filter = COLOR4_WHITE;
	_color_grading_unit = UNIT_INVALID;
}

ColorGradingId RenderWorld::color_grading_instance(UnitId unit)
{
	if (_color_grading_unit == unit)
		return { 0 };

	return { UINT32_MAX };
}

void RenderWorld::color_grading_set_enabled(bool enabled)
{
	_color_grading_desc.enabled = enabled ? 1.0f : 0.0f;
}

void RenderWorld::color_grading_set_exposure_bias(float exposure_bias)
{
	_color_grading_desc.exposure_bias = exposure_bias;
}

void RenderWorld::color_grading_set_contrast(float contrast)
{
	_color_grading_desc.contrast = clamp(contrast, 0.0f, 2.0f);
}

void RenderWorld::color_grading_set_saturation(float saturation)
{
	_color_grading_desc.saturation = clamp(saturation, 0.0f, 2.0f);
}

void RenderWorld::color_grading_set_color_filter(Color4 color_filter)
{
	_color_grading_desc.color_filter = color_filter;
}

void RenderWorld::tonemap_create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const TonemapDesc *tonemaps = (TonemapDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];

		_tonemap_desc = tonemaps[i];
		_tonemap_unit = unit;
	}
}

TonemapId RenderWorld::tonemap_create(UnitId unit, const TonemapDesc &desc)
{
	u32 unit_lookup = 0;
	tonemap_create_instances(&desc, 1, &unit, &unit_lookup);
	return tonemap_instance(unit);
}

void RenderWorld::tonemap_destroy(u32 tonemap)
{
	CE_UNUSED(tonemap);
	_tonemap_desc = {};
	_tonemap_unit = UNIT_INVALID;
}

TonemapId RenderWorld::tonemap_instance(UnitId unit)
{
	if (_tonemap_unit == unit)
		return { 0 };

	return { UINT32_MAX };
}

void RenderWorld::tonemap_set_type(TonemapType::Enum type)
{
	_tonemap_desc.type = (f32)type;
}

void RenderWorld::vignette_create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const VignetteDesc *vignettes = (VignetteDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];

		_vignette_desc = vignettes[i];
		_vignette_unit = unit;
	}
}

VignetteId RenderWorld::vignette_create(UnitId unit, const VignetteDesc &desc)
{
	u32 unit_lookup = 0;
	vignette_create_instances(&desc, 1, &unit, &unit_lookup);
	return vignette_instance(unit);
}

void RenderWorld::vignette_destroy(u32 vignette)
{
	CE_UNUSED(vignette);
	_vignette_desc = {};
	_vignette_unit = UNIT_INVALID;
}

VignetteId RenderWorld::vignette_instance(UnitId unit)
{
	if (_vignette_unit == unit)
		return { 0 };

	return { UINT32_MAX };
}

void RenderWorld::vignette_set_enabled(bool enabled)
{
	_vignette_desc.enabled = enabled;
}

void RenderWorld::vignette_set_radius(f32 radius)
{
	_vignette_desc.radius = clamp(radius, 0.0f, 1.0f);
}

void RenderWorld::vignette_set_softness(f32 softness)
{
	_vignette_desc.softness = softness;
}

void RenderWorld::vignette_set_roundness(f32 roundness)
{
	_vignette_desc.roundness = clamp(roundness, 0.001f, 64.0f);
}

void RenderWorld::vignette_set_color(Color4 color)
{
	_vignette_desc.color = color;
}

void RenderWorld::vignette_set_center(Vector2 center)
{
	_vignette_desc.center.x = clamp(center.x, 0.0f, 1.0f);
	_vignette_desc.center.y = clamp(center.y, 0.0f, 1.0f);
}

void RenderWorld::update_transforms(const UnitId *begin, const UnitId *end, const Matrix4x4 *world)
{
	MeshManager::MeshInstanceData &mid = _mesh_manager._data;
	SpriteManager::SpriteInstanceData &sid = _sprite_manager._data;
	LightManager::LightInstanceData &lid = _light_manager._data;
	LodGroupManager::LodGroupInstanceData &lgd = _lod_group_manager._data;
	DecalManager::DecalInstanceData &did = _decal_manager._data;

	for (; begin != end; ++begin, ++world) {
		if (_mesh_manager.has(*begin)) {
			MeshId mesh = _mesh_manager.mesh(*begin);
			const u32 mesh_i = _mesh_manager.index(mesh);
			mid.world[mesh_i] = *world;

			_mesh_manager._data.flags[mesh_i] |= RenderableFlags::DIRTY;
			_mesh_manager._dirty = true;
		}

		if (_sprite_manager.has(*begin)) {
			SpriteId sprite = _sprite_manager.sprite(*begin);
			sid.world[sprite.i] = *world;

			_sprite_manager._data.flags[sprite.i] |= RenderableFlags::DIRTY;
			_sprite_manager._dirty = true;
		}

		if (_lod_group_manager.has(*begin)) {
			LodGroupId lod_group = _lod_group_manager.lod_group(*begin);
			lgd.world[lod_group.i] = *world;
			lgd.flags[lod_group.i] |= RenderableFlags::DIRTY;
			_lod_group_manager._dirty = true;
		}

		if (_light_manager.has(*begin)) {
			LightId light = _light_manager.light(*begin);

			lid.world[light.i] = *world;

			Vector3 pos = translation(*world);
			Vector3 dir = -z(*world);
			normalize(dir);

			lid.shader[light.i].position = pos;
			lid.shader[light.i].direction = dir;

			lid.flag[light.i] |= RenderableFlags::DIRTY;
			_light_manager._dirty = true;
		}

		if (_decal_manager.has(*begin)) {
			DecalId decal = _decal_manager.decal(*begin);
			did.world[decal.i] = *world;
			did.flags[decal.i] |= RenderableFlags::DIRTY;
			_decal_manager._dirty = true;
		}
	}
}

// From BGFX's 16-shadowmaps example.
static void mtxYawPitchRoll(f32 *_result
	, f32 _yaw
	, f32 _pitch
	, f32 _roll
	)
{
	f32 sroll  = bx::sin(_roll);
	f32 croll  = bx::cos(_roll);
	f32 spitch = bx::sin(_pitch);
	f32 cpitch = bx::cos(_pitch);
	f32 syaw   = bx::sin(_yaw);
	f32 cyaw   = bx::cos(_yaw);

	_result[ 0] = sroll * spitch * syaw + croll * cyaw;
	_result[ 1] = sroll * cpitch;
	_result[ 2] = sroll * spitch * cyaw - croll * syaw;
	_result[ 3] = 0.0f;
	_result[ 4] = croll * spitch * syaw - sroll * cyaw;
	_result[ 5] = croll * cpitch;
	_result[ 6] = croll * spitch * cyaw + sroll * syaw;
	_result[ 7] = 0.0f;
	_result[ 8] = cpitch * syaw;
	_result[ 9] = -spitch;
	_result[10] = cpitch * cyaw;
	_result[11] = 0.0f;
	_result[12] = 0.0f;
	_result[13] = 0.0f;
	_result[14] = 0.0f;
	_result[15] = 1.0f;
}

void RenderWorld::sync_cullable_sets()
{
	ENTER_PROFILE_SCOPE("RenderWorld::sync_cullable_sets");

	MeshManager::MeshInstanceData &mid = _mesh_manager._data;
	SpriteManager::SpriteInstanceData &sid = _sprite_manager._data;
	LodGroupManager::LodGroupInstanceData &lgid = _lod_group_manager._data;
	LightManager::LightInstanceData &lid = _light_manager._data;
	DecalManager::DecalInstanceData &did = _decal_manager._data;
	bool cullable_objects_dirty = _lod_group_manager._dirty;
	bool cullable_shadow_casters_dirty = false;

	// Keep DIRTY set until every culling set has consumed it.

	if (_mesh_manager._dirty) {
		for (u32 i = 0; i < mid.size; ++i) {
			if ((mid.flags[i] & RenderableFlags::DIRTY) == 0)
				continue;

			const u32 flags = mid.flags[i] & ~RenderableFlags::DIRTY;
			const u32 prev_flags = mid.prev_flags[i] & ~RenderableFlags::DIRTY;
			const u32 cull_flags = (flags &RenderableFlags::SKIP_CULLING) == 0 ? flags : 0;
			const u32 prev_cull_flags = (prev_flags &RenderableFlags::SKIP_CULLING) == 0 ? prev_flags : 0;
			const u32 changed = (cull_flags ^ prev_cull_flags)
				& (RenderableFlags::VISIBLE | RenderableFlags::SHADOW_CASTER)
				;
			cullable_objects_dirty |= (cull_flags &RenderableFlags::VISIBLE) != 0;
			cullable_shadow_casters_dirty |= (cull_flags &RenderableFlags::SHADOW_CASTER) != 0;

			if ((changed &RenderableFlags::VISIBLE) != 0) {
				if ((cull_flags &RenderableFlags::VISIBLE) != 0)
					culling_set::add(_cullable_objects, { mid.world[i], mid.sphere[i], mid.obb[i], i, CullableType::MESH });
				else
					culling_set::remove(_cullable_objects, CullableType::MESH, i);
			}

			if ((changed &RenderableFlags::SHADOW_CASTER) != 0) {
				if ((cull_flags &RenderableFlags::SHADOW_CASTER) != 0)
					culling_set::add(_cullable_shadow_casters, { mid.world[i], mid.sphere[i], mid.obb[i], i, CullableType::MESH });
				else
					culling_set::remove(_cullable_shadow_casters, CullableType::MESH, i);
			}

			mid.prev_flags[i] = flags;
		}
	}

	if (_sprite_manager._dirty) {
		for (u32 i = 0; i < sid.size; ++i) {
			if ((sid.flags[i] & RenderableFlags::DIRTY) == 0)
				continue;

			const u32 flags = sid.flags[i] & ~RenderableFlags::DIRTY;
			const u32 prev_flags = sid.prev_flags[i] & ~RenderableFlags::DIRTY;
			const bool visibility_changed = ((flags ^ prev_flags) & RenderableFlags::VISIBLE) != 0;
			cullable_objects_dirty |= (flags &RenderableFlags::VISIBLE) != 0;

			if (visibility_changed) {
				if ((flags &RenderableFlags::VISIBLE) != 0)
					culling_set::add(_cullable_objects, { sid.world[i], sid.sphere[i], sid.obb[i], i, CullableType::SPRITE });
				else
					culling_set::remove(_cullable_objects, CullableType::SPRITE, i);
			}

			sid.prev_flags[i] = flags;
		}
	}

	if (_light_manager._dirty) {
		culling_set::clear(_cullable_lights);

		for (u32 i = 0; i < lid.size; ++i) {
			const bool is_local_light = lid.type[i] == LightType::OMNI
				|| lid.type[i] == LightType::SPOT
				;
			if (is_local_light) {
				const Sphere sphere = local_sphere(_light_manager, i);
				culling_set::add(_cullable_lights, { lid.world[i], sphere, { MATRIX4X4_IDENTITY, VECTOR3_ZERO }, i, CullableType::LIGHT });
			}

			lid.prev_flags[i] = lid.flag[i] & ~RenderableFlags::DIRTY;
		}
	}

	if (_decal_manager._dirty) {
		for (u32 i = 0; i < did.size; ++i) {
			if ((did.flags[i] & RenderableFlags::DIRTY) == 0)
				continue;

			const u32 flags = did.flags[i] & ~RenderableFlags::DIRTY;
			const u32 prev_flags = did.prev_flags[i] & ~RenderableFlags::DIRTY;
			const bool visibility_changed = ((flags ^ prev_flags) & RenderableFlags::VISIBLE) != 0;
			cullable_objects_dirty |= (flags &RenderableFlags::VISIBLE) != 0;

			if (visibility_changed) {
				if ((flags &RenderableFlags::VISIBLE) != 0)
					culling_set::add(_cullable_objects
						, { did.world[i], s_decal_sphere, s_decal_obb, i, CullableType::DECAL }
						);
				else
					culling_set::remove(_cullable_objects, CullableType::DECAL, i);
			}

			did.prev_flags[i] = flags;
		}
	}

	if (cullable_objects_dirty)
		culling_set::sync_dirty(_cullable_objects, *this);
	if (cullable_shadow_casters_dirty)
		culling_set::sync_dirty(_cullable_shadow_casters, *this);

	if (_mesh_manager._dirty) {
		for (u32 i = 0; i < mid.size; ++i)
			mid.flags[i] &= ~RenderableFlags::DIRTY;
		_mesh_manager._dirty = false;
	}

	if (_sprite_manager._dirty) {
		for (u32 i = 0; i < sid.size; ++i)
			sid.flags[i] &= ~RenderableFlags::DIRTY;
		_sprite_manager._dirty = false;
	}

	if (_lod_group_manager._dirty) {
		for (u32 i = 0; i < lgid.size; ++i)
			lgid.flags[i] &= ~RenderableFlags::DIRTY;
		_lod_group_manager._dirty = false;
	}

	if (_light_manager._dirty) {
		for (u32 i = 0; i < lid.size; ++i)
			lid.flag[i] &= ~RenderableFlags::DIRTY;
		_light_manager._dirty = false;
	}

	if (_decal_manager._dirty) {
		for (u32 i = 0; i < did.size; ++i)
			did.flags[i] &= ~RenderableFlags::DIRTY;
		_decal_manager._dirty = false;
	}

	LEAVE_PROFILE_SCOPE();
}

struct VisibleDecal
{
	u32 cull_index;
	UnitId unit;
	u32 sort_order;
	u32 request;
};

static bool decal_nearer(const DecalSortKey &a, const DecalSortKey &b)
{
	return a.distance < b.distance
		|| (a.distance == b.distance && a.unit._idx < b.unit._idx)
		;
}

static bool decal_draw_order(const VisibleDecal &a, const VisibleDecal &b)
{
	return a.sort_order < b.sort_order
		|| (a.sort_order == b.sort_order && a.unit._idx < b.unit._idx)
		;
}

// Project the three half axes of a world-space box onto the world axes.
static AABB world_bounds(const OBB &box)
{
	const Vector3 center = translation(box.tm);
	const Vector3 a = x(box.tm)*box.half_extents.x;
	const Vector3 b = y(box.tm)*box.half_extents.y;
	const Vector3 c = z(box.tm)*box.half_extents.z;
	const Vector3 half = {
		fabs(a.x) + fabs(b.x) + fabs(c.x),
		fabs(a.y) + fabs(b.y) + fabs(c.y),
		fabs(a.z) + fabs(b.z) + fabs(c.z)
	};
	return { center - half, center + half };
}

struct ViewLighting
{
	Vector4 lights_num;
	u32 decal_offset;
	u32 num_decals;
	AABB decal_bounds[MAX_NUM_DECALS];
	u32 decal_cull_mask[MAX_NUM_DECALS];
	Color4 ambient_color;
	Vector3 sun_color;
	Matrix4x4 cascaded_lights[MAX_NUM_CASCADES];
	Vector4 cascade_shadow_texel_size;
};

static void bind_lighting(Pipeline &pipeline
	, const FogDesc &fog_desc
	, GlobalLightingDesc &global_lighting_desc
	, const ViewLighting &lighting
	)
{
	bgfx::setUniform(pipeline._ambient_color, &lighting.ambient_color);
	bgfx::setTexture(LIGHTS_DATA_SLOT, pipeline._lights_data, pipeline._lights_data_texture);
	bgfx::setTexture(CASCADED_SHADOW_MAP_SLOT, pipeline._u_cascaded_shadow_map, pipeline._sun_shadow_map_texture);
	bgfx::setUniform(pipeline._u_cascaded_lights, lighting.cascaded_lights, MAX_NUM_CASCADES);
	bgfx::setUniform(pipeline._u_cascade_shadow_texel_size, &lighting.cascade_shadow_texel_size);
	bgfx::setUniform(pipeline._u_shadow_map_params
		, pipeline._render_settings.shadow_map_params
		, countof(pipeline._render_settings.shadow_map_params)
		);
	const Vector4 fog_params[] =
	{
		{ fog_desc.color.x, fog_desc.color.y, fog_desc.color.z, fog_desc.density },
		{ fog_desc.range_min, fog_desc.range_max, fog_desc.sun_blend, fog_desc.enabled },
		{ lighting.sun_color.x, lighting.sun_color.y, lighting.sun_color.z, 0.0f }
	};
	bgfx::setUniform(pipeline._fog_data, fog_params, countof(fog_params));
	pipeline.set_local_lights_params_uniform();
	pipeline.set_global_lighting_params(&global_lighting_desc);
	bgfx::setTexture(LOCAL_LIGHTS_SHADOW_MAP_SLOT, pipeline._u_local_lights_shadow_map, pipeline._local_lights_shadow_map_texture);
	bgfx::setTexture(PROJECTION_ATLAS_SLOT
		, pipeline._projection_atlas._sampler
		, pipeline._projection_atlas._texture
		, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP
		);
}

static void draw_mesh(RenderWorld &rw
	, u32 object_id
	, u32 cull_index
	, u32 binding_i
	, u8 view_id
	, u32 depth
	, const ViewLighting &lighting
	)
{
	if (binding_i == UINT32_MAX)
		return;

	RenderWorld::MeshManager &mesh = rw._mesh_manager;
	Vector4 lights_num = lighting.lights_num;
	f32 indices[MAX_NUM_DECALS];
	u32 num_decals = 0;
	if (lighting.num_decals != 0 && view_id == View::MESH && cull_index != UINT32_MAX) {
		const u32 render_layer = mesh._data.mesh[object_id].render_layer;
		const AABB bounds = world_bounds(rw._cullable_objects.obb_w[cull_index]);
		for (u32 i = 0; i < lighting.num_decals; ++i) {
			if ((render_layer & lighting.decal_cull_mask[i]) == 0u)
				continue;

			const AABB &decal = lighting.decal_bounds[i];
			if (bounds.max.x < decal.min.x || bounds.min.x > decal.max.x
				|| bounds.max.y < decal.min.y || bounds.min.y > decal.max.y
				|| bounds.max.z < decal.min.z || bounds.min.z > decal.max.z
				)
				continue;

			indices[num_decals++] = f32(lighting.decal_offset + i);
		}
		lights_num.w = f32(num_decals);
		for (u32 i = num_decals; i % 4 != 0; ++i)
			indices[i] = 0.0f;
	}

	for (u32 i = binding_i; i != UINT32_MAX; i = mesh._data.bindings[i].next_draw) {
		bgfx::setUniform(rw._pipeline->_lights_num, &lights_num);
		if (num_decals != 0)
			bgfx::setUniform(rw._pipeline->_decal_indices, indices, (u16)((num_decals + 3)/4));
		bind_lighting(*rw._pipeline, rw._fog_desc, rw._global_lighting_desc, lighting);
		const RenderWorld::MeshManager::MaterialBinding &binding = mesh._data.bindings[i];
		mesh.set_instance_data(object_id, *rw._scene_graph, binding.index_offset, binding.num_indices);
		rw._pipeline->set_time_uniform(rw._time_origin);
		binding.material->bind(view_id, depth);
	}
}

void RenderWorld::render(f32 dt
	, const Matrix4x4 &view
	, const Matrix4x4 &cull_proj
	, const Matrix4x4 &persp
	, const Vector4 &viewport
	, UnitId skydome_unit
	, DebugLine &dl
	)
{
	ScopedProfileScope scope("RenderWorld::render");
	ViewLighting lighting;
	lighting.ambient_color = to_linear({ _global_lighting_desc.ambient_color.x
										 , _global_lighting_desc.ambient_color.y
										 , _global_lighting_desc.ambient_color.z
										 , 0.0f
		});

	LightManager &lm = _light_manager;
	LightManager::LightInstanceData &lid = lm._data;

	// Reset the cached transform indices and bone texture rows.
	memset(_mesh_manager._data.draw_cache, UINT32_MAX, sizeof(u32)*_mesh_manager._data.size);

	const bgfx::Caps *caps = bgfx::getCaps();
	Matrix4x4 inv_view = view;
	invert(inv_view);
	const Vector3 camera_pos = translation(inv_view);
	const Matrix4x4 view_proj = view * cull_proj;

	sync_cullable_sets();

	// Frustum culling of visible objects.
	Frustum view_frustum;
	frustum::from_matrix(view_frustum, view_proj, true, bx::Handedness::Right);
	culling_set::cull_spheres(_cullable_objects, view_frustum, 0, array::size(_cullable_objects.id));
	u32 visible_objects = culling_set::remove_culled(_cullable_objects);
	culling_set::cull_obbs(_cullable_objects
		, view_proj
		, array::begin(_cullable_objects.render)
		, 0
		, visible_objects
		);
	visible_objects = culling_set::remove_culled(_cullable_objects
		, array::begin(_cullable_objects.render)
		, visible_objects
		);
	const f32 object_contribution_threshold = _pipeline->_render_settings.object_contribution_culling_min_screen_size;
	if ((_pipeline->_render_settings.flags & RenderSettingsFlags::OBJECT_CONTRIBUTION_CULLING)
		&& object_contribution_threshold > 0.0f
		) {
		culling_set::cull_contributions(_cullable_objects
			, view_proj
			, viewport
			, object_contribution_threshold
			, array::begin(_cullable_objects.render)
			, 0
			, visible_objects
			);
		visible_objects = culling_set::remove_culled(_cullable_objects
			, array::begin(_cullable_objects.render)
			, visible_objects
			);
	}
	RECORD_FLOAT("world.visible_objects", (f32)visible_objects);

	// Limit shadow rendering independently from the camera far plane.
	Frustum shadow_frustum;
	frustum::from_matrix(shadow_frustum, cull_proj, true, bx::Handedness::Right);
	const f32 shadow_distance = max(_global_lighting_desc.shadow_distance, 0.0f);
	const f32 shadow_near_distance = fabs(shadow_frustum.planes[4].d);
	const f32 shadow_far_distance = min(fabs(shadow_frustum.planes[5].d), shadow_distance);
	shadow_frustum.planes[5].d = -shadow_far_distance;
	const bool shadow_range_valid = shadow_far_distance > shadow_near_distance;

	const f32 sy = caps->originBottomLeft ? 0.5f : -0.5f;
	const f32 sz = caps->homogeneousDepth ? 0.5f :  1.0f;
	const f32 tz = caps->homogeneousDepth ? 0.5f :  0.0f;
	const Matrix4x4 crop = {
		{ 0.5f, 0.0f, 0.0f, 0.0f },
		{ 0.0f,   sy, 0.0f, 0.0f },
		{ 0.0f, 0.0f, sz,   0.0f },
		{ 0.5f, 0.5f, tz,   1.0f }
	};

	const f32 s = caps->originBottomLeft ? 1.0f : -1.0f;
	const Matrix4x4 omni_bias[] = {
		{ // Horizontal strips.
			{ 0.5f, 0.0f,     0.0f, 0.0f },
			{ 0.0f, s *0.25f, 0.0f, 0.0f },
			{ 0.0f, 0.0f,     sz,   0.0f },
			{ 0.5f, 0.25f,    tz,   1.0f }
		},
		{ // Vertical strips.
			{ 0.25f, 0.0f,    0.0f, 0.0f },
			{ 0.0f,  s *0.5f, 0.0f, 0.0f },
			{ 0.0f,  0.0f,    sz,   0.0f },
			{ 0.25f, 0.5f,    tz,   1.0f }
		},
	};

	static const char *csm_names[] = { "world.csm_0", "world.csm_1", "world.csm_2", "world.csm_3" };
	CE_STATIC_ASSERT(countof(csm_names) == MAX_NUM_CASCADES);
	for (u32 i = 0; i < MAX_NUM_CASCADES; ++i)
		lighting.cascaded_lights[i] = MATRIX4X4_IDENTITY;
	lighting.cascade_shadow_texel_size = VECTOR4_ZERO;

	array::clear(lm._directional_lights);
	array::clear(lm._local_lights_spot);
	array::clear(lm._local_lights_omni);
	u32 num_lights = 0; // Total lights to render this frame.

	// Collect indices to all directional lights.
	for (u32 i = 0; i < lid.size; ++i) {
		if (lid.type[i] == LightType::DIRECTIONAL) {
			array::push_back(lm._directional_lights, i);
			lm._sort_keys[i] = -lid.shader[i].intensity;
		}
	}

	// Sort directional lights by intensity.
	std::sort(array::begin(lm._directional_lights)
		, array::end(lm._directional_lights)
		, LightSort{ array::begin(lm._sort_keys) });

	Pipeline::LightingData &data = *_pipeline->_lights_cpu;
	lighting.ambient_color.w = f32(data.num_light_vectors);
	const u32 available_lights = MAX_NUM_LIGHTS - data.num_light_vectors / LIGHT_SIZE;
	const u32 num_directional_lights = min(array::size(lm._directional_lights), available_lights);
	u32 num_local_lights = 0;
	if (_pipeline->_render_settings.flags & RenderSettingsFlags::LOCAL_LIGHTS) {
		culling_set::cull_spheres(_cullable_lights, view_frustum, 0, array::size(_cullable_lights.id));
		culling_set::remove_culled(_cullable_lights);

		// Sort culled lights by distance to camera, retaining the culling-set
		// index so the bounds computed during culling can be reused below.
		for (u32 i = 0; i < array::size(_cullable_lights.render); ++i) {
			const u32 cull_index = _cullable_lights.render[i];
			const u32 light_id = _cullable_lights.id[cull_index];
			lm._sort_keys[cull_index] = distance_squared(camera_pos, lid.shader[light_id].position);
		}
		std::sort(array::begin(_cullable_lights.render)
			, array::end(_cullable_lights.render)
			, LightSort{ array::begin(lm._sort_keys) });

		num_local_lights = min(array::size(_cullable_lights.render), available_lights - num_directional_lights);
	}

	// Count sprites, select LODs and sort visible decals by distance to the camera.
	u32 num_visible_sprites = 0;
	DecalManager &dm = _decal_manager;
	const DecalManager::DecalInstanceData &did = dm._data;
	lighting.decal_offset = data.num_decal_vectors / DECAL_SIZE;
	const u32 available_decals = (_pipeline->_render_settings.flags & RenderSettingsFlags::DECALS)
		? MAX_NUM_DECALS - lighting.decal_offset
		: 0
		;
	array::clear(dm._sort_keys);
	for (u32 ii = 0; ii < visible_objects; ++ii) {
		const u32 ci = _cullable_objects.render[ii];
		if (_cullable_objects.type[ci] == CullableType::SPRITE) {
			++num_visible_sprites;
		} else if (_cullable_objects.type[ci] == CullableType::LOD_GROUP) {
			_lod_group_manager.select_level(_cullable_objects.id[ci], view_proj, dt);
		} else if (_cullable_objects.type[ci] == CullableType::DECAL && available_decals != 0) {
			const u32 i = _cullable_objects.id[ci];
			const f32 d = distance_squared(camera_pos, _cullable_objects.sphere_w[ci].c);
			array::push_back(dm._sort_keys, { ci, did.unit[i], d });
		}
	}
	std::sort(array::begin(dm._sort_keys), array::end(dm._sort_keys), decal_nearer);

	// Collect projection textures in priority order before publishing any UVs.
	ProjectionAtlas &atlas = _pipeline->_projection_atlas;
	u32 sun_cookie = UINT32_MAX;
	u32 local_cookies[MAX_NUM_LIGHTS];
	const bool cookies = (_pipeline->_render_settings.flags & RenderSettingsFlags::LIGHTS_COOKIE) != 0;
	if (cookies) {
		if (num_directional_lights != 0)
			sun_cookie = atlas.request(lid.cookie_data[lm._directional_lights[0]]);

		for (u32 i = 0; i < num_local_lights; ++i) {
			const u32 light_id = _cullable_lights.id[_cullable_lights.render[i]];
			local_cookies[i] = atlas.request(lid.cookie_data[light_id]);
		}
	}

	// Skip ineligible decals without consuming a slot.
	VisibleDecal decals[MAX_NUM_DECALS];
	u32 num_decals = 0;
	for (u32 i = 0; i < array::size(dm._sort_keys) && num_decals < available_decals; ++i) {
		const DecalSortKey &key = dm._sort_keys[i];
		const u32 ci = key.cull_index;
		const u32 decal_id = _cullable_objects.id[ci];
		const ProjectionTexture &texture = did.texture_data[decal_id];
		if (!bgfx::isValid(texture.handle)
			|| did.opacity[decal_id] == 0.0f
			|| did.cull_mask[decal_id] == 0u
			)
			continue;

		const Matrix4x4 &world = _cullable_objects.obb_w[ci].tm;
		if (dot(x(world), cross(y(world), z(world))) == 0.0f)
			continue;

		const u32 request = atlas.request(texture);
		if (request == UINT32_MAX)
			continue;

		decals[num_decals++] = { ci, key.unit, did.sort_order[decal_id], request };
	}
	atlas.resolve(*_pipeline);

	// Store the second row in blend order so each mesh only filters indices.
	std::sort(decals, decals + num_decals, decal_draw_order);
	lighting.num_decals = 0;
	for (u32 i = 0; i < num_decals; ++i) {
		const Vector4 rect = atlas.rect(decals[i].request);
		if (rect.z == 0.0f)
			continue;

		const u32 ci = decals[i].cull_index;
		const u32 decal_id = _cullable_objects.id[ci];
		const Vector3 &color = did.color[decal_id];
		const OBB &box = _cullable_objects.obb_w[ci];
		lighting.decal_bounds[lighting.num_decals] = world_bounds(box);
		lighting.decal_cull_mask[lighting.num_decals] = did.cull_mask[decal_id];
		++lighting.num_decals;

		// Three affine rows map world positions into the [-0.5, 0.5] box.
		const Matrix4x4 inv = get_transposed(get_inverted(box.tm));
		Vector4 *dst = data.decals + data.num_decal_vectors;
		dst[0] = inv.x;
		dst[1] = inv.y;
		dst[2] = inv.z;
		dst[3] = rect;
		dst[4] = { color.x, color.y, color.z, did.opacity[decal_id] };
		data.num_decal_vectors += DECAL_SIZE;
	}
	RECORD_FLOAT("world.visible_decals", f32(lighting.num_decals));

	// Render directional lights.
	for (u32 i = 0; i < num_directional_lights; ++i) {
		const u32 L = lm._directional_lights[i];
		const bool cast_shadows = (lid.flag[L] & RenderableFlags::SHADOW_CASTER) != 0;
		const bool sun_shadows = (_pipeline->_render_settings.flags & RenderSettingsFlags::SUN_SHADOWS) != 0;
		const bool render_shadow = i == 0
			&& cast_shadows
			&& sun_shadows
			&& shadow_range_valid
			;

		lid.shader[L].cookie_rect = VECTOR4_ZERO;
		lid.shader[L].has_cookie = 0.0f;

		if (i == 0 && sun_cookie != UINT32_MAX)
			prepare_light_cookie(lid.shader[L], lid.world[L], atlas.rect(sun_cookie));

		// CSMs are only computed for the brightest directional light (index = 0) in the scene.
		if (render_shadow) {
			_pipeline->create_sun_shadow_map();
			Matrix4x4 light_proj;
			Matrix4x4 light_view;
			Frustum splits[MAX_NUM_CASCADES];

			// Compute light view matrix.
			const Vector3 &light_dir = lid.shader[L].direction;
			const bx::Vec3 at  = { light_dir.x,  light_dir.y, light_dir.z };
			const bx::Vec3 eye = { 0.0f, 0.0f, 0.0f };
			const bx::Vec3 up  = { 0.0f, 0.0f, 1.0f };
			bx::mtxLookAt(to_float_ptr(light_view), eye, at, up, bx::Handedness::Right);

			// Split the view frustum into MAX_NUM_CASCADES frustums.
			frustum::split(splits
				, MAX_NUM_CASCADES
				, shadow_frustum
				, _pipeline->_render_settings.sun_shadow_split_weight
				, _pipeline->_render_settings.sun_shadow_split_overlap
				);

			// Render the scene once per cascade.
			for (u32 i = 0; i < MAX_NUM_CASCADES; ++i) {
				Frustum split_i_world;
				frustum::transform(split_i_world, splits[i], inv_view);

				Matrix4x4 &split_planes = lid.shader[L].mvp[i/2];
				const Plane3 &split_near = split_i_world.planes[4];
				const Plane3 &split_far  = split_i_world.planes[5];
				if ((i & 1) == 0) {
					split_planes.x = { split_near.n.x, split_near.n.y, split_near.n.z, split_near.d };
					split_planes.y = { split_far.n.x,  split_far.n.y,  split_far.n.z,  split_far.d  };
				} else {
					split_planes.z = { split_near.n.x, split_near.n.y, split_near.n.z, split_near.d };
					split_planes.t = { split_far.n.x,  split_far.n.y,  split_far.n.z,  split_far.d  };
				}

				// Compute light projection matrix.
				// Get frustum corners in view space.
				Vector3 vertices[8];
				frustum::vertices(vertices, splits[i]);

				for (u32 j = 0; j < 8; ++j) {
					// Transform frustum corners to light space.
					vertices[j] = vertices[j] * inv_view;   // To world space.
					vertices[j] = vertices[j] * light_view; // To light space.
				}

				// Compute frustum bounding box in light space.
				AABB box;
				aabb::from_points(box, countof(vertices), vertices);
				// debug_draw_box(box, get_inverted(light_view), _lines, COLOR4_YELLOW); // Debug draw in world space.

				bx::mtxOrtho(to_float_ptr(light_proj)
					, box.min.x
					, box.max.x
					, box.min.y
					, box.max.y
					, -1000.0f
					,  1000.0f
					, 0.0f
					, caps->homogeneousDepth
					, bx::Handedness::Right
					);

				lighting.cascaded_lights[i] = light_view * light_proj * crop;

				// Render scene into atlas.
				//
				// Screen-space     Texture-space
				//
				// (0;0)  (w;0)     (0;1)
				//   +------>         |
				//   |                |
				//   |                |
				//   |                +------>
				// (0;h)            (0;0)  (1;0)
				//
				const f32 tile_size_x = 0.5f * _pipeline->_render_settings.sun_shadow_map_size.x;
				const f32 tile_size_y = 0.5f * _pipeline->_render_settings.sun_shadow_map_size.y;
				*(&lighting.cascade_shadow_texel_size.x + i) = max(
					(box.max.x - box.min.x) / tile_size_x
					, (box.max.y - box.min.y) / tile_size_y
					);
				Vector4 rects[] =
				{
					{           0, tile_size_y, tile_size_x, tile_size_y },
					{ tile_size_x, tile_size_y, tile_size_x, tile_size_y },
					{           0,           0, tile_size_x, tile_size_y },
					{ tile_size_x,           0, tile_size_x, tile_size_y },
				};
				CE_STATIC_ASSERT(countof(rects) == MAX_NUM_CASCADES);

				lid.shader[L].atlas_offset.x = 0.0f;
				lid.shader[L].atlas_offset.y = caps->originBottomLeft
					? 1.0f - ((rects[0].y + rects[0].w) / _pipeline->_render_settings.sun_shadow_map_size.y)
					: rects[0].y / _pipeline->_render_settings.sun_shadow_map_size.y
					;
				lid.shader[L].map_size = 0.5f;

				bgfx::setViewRect(View::CASCADE_0 + i
					, (u16)rects[i].x
					, (u16)rects[i].y
					, (u16)rects[i].z
					, (u16)rects[i].w
					);
				bgfx::setViewTransform(View::CASCADE_0 + i, to_float_ptr(light_view), to_float_ptr(light_proj));

				ConvexPolyhedron shadow_region;
				calculate_shadow_region(shadow_region
					, split_i_world
					, light_dir
					, _pipeline->_render_settings.sun_shadow_max_caster_distance
					);
				culling_set::cull_spheres(_cullable_shadow_casters, shadow_region, 0, array::size(_cullable_shadow_casters.id));
				u32 nv = culling_set::remove_culled(_cullable_shadow_casters);
				culling_set::cull_obbs(_cullable_shadow_casters
					, shadow_region
					, array::begin(_cullable_shadow_casters.render)
					, 0
					, nv
					);
				nv = culling_set::remove_culled(_cullable_shadow_casters
					, array::begin(_cullable_shadow_casters.render)
					, nv
					);

				const f32 contribution_threshold = _pipeline->_render_settings.sun_shadow_contribution_culling_min_screen_size;
				if ((_pipeline->_render_settings.flags & RenderSettingsFlags::SUN_SHADOW_CONTRIBUTION_CULLING)
					&& contribution_threshold > 0.0f
					) {
					Matrix4x4 cull_light_proj;
					bx::mtxOrtho(to_float_ptr(cull_light_proj)
						, box.min.x
						, box.max.x
						, box.min.y
						, box.max.y
						, -1000.0f
						,  1000.0f
						, 0.0f
						, true
						, bx::Handedness::Right
						);
					const Matrix4x4 light_view_proj = light_view*cull_light_proj;
					const Vector4 viewport = { 0.0f, 0.0f, tile_size_x, tile_size_y };
					culling_set::cull_contributions(_cullable_shadow_casters
						, light_view_proj
						, viewport
						, contribution_threshold
						, array::begin(_cullable_shadow_casters.render)
						, 0
						, nv
						);
					nv = culling_set::remove_culled(_cullable_shadow_casters
						, array::begin(_cullable_shadow_casters.render)
						, nv
						);
				}

				RECORD_FLOAT(csm_names[i], (f32)nv);

				_mesh_manager.draw_shadow_casters(View::CASCADE_0 + i, *_scene_graph);
			}
		}

		lid.shader[L].cast_shadows = f32(render_shadow);

		_pipeline->add_lights_data((const Vector4 *)&lid.shader[L], LIGHT_SIZE);
		++num_lights;
	}

	// Render local lights.
	if (num_local_lights != 0) {
		const bool local_shadows = (_pipeline->_render_settings.flags & RenderSettingsFlags::LOCAL_LIGHTS_SHADOWS) != 0;

		// Compute number of visible shadow casters.
		u32 num_shadow_casters = 0;
		if (local_shadows) {
			for (u32 i = 0
				; i < num_local_lights && num_shadow_casters < LOCAL_LIGHTS_MAX_SHADOW_CASTERS
				; ++i
				) {
				const u32 cull_index = _cullable_lights.render[i];
				const u32 light_id = _cullable_lights.id[cull_index];
				const Sphere &light_sphere = _cullable_lights.sphere_w[cull_index];
				const f32 shadow_radius = shadow_distance + light_sphere.r;
				const bool within_shadow_distance = shadow_range_valid
					&& distance_squared(camera_pos, light_sphere.c) <= shadow_radius*shadow_radius
					;
				const bool cast_shadows = (lid.flag[light_id] & RenderableFlags::SHADOW_CASTER) != 0;

				if (cast_shadows && within_shadow_distance)
					++num_shadow_casters;
			}
		}

		const u32 tile_cols = bx::nextPow2((u32)fceil(fsqrt(f32(max(num_shadow_casters, 1u)))));
		const u32 tile_size = u32(_pipeline->_render_settings.local_lights_shadow_map_size.x) / tile_cols;
		if (local_shadows && num_shadow_casters != 0) {
			_pipeline->create_local_lights_shadow_map();
			_pipeline->draw_local_lights_stencil((u16)tile_size, (u16)tile_cols);
		}

		u32 num_tiles = 0;
		u32 cur_tile;
		u32 sm_local_view_id = View::SM_LOCAL_0;

		// Render local lights. Shadow maps are generated only for the first
		// LOCAL_LIGHTS_MAX_SHADOW_CASTERS lights that can cast shadows.
		for (u32 i = 0; i < num_local_lights; ++i) {
			const u32 cull_index = _cullable_lights.render[i];
			const u32 light_id = _cullable_lights.id[cull_index];
			LightManager::ShaderData &shader = lid.shader[light_id];
			const Sphere &light_sphere = _cullable_lights.sphere_w[cull_index];

			const f32 shadow_radius = shadow_distance + light_sphere.r;
			const bool within_shadow_distance = shadow_range_valid
				&& distance_squared(camera_pos, light_sphere.c) <= shadow_radius*shadow_radius
				;

			const Vector3 light_up = prepare_light_cookie(shader
				, lid.world[light_id]
				, cookies ? atlas.rect(local_cookies[i]) : VECTOR4_ZERO
				);

			if (lid.type[light_id] == LightType::SPOT) {
				const bool cast_shadows = (lid.flag[light_id] & RenderableFlags::SHADOW_CASTER) != 0;
				const bool render_shadow = cast_shadows
					&& local_shadows
					&& within_shadow_distance
					&& num_tiles < LOCAL_LIGHTS_MAX_SHADOW_CASTERS
					;

				shader.cast_shadows = f32(render_shadow);

				// Spot cookies use the same light projection as spot shadows, but
				// they must not depend on a shadow map actually being rendered.
				// Local shadows may be disabled, distance-culled or over budget.
				if (render_shadow || shader.cookie_rect.z > 0.0f) {
					Matrix4x4 light_view;
					Matrix4x4 light_proj;
					const Vector3 &light_dir = shader.direction;
					const Vector3 &light_pos = shader.position;
					const f32 near = 0.1f;
					const Vector3 at  = light_pos + light_dir;
					const Vector3 eye = light_pos - light_dir * near; // Move light eye backwards to compensate for non-zero near proj plane.
					bx::mtxLookAt(to_float_ptr(light_view), { eye.x, eye.y, eye.z }, { at.x, at.y, at.z }, { light_up.x, light_up.y, light_up.z }, bx::Handedness::Right);
					bx::mtxProj(to_float_ptr(light_proj)
						, fdeg(shader.spot_angle) * 2.0f
						, 1.0f // Square depth texture.
						, near
						, shader.range + near
						, caps->homogeneousDepth
						, bx::Handedness::Right
						);
					shader.shadow_texel_scale = max(
						2.0f / (f32(tile_size) * fabs(light_proj.x.x))
						, 2.0f / (f32(tile_size) * fabs(light_proj.y.y))
						);

					shader.mvp[0] = light_view * light_proj * crop;

					if (render_shadow) {
						cur_tile = num_tiles++;

						culling_set::cull_spheres(_cullable_shadow_casters, light_sphere, 0, array::size(_cullable_shadow_casters.id));
						culling_set::remove_culled(_cullable_shadow_casters);

						Vector4 rect = {
							f32(tile_size * (cur_tile % tile_cols)),
							f32(tile_size * (cur_tile / tile_cols)),
							f32(tile_size),
							f32(tile_size)
						};

						shader.atlas_offset.x = rect.x / _pipeline->_render_settings.local_lights_shadow_map_size.x;
						shader.atlas_offset.y = caps->originBottomLeft
							? 1.0f - ((rect.y + rect.w) / _pipeline->_render_settings.local_lights_shadow_map_size.x)
							: rect.y / _pipeline->_render_settings.local_lights_shadow_map_size.x
							;
						shader.map_size = rect.w / _pipeline->_render_settings.local_lights_shadow_map_size.x;

						bgfx::setViewRect(sm_local_view_id
							, (u16)rect.x
							, (u16)rect.y
							, (u16)rect.z
							, (u16)rect.w
							);
						bgfx::setViewTransform(sm_local_view_id, to_float_ptr(light_view), to_float_ptr(light_proj));
						_mesh_manager.draw_shadow_casters(sm_local_view_id, *_scene_graph);
						++sm_local_view_id;
					}
				}

				array::push_back(lm._local_lights_spot, light_id);
			} else if (lid.type[light_id] == LightType::OMNI) {
				const bool cast_shadows = (lid.flag[light_id] & RenderableFlags::SHADOW_CASTER) != 0;
				const bool render_shadow = cast_shadows
					&& local_shadows
					&& within_shadow_distance
					&& num_tiles < LOCAL_LIGHTS_MAX_SHADOW_CASTERS
					;

				shader.cast_shadows = f32(render_shadow);

				if (render_shadow) {
					cur_tile = num_tiles++;

					// Compute projection matrices.
					const f32 fovy_adj = 4.0f;
					const f32 fovx_adj = 5.0f;
					const f32 near = 0.1f;
					const f32 fovx = 143.98570868f + fovx_adj;
					const f32 fovy = 125.26438968f + fovy_adj;
					const f32 aspect_h = ftan(frad(fovx*0.5f))/ftan(frad(fovy*0.5f));
					const f32 aspect_v = 1.0f / aspect_h;

					Matrix4x4 light_proj[2];
					bx::mtxProj(to_float_ptr(light_proj[0])
						, fovy
						, aspect_h
						, near
						, shader.range + near
						, caps->homogeneousDepth
						, bx::Handedness::Right
						);
					bx::mtxProj(to_float_ptr(light_proj[1])
						, fovx
						, aspect_v
						, near
						, shader.range + near
						, caps->homogeneousDepth
						, bx::Handedness::Right
						);
					shader.shadow_texel_scale = max(
						2.0f / (f32(tile_size) * fabs(light_proj[0].x.x))
						, 2.0f / (0.5f * f32(tile_size) * fabs(light_proj[0].y.y))
						);

					culling_set::cull_spheres(_cullable_shadow_casters, light_sphere, 0, array::size(_cullable_shadow_casters.id));
					culling_set::remove_culled(_cullable_shadow_casters);

					// Render omni light shadow map as 4 strips, one per
					// tetrahedron face, using stencil masking. Stencil pattern
					// is populated in pipeline.cpp.
					shader.map_size = (caps->originBottomLeft ? -1.0f : 1.0f)
						* f32(tile_size) / _pipeline->_render_settings.local_lights_shadow_map_size.x
						;
					for (u32 side = 0; side < 4; ++side) {
						const u32 strip = (side & 0x2) >> 1;

						// Compute light view-proj matrix.
						const Vector3 ypr[] =
						{
							{ frad(0.0f), frad(+90.0f - 27.36780516f), frad(-180.0f) },
							{ frad(0.0f), frad(-90.0f + 27.36780516f), frad(+180.0f) },
							{ frad(+90.0f + 27.36780516f), frad(0.0f), frad(0.0f) },
							{ frad(-90.0f - 27.36780516f), frad(0.0f), frad(0.0f) },
						};

						const Vector3 &light_pos = shader.position;
						Matrix4x4 light_view;
						mtxYawPitchRoll(to_float_ptr(light_view), ypr[side].x, ypr[side].y, ypr[side].z);
						transpose(light_view);
						light_view.t.x = -dot(light_pos, { light_view.x.x, light_view.y.x, light_view.z.x });
						light_view.t.y = -dot(light_pos, { light_view.x.y, light_view.y.y, light_view.z.y });
						light_view.t.z = -dot(light_pos, { light_view.x.z, light_view.y.z, light_view.z.z });
						light_view.t.w = 1.0f;

						shader.mvp[side] = light_view * light_proj[strip] * omni_bias[strip];

						if (false) {
							Color4 colors[] = { COLOR4_BLUE, COLOR4_YELLOW, COLOR4_GREEN, COLOR4_RED };
							Frustum frustum;
							frustum::from_matrix(frustum, light_view*light_proj[strip], caps->homogeneousDepth, bx::Handedness::Right);
							dl.add_frustum(frustum, colors[side]);
						}

						const f32 horz = (side == 3) ? tile_size/2 : 0.0f;
						const f32 vert = (side == 1) ? tile_size/2 : 0.0f;
						const Vector4 rect = {
							f32(tile_size * (cur_tile % tile_cols) + horz),
							f32(tile_size * (cur_tile / tile_cols) + vert),
							f32(tile_size) / (strip + 1),
							f32(tile_size) / (2 - strip)
						};

						const u32 stencil[] =
						{
							BGFX_STENCIL_TEST_EQUAL
							| BGFX_STENCIL_FUNC_REF(1)
							| BGFX_STENCIL_FUNC_RMASK(0xff)
							| BGFX_STENCIL_OP_FAIL_S_KEEP
							| BGFX_STENCIL_OP_FAIL_Z_KEEP
							| BGFX_STENCIL_OP_PASS_Z_KEEP
							,
							BGFX_STENCIL_TEST_EQUAL
							| BGFX_STENCIL_FUNC_REF(0)
							| BGFX_STENCIL_FUNC_RMASK(0xff)
							| BGFX_STENCIL_OP_FAIL_S_KEEP
							| BGFX_STENCIL_OP_FAIL_Z_KEEP
							| BGFX_STENCIL_OP_PASS_Z_KEEP
						};

						if (side == 0) {
							shader.atlas_offset.x = rect.x / _pipeline->_render_settings.local_lights_shadow_map_size.x;
							shader.atlas_offset.y = caps->originBottomLeft
								? 1.0f - ((rect.y + rect.w) / _pipeline->_render_settings.local_lights_shadow_map_size.x)
								: rect.y / _pipeline->_render_settings.local_lights_shadow_map_size.x
								;
						}

						bgfx::setViewRect(sm_local_view_id
							, (u16)rect.x
							, (u16)rect.y
							, (u16)rect.z
							, (u16)rect.w
							);
						bgfx::setViewTransform(sm_local_view_id, to_float_ptr(light_view), to_float_ptr(light_proj[strip]));
						_mesh_manager.draw_shadow_casters(sm_local_view_id, *_scene_graph, stencil[strip]);
						++sm_local_view_id;
					}
				}

				array::push_back(lm._local_lights_omni, light_id);
			} else {
				CE_FATAL("Unknown local light type");
			}

			++num_lights;
		}

		for (u32 i = 0; i < array::size(lm._local_lights_omni); ++i)
			_pipeline->add_lights_data((const Vector4 *)&lid.shader[lm._local_lights_omni[i]], LIGHT_SIZE);
		for (u32 i = 0; i < array::size(lm._local_lights_spot); ++i)
			_pipeline->add_lights_data((const Vector4 *)&lid.shader[lm._local_lights_spot[i]], LIGHT_SIZE);
	}
	RECORD_FLOAT("world.visible_lights", f32(num_lights));

	lighting.lights_num = {
		f32(num_directional_lights),
		f32(array::size(lm._local_lights_omni)),
		f32(array::size(lm._local_lights_spot)),
		0.0f
	};

	_pipeline->_bloom = _bloom_desc;
	_pipeline->_color_grading_desc = _color_grading_desc;
	_pipeline->_tonemap = _tonemap_desc;
	_pipeline->_vignette = _vignette_desc;
	lighting.sun_color = VECTOR3_ONE;
	if (array::size(lm._directional_lights) != 0)
		lighting.sun_color = lid.shader[lm._directional_lights[0]].color;

	// Skydome.
	const u32 skydome_mesh_i = skydome_unit.is_valid()
		? _mesh_manager.index(mesh_instance(skydome_unit))
		: UINT32_MAX
		;
	if (skydome_mesh_i != UINT32_MAX
		&& (_mesh_manager._data.flags[skydome_mesh_i] & RenderableFlags::VISIBLE) != 0) {
		Material *skydome_material = _mesh_manager._data.bindings[skydome_mesh_i].material;
		skydome_material->set_matrix4x4(STRING_ID_32("u_persp", UINT32_C(0x404ac2c2)), persp);

		// Override skydome texture from global lighting.
		if (_global_lighting_unit.is_valid()) {
			skydome_material->set_texture(STRING_ID_32("u_skydome_map", UINT32_C(0x90e2fdaa)), _global_lighting_desc.skydome_map);
			skydome_material->set_float(STRING_ID_32("u_skydome_intensity", UINT32_C(0x539e93b8)), _global_lighting_desc.skydome_intensity);
		}

		const MeshManager::MeshData &data = _mesh_manager._data.mesh[skydome_mesh_i];
		draw_mesh(*this, skydome_mesh_i, UINT32_MAX, data.opaque_head, View::MESH, 0, lighting);
		if (data.transparent_head != UINT32_MAX) {
			draw_mesh(*this
				, skydome_mesh_i
				, UINT32_MAX
				, data.transparent_head
				, View::TRANSPARENT
				, UINT32_MAX
				, lighting
				);
		}
	}

	bgfx::TransientVertexBuffer sprite_vertex_buffer;
	bgfx::TransientIndexBuffer sprite_index_buffer;
	f32 *sprite_vertex_data = NULL;
	u16 *sprite_index_data = NULL;
	bool sprite_buffer_allocated = num_visible_sprites == 0;

	if (num_visible_sprites != 0) {
		bgfx::VertexLayout layout;
		layout.begin();
		layout.add(bgfx::Attrib::Position,  3, bgfx::AttribType::Float);
		layout.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float, false);
		layout.end();

		sprite_buffer_allocated = bgfx::allocTransientBuffers(&sprite_vertex_buffer
			, layout
			, 4*num_visible_sprites
			, &sprite_index_buffer
			, 6*num_visible_sprites
			);

		if (sprite_buffer_allocated) {
			sprite_vertex_data = (f32 *)sprite_vertex_buffer.data;
			sprite_index_data = (u16 *)sprite_index_buffer.data;
		}
	}

	union
	{
		u32 u;
		f32 f;
	} u2f;

	// Render objects and outlines.
	const bool selection_enabled = _pipeline->selection_enabled();
	u32 sprite_slot = 0;
	for (u32 ii = 0; ii < visible_objects; ++ii) {
		const u32 ci = _cullable_objects.render[ii];
		const u32 object_id = _cullable_objects.id[ci];

		switch (_cullable_objects.type[ci]) {
		case CullableType::MESH: {
			const MeshManager::MeshData &data = _mesh_manager._data.mesh[object_id];
			draw_mesh(*this
				, object_id
				, ci
				, data.opaque_head
				, View::MESH
				, 0
				, lighting
				);
			if (data.transparent_head != UINT32_MAX) {
				const Vector3 center = _mesh_manager._data.sphere[object_id].c * _mesh_manager._data.world[object_id] * view;
				const u32 depth = bx::floatFlip(bx::floatToBits(-center.z));
				draw_mesh(*this
					, object_id
					, ci
					, data.transparent_head
					, View::TRANSPARENT
					, depth
					, lighting
					);
			}

			if (selection_enabled
				&& (_mesh_manager._data.flags[object_id] & RenderableFlags::SELECTED) != 0) {
				const UnitId unit = _mesh_manager._data.unit[object_id];
				u2f.u = unit._idx;
				const Vector4 data = { u2f.f, 0.0f, 0.0f, 0.0f };
				bgfx::setUniform(_pipeline->_unit_id, &data);

				_mesh_manager.set_instance_data(object_id, *_scene_graph);
				const ShaderData &selection_shader = _mesh_manager._data.skeleton[object_id] != NULL
					? _pipeline->_selection_skinning_shader
					: _pipeline->_selection_shader
					;
				bgfx::setState(selection_shader.state);
				bgfx::submit(View::SELECTION, selection_shader.program);
			}
			break;
		}

		case CullableType::LOD_GROUP: {
			const MeshId mesh_to_draw = _lod_group_manager._data.selected_mesh[object_id];
			if (!is_valid(mesh_to_draw))
				break;

			const u32 mesh_i = _mesh_manager.index(mesh_to_draw);
			if ((_mesh_manager._data.flags[mesh_i] & RenderableFlags::VISIBLE) == 0)
				break;

			const MeshManager::MeshData &data = _mesh_manager._data.mesh[mesh_i];
			draw_mesh(*this
				, mesh_i
				, ci
				, data.opaque_head
				, View::MESH
				, 0
				, lighting
				);
			if (data.transparent_head != UINT32_MAX) {
				const Vector3 center = _mesh_manager._data.sphere[mesh_i].c * _mesh_manager._data.world[mesh_i] * view;
				const u32 depth = bx::floatFlip(bx::floatToBits(-center.z));
				draw_mesh(*this
					, mesh_i
					, ci
					, data.transparent_head
					, View::TRANSPARENT
					, depth
					, lighting
					);
			}

			if (selection_enabled
				&& (_lod_group_manager._data.flags[object_id] & RenderableFlags::SELECTED) != 0) {
				const UnitId unit = _lod_group_manager._data.unit[object_id];
				u2f.u = unit._idx;
				const Vector4 data = { u2f.f, 0.0f, 0.0f, 0.0f };
				bgfx::setUniform(_pipeline->_unit_id, &data);

				_mesh_manager.set_instance_data(mesh_i, *_scene_graph);
				const ShaderData &selection_shader = _mesh_manager._data.skeleton[mesh_i] != NULL
					? _pipeline->_selection_skinning_shader
					: _pipeline->_selection_shader
					;
				bgfx::setState(selection_shader.state);
				bgfx::submit(View::SELECTION, selection_shader.program);
			}
			break;
		}

		case CullableType::SPRITE:
			if (sprite_buffer_allocated) {
				_sprite_manager.set_instance_data(&sprite_vertex_data
					, &sprite_index_data
					, sprite_vertex_buffer
					, sprite_index_buffer
					, object_id
					, sprite_slot
					);
				_pipeline->set_time_uniform(_time_origin);
				_sprite_manager._data.material[object_id]->bind(_sprite_manager._data.layer[object_id] + View::SPRITE_0
					, _sprite_manager._data.depth[object_id]
					);

				if (selection_enabled
					&& (_sprite_manager._data.flags[object_id] & RenderableFlags::SELECTED) != 0) {
					bgfx::setTransform(to_float_ptr(_sprite_manager._data.world[object_id]));
					bgfx::setVertexBuffer(0, &sprite_vertex_buffer);
					bgfx::setIndexBuffer(&sprite_index_buffer, sprite_slot*6, 6);

					const UnitId unit = _sprite_manager._data.unit[object_id];
					u2f.u = unit._idx;
					const Vector4 data = { u2f.f, 0.0f, 0.0f, 0.0f };
					bgfx::setUniform(_pipeline->_unit_id, &data);
					bgfx::setState(_pipeline->_selection_shader.state);
					bgfx::submit(View::SELECTION, _pipeline->_selection_shader.program);
				}
			}
			++sprite_slot;
			break;

		case CullableType::LIGHT:
		case CullableType::DECAL:
			break;
		}
	}
}

void RenderWorld::debug_draw(DebugLine &dl)
{
	if (!_debug_drawing)
		return;

	const MeshManager::MeshInstanceData &mid = _mesh_manager._data;

	for (u32 i = 0; i < mid.size; ++i) {
		const OBB &obb = mid.obb[i];
		const Sphere &sphere = mid.sphere[i];
		const Matrix4x4 &world = mid.world[i];
		dl.add_obb(obb.tm * world, obb.half_extents, COLOR4_RED);

		Sphere out;
		sphere::transform(out, sphere, world);
		dl.add_sphere(out.c, out.r, COLOR4_YELLOW);
	}

	const SpriteManager::SpriteInstanceData &sid = _sprite_manager._data;

	for (u32 i = 0; i < sid.size; ++i) {
		const OBB &obb = sid.obb[i];
		const Sphere &sphere = sid.sphere[i];
		const Matrix4x4 &world = sid.world[i];
		dl.add_obb(obb.tm * world, obb.half_extents, COLOR4_RED);

		Sphere out;
		sphere::transform(out, sphere, world);
		dl.add_sphere(out.c, out.r, COLOR4_YELLOW);
	}

	const LodGroupManager::LodGroupInstanceData &lgd = _lod_group_manager._data;

	for (u32 i = 0; i < lgd.size; ++i) {
		dl.add_obb(lgd.obb[i].tm * lgd.world[i], lgd.obb[i].half_extents, COLOR4_GREEN);

		Sphere out;
		sphere::transform(out, lgd.sphere[i], lgd.world[i]);
		dl.add_sphere(out.c, out.r, COLOR4_ORANGE);
	}

	_light_manager.debug_draw(0, _light_manager._data.size, dl, true);

	for (u32 i = 0; i < _decal_manager._data.size; ++i) {
		const OBB box = decal_obb({ i });
		dl.add_obb(box.tm, box.half_extents, COLOR4_YELLOW);

		const Vector3 center = translation(box.tm);
		const Vector3 tip = center - z(box.tm)*0.5f;
		const Vector3 base = tip + z(box.tm)*0.2f;
		dl.add_line(center + z(box.tm)*0.5f, tip, COLOR4_YELLOW);
		dl.add_line(base + x(box.tm)*0.1f, tip, COLOR4_YELLOW);
		dl.add_line(base - x(box.tm)*0.1f, tip, COLOR4_YELLOW);
		dl.add_line(base + y(box.tm)*0.1f, tip, COLOR4_YELLOW);
		dl.add_line(base - y(box.tm)*0.1f, tip, COLOR4_YELLOW);
	}
}

void RenderWorld::enable_debug_drawing(bool enable)
{
	_debug_drawing = enable;
}

void RenderWorld::selection(UnitId unit, bool selected)
{
	const u32 selected_flag = selected ? RenderableFlags::SELECTED : 0u;
	const MeshId mesh = _mesh_manager.mesh(unit);
	if (is_valid(mesh)) {
		const u32 mesh_i = _mesh_manager.index(mesh);
		_mesh_manager._data.flags[mesh_i] = (_mesh_manager._data.flags[mesh_i] & ~RenderableFlags::SELECTED) | selected_flag;
	}

	const SpriteId sprite = _sprite_manager.sprite(unit);
	if (is_valid(sprite)) {
		_sprite_manager._data.flags[sprite.i] = (_sprite_manager._data.flags[sprite.i] & ~RenderableFlags::SELECTED) | selected_flag;
	}

	const LodGroupId lod_group = _lod_group_manager.lod_group(unit);
	if (is_valid(lod_group))
		_lod_group_manager._data.flags[lod_group.i] = (_lod_group_manager._data.flags[lod_group.i] & ~RenderableFlags::SELECTED) | selected_flag;
}

void RenderWorld::unit_destroyed_callback(UnitId unit)
{
	{
		LodGroupId first = lod_group_instance(unit);

		if (is_valid(first))
			_lod_group_manager.destroy(first);
	}

	{
		MeshId first = mesh_instance(unit);

		if (is_valid(first))
			mesh_destroy(first);
	}

	{
		SpriteId first = sprite_instance(unit);

		if (is_valid(first))
			sprite_destroy(first);
	}

	{
		LightId first = light_instance(unit);

		if (is_valid(first))
			light_destroy(first);
	}

	{
		DecalId first = decal_instance(unit);

		if (is_valid(first))
			decal_destroy(first);
	}
}

void RenderWorld::reload_materials(const MaterialResource *old_resource, const MaterialResource *new_resource)
{
#if CROWN_CAN_RELOAD
	for (u32 mesh_i = 0; mesh_i < _mesh_manager._data.size; ++mesh_i) {
		bool changed = false;
		for (u32 i = mesh_i; i != UINT32_MAX; i = _mesh_manager._data.bindings[i].next) {
			MeshManager::MaterialBinding &binding = _mesh_manager._data.bindings[i];
			if (binding.resource == old_resource) {
				binding.material = _material_manager->get(new_resource);
				binding.resource = new_resource;
				changed = true;
			}
		}
		if (changed)
			_mesh_manager.update_draw_bindings(mesh_i);
	}

	for (u32 i = 0; i < _sprite_manager._data.size; ++i) {
		if (_sprite_manager._data.material_resource[i] == old_resource) {
			_sprite_manager._data.material[i] = _material_manager->get(new_resource);
			_sprite_manager._data.material_resource[i] = new_resource;
		}
	}
#else
	CE_UNUSED_2(old_resource, new_resource);
#endif // if CROWN_CAN_RELOAD
}

void RenderWorld::reload_meshes(const MeshResource *old_resource, const MeshResource *new_resource)
{
#if CROWN_CAN_RELOAD
	for (u32 i = 0; i < _mesh_manager._data.size; ++i) {
		if (_mesh_manager._data.resource[i] == old_resource) {
			_mesh_manager.set_geometry(i, new_resource, _mesh_manager._data.geometry_name[i]);
		}
	}
#else
	CE_UNUSED_2(old_resource, new_resource);
#endif // if CROWN_CAN_RELOAD
}

void RenderWorld::reload_sprites(const SpriteResource *old_resource, const SpriteResource *new_resource)
{
	for (u32 i = 0; i < _sprite_manager._data.size; ++i) {
		if (_sprite_manager._data.resource[i] == old_resource) {
			_sprite_manager._data.resource[i] = new_resource;
			_sprite_manager._data.frame[i] %= new_resource->num_frames;
			_sprite_manager._data.obb[i] = new_resource->obb;
			_sprite_manager._data.sphere[i] = new_resource->sphere;
			_sprite_manager._data.flags[i] |= RenderableFlags::DIRTY;
			_sprite_manager._dirty = true;
		}
	}
}

void RenderWorld::reload_textures(const TextureResource *old_resource, const TextureResource *new_resource)
{
#if CROWN_CAN_RELOAD
	const ProjectionTexture texture = projection_texture_data(new_resource);

	LightManager::LightInstanceData &lid = _light_manager._data;
	for (u32 i = 0; i < lid.size; ++i) {
		if (lid.cookie_resource[i] == old_resource) {
			lid.cookie_resource[i] = new_resource;
			lid.cookie_data[i] = texture;
		}
	}

	DecalManager::DecalInstanceData &did = _decal_manager._data;
	for (u32 i = 0; i < did.size; ++i) {
		if (did.texture_resource[i] == old_resource) {
			did.texture_resource[i] = new_resource;
			did.texture_data[i] = texture;
		}
	}
#else
	CE_UNUSED_2(old_resource, new_resource);
#endif // if CROWN_CAN_RELOAD
}

void RenderWorld::MeshManager::allocate(u32 num, u32 num_bindings)
{
	CE_ENSURE(num >= _data.size);
	CE_ENSURE(num_bindings >= _data.bindings_size);

	const u32 bytes = 0
		+ num*sizeof(UnitId) + alignof(UnitId)
		+ num*sizeof(MeshResource *) + alignof(MeshResource *)
		+ num*sizeof(MeshGeometry *) + alignof(MeshGeometry *)
		+ num*sizeof(MeshData) + alignof(MeshData)
		+ num*sizeof(Matrix4x4) + alignof(Matrix4x4)
		+ num*sizeof(OBB) + alignof(OBB)
		+ num*sizeof(Sphere) + alignof(Sphere)
		+ num*sizeof(AnimationSkeletonInstance *) + alignof(AnimationSkeletonInstance *)
		+ num*sizeof(UnitId) + alignof(UnitId)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(StringId32) + alignof(StringId32)
		+ num_bindings*sizeof(MaterialBinding) + alignof(MaterialBinding)
		+ num_bindings*sizeof(StringId32) + alignof(StringId32)
		+ 0
		;

	MeshInstanceData new_data;
	new_data.size = _data.size;
	new_data.capacity = num;
	new_data.bindings_size = _data.bindings_size;
	new_data.bindings_capacity = num_bindings;
	new_data.bindings_free_list = _data.bindings_free_list;
	new_data.buffer = _allocator->allocate(bytes);

	new_data.unit          = (UnitId *             )memory::align_top(new_data.buffer,         alignof(UnitId));
	new_data.resource      = (const MeshResource **)memory::align_top(new_data.unit + num,     alignof(MeshResource *));
	new_data.geometry      = (const MeshGeometry **)memory::align_top(new_data.resource + num, alignof(MeshGeometry *));
	new_data.mesh          = (MeshData *           )memory::align_top(new_data.geometry + num, alignof(MeshData));
	new_data.world         = (Matrix4x4 *          )memory::align_top(new_data.mesh + num,     alignof(Matrix4x4));
	new_data.obb           = (OBB *                )memory::align_top(new_data.world + num,    alignof(OBB));
	new_data.sphere        = (Sphere *             )memory::align_top(new_data.obb + num,      alignof(Sphere));
	new_data.skeleton      = (const AnimationSkeletonInstance **)memory::align_top(new_data.sphere + num, alignof(AnimationSkeletonInstance *));
	new_data.lod_group_unit = (UnitId *             )memory::align_top(new_data.skeleton + num, alignof(UnitId));
	new_data.flags         = (u32 *                )memory::align_top(new_data.lod_group_unit + num, alignof(u32));
	new_data.prev_flags    = (u32 *                )memory::align_top(new_data.flags + num, alignof(u32));
	new_data.draw_cache    = (u32 *                )memory::align_top(new_data.prev_flags + num, alignof(u32));
	new_data.geometry_name = (StringId32 *         )memory::align_top(new_data.draw_cache + num, alignof(StringId32));
	new_data.bindings      = (MaterialBinding *    )memory::align_top(new_data.geometry_name + num, alignof(MaterialBinding));
	new_data.slots         = (StringId32 *         )memory::align_top(new_data.bindings + num_bindings, alignof(StringId32));

	memcpy(new_data.unit, _data.unit, _data.size * sizeof(UnitId));
	memcpy(new_data.resource, _data.resource, _data.size * sizeof(MeshResource *));
	memcpy(new_data.geometry, _data.geometry, _data.size * sizeof(MeshGeometry *));
	memcpy(new_data.mesh, _data.mesh, _data.size * sizeof(MeshData));
	memcpy(new_data.world, _data.world, _data.size * sizeof(Matrix4x4));
	memcpy(new_data.obb, _data.obb, _data.size * sizeof(OBB));
	memcpy(new_data.sphere, _data.sphere, _data.size * sizeof(Sphere));
	memcpy(new_data.skeleton, _data.skeleton, _data.size * sizeof(AnimationSkeletonInstance *));
	memcpy(new_data.lod_group_unit, _data.lod_group_unit, _data.size * sizeof(UnitId));
	memcpy(new_data.flags, _data.flags, _data.size * sizeof(u32));
	memcpy(new_data.prev_flags, _data.prev_flags, _data.size * sizeof(u32));
	memcpy(new_data.draw_cache, _data.draw_cache, _data.size * sizeof(u32));
	memcpy(new_data.geometry_name, _data.geometry_name, _data.size * sizeof(StringId32));
	memcpy(new_data.bindings, _data.bindings, _data.bindings_size * sizeof(MaterialBinding));
	memcpy(new_data.slots, _data.slots, _data.bindings_size * sizeof(StringId32));

	_allocator->deallocate(_data.buffer);
	_data = new_data;
}

void RenderWorld::MeshManager::grow()
{
	const u32 num = _data.capacity * 2 + 1;
	allocate(num, num > _data.bindings_capacity ? num : _data.bindings_capacity);
}

void RenderWorld::MeshManager::create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const MeshRendererDesc *meshes = (const MeshRendererDesc *)components_data;
	culling_set::reserve_objects(*_render_world, num);

	for (u32 i = 0; i < num; ++i) {
		CE_ASSERT(meshes->num_materials > 0, "Mesh requires at least one material");
		const MeshRendererDesc::MaterialDesc *materials = (const MeshRendererDesc::MaterialDesc *)(meshes + 1);
		UnitId unit = unit_lookup[unit_index[i]];
		CE_ASSERT(!hash_map::has(_map, unit), "Unit already has a mesh component");

		TransformId ti = _render_world->_scene_graph->instance(unit);
		CE_ASSERT(is_valid(ti), "Mesh Component requires a Transform Component");

		if (_data.size == _data.capacity)
			grow();

		const MeshResource *mr = (MeshResource *)_render_world->_resource_manager->get(RESOURCE_TYPE_MESH, meshes->mesh_resource);
		const MeshGeometry *mg = mr->geometry(meshes->geometry_name);
		const MaterialResource *mat_res = (MaterialResource *)_render_world->_resource_manager->get(RESOURCE_TYPE_MATERIAL, materials[0].material_resource);

		Material *base_material = _render_world->_material_manager->create_material(mat_res);

		const u32 last = _data.size;
		if (last < _data.bindings_size) {
			if (_data.slots[last]._id != 0) {
				if (_data.bindings_size == _data.bindings_capacity)
					allocate(_data.capacity, _data.bindings_capacity * 2 + 1);
				const u32 moved_binding = _data.bindings_size++;
				_data.bindings[moved_binding] = _data.bindings[last];
				_data.slots[moved_binding] = _data.slots[last];

				u32 owner = 0;
				for (; owner < _data.size; ++owner) {
					u32 previous = owner;
					while (previous != UINT32_MAX && _data.bindings[previous].next != last)
						previous = _data.bindings[previous].next;
					if (previous == UINT32_MAX)
						continue;
					_data.bindings[previous].next = moved_binding;
					update_draw_bindings(owner);
					break;
				}
				CE_ASSERT(owner < _data.size, "Material binding owner not found");
			} else {
				u32 previous = UINT32_MAX;
				u32 binding_i = _data.bindings_free_list;
				while (binding_i != UINT32_MAX && binding_i != last) {
					previous = binding_i;
					binding_i = _data.bindings[binding_i].next;
				}
				CE_ASSERT(binding_i == last, "Free material binding not found");
				if (previous == UINT32_MAX)
					_data.bindings_free_list = _data.bindings[last].next;
				else
					_data.bindings[previous].next = _data.bindings[last].next;
			}
		} else {
			if (_data.bindings_size == _data.bindings_capacity)
				allocate(_data.capacity, _data.bindings_capacity * 2 + 1);
			++_data.bindings_size;
		}

		_data.unit[last]     = unit;
		_data.resource[last] = mr;
		_data.geometry[last] = mg;
		_data.mesh[last] = {
			mg->vertex_buffer,
			mg->index_buffer,
			UINT32_MAX,
			UINT32_MAX,
			meshes->render_layer
		};
		_data.world[last]    = _render_world->_scene_graph->world_pose(ti);
		_data.obb[last]      = mg->obb;
		_data.sphere[last]   = mg->sphere;
		_data.skeleton[last] = NULL;
		_data.lod_group_unit[last] = UNIT_INVALID;
		_data.flags[last]    = meshes->flags | RenderableFlags::DIRTY;
		_data.prev_flags[last] = 0;
		_data.draw_cache[last] = UINT32_MAX;
		_data.geometry_name[last] = meshes->geometry_name;
		_dirty = true;

		hash_map::set(_map, unit, alloc_id(last));
		++_data.size;

		const MeshMaterialRange &first_range = mg->material_ranges[0];
		MaterialBinding &first_binding = _data.bindings[last];
		first_binding.material = base_material;
		first_binding.resource = mat_res;
		first_binding.index_offset = first_range.index_offset;
		first_binding.num_indices = first_range.num_indices;
		first_binding.next = UINT32_MAX;
		_data.slots[last] = first_range.slot;

		u32 last_binding = last;
		for (u32 j = 1; j < mg->num_material_ranges; ++j) {
			const MeshMaterialRange &range = mg->material_ranges[j];
			u32 slot_i;
			if (_data.bindings_free_list != UINT32_MAX) {
				slot_i = _data.bindings_free_list;
				_data.bindings_free_list = _data.bindings[slot_i].next;
			} else {
				if (_data.bindings_size == _data.bindings_capacity)
					allocate(_data.capacity, _data.bindings_capacity * 2 + 1);
				slot_i = _data.bindings_size++;
			}
			MaterialBinding &binding = _data.bindings[slot_i];
			binding.material = base_material;
			binding.resource = mat_res;
			binding.index_offset = range.index_offset;
			binding.num_indices = range.num_indices;
			binding.next = UINT32_MAX;
			_data.slots[slot_i] = range.slot;
			_data.bindings[last_binding].next = slot_i;
			last_binding = slot_i;
		}

		for (u32 j = 1; j < meshes->num_materials; ++j) {
			if (material(last, materials[j].slot) == NULL) {
				char name[STRING_ID32_BUF_LEN];
				logw(RENDER_WORLD, "Mesh material slot #ID(%s) not found; ignoring assignment."
					, materials[j].slot.to_string(name, sizeof(name)));
				continue;
			}
			set_material(last, materials[j].slot, materials[j].material_resource);
		}
		update_draw_bindings(last);
		meshes = (const MeshRendererDesc *)(materials + meshes->num_materials);
	}
}

Material *RenderWorld::MeshManager::material(u32 mesh_i, StringId32 slot)
{
	for (u32 i = mesh_i; i != UINT32_MAX; i = _data.bindings[i].next) {
		if (_data.slots[i] == slot)
			return _data.bindings[i].material;
	}
	return NULL;
}

void RenderWorld::MeshManager::set_material(u32 mesh_i, StringId32 slot, StringId64 material_resource)
{
	u32 binding_i = mesh_i;
	while (binding_i != UINT32_MAX && _data.slots[binding_i] != slot)
		binding_i = _data.bindings[binding_i].next;
	const bool set_all = binding_i == UINT32_MAX && slot == STRING_ID_32("default", UINT32_C(0x5974b5ec));
	CE_ASSERT(binding_i != UINT32_MAX || set_all, "Mesh material slot not found");
	if (set_all)
		binding_i = mesh_i;

	const MaterialResource *resource = (const MaterialResource *)_render_world->_resource_manager->get(RESOURCE_TYPE_MATERIAL, material_resource);
	Material *material = _render_world->_material_manager->create_material(resource);
	do {
		MaterialBinding &binding = _data.bindings[binding_i];
		binding.material = material;
		binding.resource = resource;
		binding_i = set_all ? binding.next : UINT32_MAX;
	} while (binding_i != UINT32_MAX);
}

void RenderWorld::MeshManager::update_draw_bindings(u32 mesh_i)
{
	MeshData &data = _data.mesh[mesh_i];
	data.opaque_head = UINT32_MAX;
	data.transparent_head = UINT32_MAX;
	u32 *opaque = &data.opaque_head;
	u32 *transparent = &data.transparent_head;
	for (u32 i = mesh_i; i != UINT32_MAX; i = _data.bindings[i].next) {
		MaterialBinding &binding = _data.bindings[i];
		binding.next_draw = UINT32_MAX;
		if ((binding.material->_shader.state & BGFX_STATE_BLEND_MASK) != 0) {
			*transparent = i;
			transparent = &binding.next_draw;
		} else {
			*opaque = i;
			opaque = &binding.next_draw;
		}
	}
}

void RenderWorld::MeshManager::free_materials(u32 binding_i)
{
	while (binding_i != UINT32_MAX) {
		MaterialBinding &binding = _data.bindings[binding_i];
		const u32 next = binding.next;
		_data.slots[binding_i] = StringId32(0u);
		binding.next = _data.bindings_free_list;
		_data.bindings_free_list = binding_i;
		binding_i = next;
	}
}

void RenderWorld::MeshManager::destroy(MeshId mesh)
{
	const u32 mesh_i = index(mesh);

	const u32 last      = _data.size - 1;
	const UnitId u      = _data.unit[mesh_i];

	culling_set::fixup(_render_world->_cullable_objects, CullableType::MESH, mesh_i, last);
	culling_set::fixup(_render_world->_cullable_shadow_casters, CullableType::MESH, mesh_i, last);

	_data.unit[mesh_i]     = _data.unit[last];
	_data.resource[mesh_i] = _data.resource[last];
	_data.geometry[mesh_i] = _data.geometry[last];
	_data.mesh[mesh_i] = _data.mesh[last];
	free_materials(_data.bindings[mesh_i].next);
	if (mesh_i != last) {
		_data.bindings[mesh_i] = _data.bindings[last];
		_data.slots[mesh_i] = _data.slots[last];
		update_draw_bindings(mesh_i);
	}
	_data.slots[last] = StringId32(0u);
	_data.bindings[last].next = _data.bindings_free_list;
	_data.bindings_free_list = last;
	_data.world[mesh_i]    = _data.world[last];
	_data.obb[mesh_i]      = _data.obb[last];
	_data.sphere[mesh_i]   = _data.sphere[last];
	_data.skeleton[mesh_i] = _data.skeleton[last];
	_data.lod_group_unit[mesh_i] = _data.lod_group_unit[last];
	_data.flags[mesh_i]    = _data.flags[last];
	_data.prev_flags[mesh_i] = _data.prev_flags[last];
	_data.draw_cache[mesh_i] = _data.draw_cache[last];
	_data.geometry_name[mesh_i] = _data.geometry_name[last];

	if (mesh_i != last) {
		const MeshId last_id = hash_map::get(_map, _data.unit[mesh_i], MeshId { UINT32_MAX });
		_indices[last_id.i & MESH_INDEX_MASK].index = mesh_i;
	}

	const u32 slot = mesh.i & MESH_INDEX_MASK;
	_indices[slot].index = UINT32_MAX;
	_indices[slot].next = _free_list;
	_free_list = slot;

	hash_map::remove(_map, u);
	--_data.size;
}

void RenderWorld::MeshManager::swap(u32 inst_a, u32 inst_b)
{
	if (inst_a == inst_b)
		return;

	const UnitId unit_a = _data.unit[inst_a];
	const UnitId unit_b = _data.unit[inst_b];
	const MeshId id_a = hash_map::get(_map, unit_a, MeshId { UINT32_MAX });
	const MeshId id_b = hash_map::get(_map, unit_b, MeshId { UINT32_MAX });

	exchange(_data.unit[inst_a],     _data.unit[inst_b]);
	exchange(_data.resource[inst_a], _data.resource[inst_b]);
	exchange(_data.geometry[inst_a], _data.geometry[inst_b]);
	exchange(_data.mesh[inst_a],     _data.mesh[inst_b]);
	exchange(_data.bindings[inst_a], _data.bindings[inst_b]);
	exchange(_data.slots[inst_a],    _data.slots[inst_b]);
	exchange(_data.world[inst_a],    _data.world[inst_b]);
	exchange(_data.obb[inst_a],      _data.obb[inst_b]);
	exchange(_data.sphere[inst_a],   _data.sphere[inst_b]);
	exchange(_data.skeleton[inst_a], _data.skeleton[inst_b]);
	exchange(_data.lod_group_unit[inst_a], _data.lod_group_unit[inst_b]);
	exchange(_data.flags[inst_a],    _data.flags[inst_b]);
	exchange(_data.prev_flags[inst_a], _data.prev_flags[inst_b]);
	exchange(_data.draw_cache[inst_a], _data.draw_cache[inst_b]);
	exchange(_data.geometry_name[inst_a], _data.geometry_name[inst_b]);

	_indices[id_a.i & MESH_INDEX_MASK].index = inst_b;
	_indices[id_b.i & MESH_INDEX_MASK].index = inst_a;
	update_draw_bindings(inst_a);
	update_draw_bindings(inst_b);
}

bool RenderWorld::MeshManager::has(UnitId unit)
{
	return is_valid(mesh(unit));
}

void RenderWorld::MeshManager::set_geometry(u32 mesh_i, const MeshResource *mr, StringId32 geometry)
{
	const MeshGeometry *mg = mr->geometry(geometry);
	CE_ENSURE(mg != NULL);
	const MaterialBinding initializer = _data.bindings[mesh_i];

	_data.resource[mesh_i] = mr;
	_data.geometry[mesh_i] = mg;
	_data.mesh[mesh_i].vbh = mg->vertex_buffer;
	_data.mesh[mesh_i].ibh = mg->index_buffer;
	_data.geometry_name[mesh_i] = geometry;

	// Rebuild the chain in geometry order, retaining materials for matching slots.
	const MeshMaterialRange &first_range = mg->material_ranges[0];
	u32 previous = UINT32_MAX;
	u32 binding_i = mesh_i;
	while (binding_i != UINT32_MAX && _data.slots[binding_i] != first_range.slot) {
		previous = binding_i;
		binding_i = _data.bindings[binding_i].next;
	}

	u32 old_head;
	if (binding_i == mesh_i) {
		old_head = _data.bindings[mesh_i].next;
	} else if (binding_i != UINT32_MAX) {
		const MaterialBinding selected = _data.bindings[binding_i];
		const StringId32 selected_slot = _data.slots[binding_i];
		_data.bindings[previous].next = selected.next;
		_data.bindings[binding_i] = _data.bindings[mesh_i];
		_data.slots[binding_i] = _data.slots[mesh_i];
		old_head = binding_i;
		_data.bindings[mesh_i] = selected;
		_data.slots[mesh_i] = selected_slot;
	} else {
		if (_data.bindings_free_list != UINT32_MAX) {
			binding_i = _data.bindings_free_list;
			_data.bindings_free_list = _data.bindings[binding_i].next;
		} else {
			if (_data.bindings_size == _data.bindings_capacity)
				allocate(_data.capacity, _data.bindings_capacity * 2 + 1);
			binding_i = _data.bindings_size++;
		}
		_data.bindings[binding_i] = _data.bindings[mesh_i];
		_data.slots[binding_i] = _data.slots[mesh_i];
		old_head = binding_i;
		_data.bindings[mesh_i] = initializer;
		_data.slots[mesh_i] = first_range.slot;
	}

	_data.bindings[mesh_i].index_offset = first_range.index_offset;
	_data.bindings[mesh_i].num_indices = first_range.num_indices;
	_data.bindings[mesh_i].next = UINT32_MAX;
	u32 new_tail = mesh_i;

	for (u32 i = 1; i < mg->num_material_ranges; ++i) {
		const MeshMaterialRange &range = mg->material_ranges[i];
		const StringId32 slot = range.slot;
		u32 prev = UINT32_MAX;
		binding_i = old_head;
		while (binding_i != UINT32_MAX && _data.slots[binding_i] != slot) {
			prev = binding_i;
			binding_i = _data.bindings[binding_i].next;
		}
		if (binding_i != UINT32_MAX) {
			if (prev == UINT32_MAX)
				old_head = _data.bindings[binding_i].next;
			else
				_data.bindings[prev].next = _data.bindings[binding_i].next;
		} else if (_data.bindings_free_list != UINT32_MAX) {
			binding_i = _data.bindings_free_list;
			_data.bindings_free_list = _data.bindings[binding_i].next;
			_data.bindings[binding_i] = initializer;
			_data.slots[binding_i] = slot;
		} else {
			if (_data.bindings_size == _data.bindings_capacity)
				allocate(_data.capacity, _data.bindings_capacity * 2 + 1);
			binding_i = _data.bindings_size++;
			_data.bindings[binding_i] = initializer;
			_data.slots[binding_i] = slot;
		}

		_data.bindings[binding_i].index_offset = range.index_offset;
		_data.bindings[binding_i].num_indices = range.num_indices;
		_data.bindings[binding_i].next = UINT32_MAX;
		_data.bindings[new_tail].next = binding_i;
		new_tail = binding_i;
	}
	free_materials(old_head);
	update_draw_bindings(mesh_i);
	mesh_update_bounds(*_render_world, mesh_i);
}

MeshId RenderWorld::MeshManager::mesh(UnitId unit)
{
	return hash_map::get(_map, unit, MeshId { UINT32_MAX });
}

void RenderWorld::MeshManager::destroy()
{
	_allocator->deallocate(_data.buffer);
}

MeshId RenderWorld::MeshManager::alloc_id(u32 index)
{
	if (_free_list != UINT32_MAX) {
		const u32 slot = _free_list;
		Index &idx = _indices[slot];
		_free_list = idx.next;
		idx.id.i += MESH_ID_ADD;
		idx.index = index;
		idx.next = UINT32_MAX;
		return idx.id;
	}

	const u32 slot = array::size(_indices);
	CE_ASSERT(slot < MAX_MESHES, "Maximum number of meshes reached");

	Index idx;
	idx.id.i = slot + MESH_ID_ADD;
	idx.index = index;
	idx.next = UINT32_MAX;
	array::push_back(_indices, idx);
	return idx.id;
}

u32 RenderWorld::MeshManager::index(MeshId mesh)
{
	const u32 slot = mesh.i & MESH_INDEX_MASK;
	CE_ASSERT(slot < array::size(_indices), "Index out of bounds");

	Index &idx = _indices[slot];
	CE_ASSERT(idx.id.i == mesh.i, "Invalid mesh");
	return idx.index;
}

void RenderWorld::MeshManager::set_instance_data(u32 ii, SceneGraph &scene_graph, u32 index_offset, u32 num_indices)
{
	if (_data.skeleton[ii] != NULL) {
		AnimationSkeletonInstance *skeleton = (AnimationSkeletonInstance *)_data.skeleton[ii];
		TransformId ti = scene_graph.instance(_data.unit[ii]);
		Matrix4x4 world_pose = scene_graph.world_pose(ti);
		if (_data.draw_cache[ii] == UINT32_MAX) {
			for (u32 b = 0; b < skeleton->num_bones; ++b) {
				TransformId bone_ti = scene_graph.instance(skeleton->bone_lookup[b]);
				skeleton->bones[b] = mesh_animation::skinning_transform(skeleton->offsets[b]
					, scene_graph.world_pose(bone_ti)
					);
			}
			skeleton->bones[0] = world_pose;
			_render_world->_pipeline->add_bones_data(_data.draw_cache[ii], skeleton->bones, skeleton->num_bones);
		}
		_render_world->_pipeline->bind_bones_data(_data.draw_cache[ii]);
		bgfx::setTransform(to_float_ptr(world_pose));
	} else {
		if (_data.draw_cache[ii] == UINT32_MAX)
			_data.draw_cache[ii] = bgfx::setTransform(to_float_ptr(_data.world[ii]));
		else
			bgfx::setTransform(_data.draw_cache[ii]);
	}

	bgfx::setVertexBuffer(0, _data.mesh[ii].vbh);
	bgfx::setIndexBuffer(_data.mesh[ii].ibh, index_offset, num_indices);
}

void RenderWorld::MeshManager::draw_shadow_casters(u8 view_id, SceneGraph &scene_graph, u32 stencil)
{
	u32 num = array::size(_render_world->_cullable_shadow_casters.render);

	for (u32 ii = 0; ii < num; ++ii) {
		u32 mesh_id = _render_world->_cullable_shadow_casters.id[_render_world->_cullable_shadow_casters.render[ii]];

		ShaderData sd = _data.skeleton[mesh_id] != NULL
			? _render_world->_pipeline->_shadow_skinning_shader
			: _render_world->_pipeline->_shadow_shader
			;
		const MeshData &data = _data.mesh[mesh_id];
		if (data.transparent_head == UINT32_MAX) {
			set_instance_data(mesh_id, scene_graph);
			bgfx::setStencil(stencil);
			bgfx::setState(sd.state);
			bgfx::submit(view_id, sd.program);
		} else {
			for (u32 i = data.opaque_head; i != UINT32_MAX; i = _data.bindings[i].next_draw) {
				const MaterialBinding &binding = _data.bindings[i];
				set_instance_data(mesh_id, scene_graph, binding.index_offset, binding.num_indices);
				bgfx::setStencil(stencil);
				bgfx::setState(sd.state);
				bgfx::submit(view_id, sd.program);
			}
		}
	}
}

void RenderWorld::SpriteManager::allocate(u32 num)
{
	CE_ENSURE(num > _data.size);

	const u32 bytes = 0
		+ num*sizeof(UnitId) + alignof(UnitId)
		+ num*sizeof(SpriteResource **) + alignof(SpriteResource *)
		+ num*sizeof(Material **) + alignof(Material *)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(Matrix4x4) + alignof(Matrix4x4)
		+ num*sizeof(OBB) + alignof(OBB)
		+ num*sizeof(Sphere) + alignof(Sphere)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
#if CROWN_CAN_RELOAD
		+ num*sizeof(MaterialResource **) + alignof(MaterialResource *)
#endif
		+ 0
		;

	SpriteInstanceData new_data;
	new_data.size = _data.size;
	new_data.capacity = num;
	new_data.buffer = _allocator->allocate(bytes);

	new_data.unit     = (UnitId *               )memory::align_top(new_data.buffer,         alignof(UnitId));
	new_data.resource = (const SpriteResource **)memory::align_top(new_data.unit + num,     alignof(SpriteResource *));
	new_data.material = (Material **            )memory::align_top(new_data.resource + num, alignof(Material *));
	new_data.frame    = (u32 *                  )memory::align_top(new_data.material + num, alignof(u32));
	new_data.world    = (Matrix4x4 *            )memory::align_top(new_data.frame + num,    alignof(Matrix4x4));
	new_data.obb      = (OBB *                  )memory::align_top(new_data.world + num,    alignof(OBB));
	new_data.sphere   = (Sphere *               )memory::align_top(new_data.obb + num,      alignof(Sphere));
	new_data.flags    = (u32 *                  )memory::align_top(new_data.sphere + num,   alignof(u32));
	new_data.prev_flags = (u32 *               )memory::align_top(new_data.flags + num,    alignof(u32));
	new_data.layer    = (u32 *                  )memory::align_top(new_data.prev_flags + num, alignof(u32));
	new_data.depth    = (u32 *                  )memory::align_top(new_data.layer + num,    alignof(u32));
#if CROWN_CAN_RELOAD
	new_data.material_resource = (const MaterialResource **)memory::align_top(new_data.depth + num, alignof(MaterialResource *));
#endif

	memcpy(new_data.unit, _data.unit, _data.size * sizeof(UnitId));
	memcpy(new_data.resource, _data.resource, _data.size * sizeof(SpriteResource**));
	memcpy(new_data.material, _data.material, _data.size * sizeof(Material **));
	memcpy(new_data.frame, _data.frame, _data.size * sizeof(u32));
	memcpy(new_data.world, _data.world, _data.size * sizeof(Matrix4x4));
	memcpy(new_data.obb, _data.obb, _data.size * sizeof(OBB));
	memcpy(new_data.sphere, _data.sphere, _data.size * sizeof(Sphere));
	memcpy(new_data.flags, _data.flags, _data.size * sizeof(u32));
	memcpy(new_data.prev_flags, _data.prev_flags, _data.size * sizeof(u32));
	memcpy(new_data.layer, _data.layer, _data.size * sizeof(u32));
	memcpy(new_data.depth, _data.depth, _data.size * sizeof(u32));
#if CROWN_CAN_RELOAD
	memcpy(new_data.material_resource, _data.material_resource, _data.size * sizeof(MaterialResource *));
#endif

	_allocator->deallocate(_data.buffer);
	_data = new_data;
}

void RenderWorld::SpriteManager::grow()
{
	allocate(_data.capacity * 2 + 1);
}

void RenderWorld::SpriteManager::create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const SpriteRendererDesc *sprites = (SpriteRendererDesc *)components_data;
	culling_set::reserve_objects(*_render_world, num);

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];
		CE_ASSERT(!hash_map::has(_map, unit), "Unit already has a sprite component");

		TransformId ti = _render_world->_scene_graph->instance(unit);
		CE_ASSERT(is_valid(ti), "Sprite Component requires a Transform Component");

		if (_data.size == _data.capacity)
			grow();

		const SpriteResource *sr = (SpriteResource *)_render_world->_resource_manager->get(RESOURCE_TYPE_SPRITE, sprites[i].sprite_resource);
		const MaterialResource *mat_res = (MaterialResource *)_render_world->_resource_manager->get(RESOURCE_TYPE_MATERIAL, sprites[i].material_resource);
		_render_world->_material_manager->create_material(mat_res);

		const u32 last = _data.size;

		_data.unit[last]       = unit;
		_data.resource[last]   = sr;
		_data.material[last]   = _render_world->_material_manager->get(mat_res);
		_data.frame[last]      = 0;
		_data.world[last]      = _render_world->_scene_graph->world_pose(ti);
		_data.obb[last]        = sr->obb;
		_data.sphere[last]     = sr->sphere;
		_data.flags[last]      = sprites[i].flags | RenderableFlags::DIRTY;
		_data.prev_flags[last] = 0;
		_data.layer[last]      = sprites[i].layer;
		_data.depth[last]      = sprites[i].depth;
#if CROWN_CAN_RELOAD
		_data.material_resource[last] = mat_res;
#endif

		hash_map::set(_map, unit, last);
		++_data.size;
		_dirty = true;
	}
}

void RenderWorld::SpriteManager::destroy(SpriteId inst)
{
	CE_ASSERT(inst.i < _data.size, "Index out of bounds");

	const u32 last      = _data.size - 1;
	const UnitId u      = _data.unit[inst.i];
	const UnitId last_u = _data.unit[last];

	culling_set::fixup(_render_world->_cullable_objects, CullableType::SPRITE, inst.i, last);

	_data.unit[inst.i]       = _data.unit[last];
	_data.resource[inst.i]   = _data.resource[last];
	_data.material[inst.i]   = _data.material[last];
	_data.frame[inst.i]      = _data.frame[last];
	_data.world[inst.i]      = _data.world[last];
	_data.obb[inst.i]        = _data.obb[last];
	_data.sphere[inst.i]     = _data.sphere[last];
	_data.flags[inst.i]      = _data.flags[last];
	_data.prev_flags[inst.i] = _data.prev_flags[last];
	_data.layer[inst.i]      = _data.layer[last];
	_data.depth[inst.i]      = _data.depth[last];
#if CROWN_CAN_RELOAD
	_data.material_resource[inst.i] = _data.material_resource[last];
#endif

	hash_map::set(_map, last_u, inst.i);
	hash_map::remove(_map, u);
	--_data.size;
}

void RenderWorld::SpriteManager::swap(u32 inst_a, u32 inst_b)
{
	if (inst_a == inst_b)
		return;

	const UnitId unit_a = _data.unit[inst_a];
	const UnitId unit_b = _data.unit[inst_b];

	exchange(_data.unit[inst_a],       _data.unit[inst_b]);
	exchange(_data.resource[inst_a],   _data.resource[inst_b]);
	exchange(_data.material[inst_a],   _data.material[inst_b]);
	exchange(_data.frame[inst_a],      _data.frame[inst_b]);
	exchange(_data.world[inst_a],      _data.world[inst_b]);
	exchange(_data.obb[inst_a],        _data.obb[inst_b]);
	exchange(_data.sphere[inst_a],     _data.sphere[inst_b]);
	exchange(_data.flags[inst_a],      _data.flags[inst_b]);
	exchange(_data.prev_flags[inst_a], _data.prev_flags[inst_b]);
	exchange(_data.layer[inst_a],      _data.layer[inst_b]);
	exchange(_data.depth[inst_a],      _data.depth[inst_b]);
#if CROWN_CAN_RELOAD
	exchange(_data.material_resource[inst_a], _data.material_resource[inst_b]);
#endif

	hash_map::set(_map, unit_a, inst_b);
	hash_map::set(_map, unit_b, inst_a);
}

bool RenderWorld::SpriteManager::has(UnitId unit)
{
	return is_valid(sprite(unit));
}

SpriteId RenderWorld::SpriteManager::sprite(UnitId unit)
{
	return make_instance(hash_map::get(_map, unit, UINT32_MAX));
}

void RenderWorld::SpriteManager::destroy()
{
	_allocator->deallocate(_data.buffer);
}

void RenderWorld::SpriteManager::set_instance_data(f32 **vdata_, u16 **idata_, bgfx::TransientVertexBuffer &tvb, bgfx::TransientIndexBuffer &tib, u32 sprite_id, u32 slot)
{
	f32 *vdata = *vdata_;
	u16 *idata = *idata_;

	const f32 *frame = sprite_resource::frame_data(_data.resource[sprite_id]
		, _data.frame[sprite_id] % _data.resource[sprite_id]->num_frames
		);

	f32 u0 = frame[ 3]; // u
	f32 v0 = frame[ 4]; // v

	f32 u1 = frame[ 8]; // u
	f32 v1 = frame[ 9]; // v

	f32 u2 = frame[13]; // u
	f32 v2 = frame[14]; // v

	f32 u3 = frame[18]; // u
	f32 v3 = frame[19]; // v

	if ((_data.flags[sprite_id] & RenderableFlags::SPRITE_FLIP_X) != 0) {
		f32 u;
		u = u0; u0 = u1; u1 = u;
		u = u2; u2 = u3; u3 = u;
	}

	if ((_data.flags[sprite_id] & RenderableFlags::SPRITE_FLIP_Y) != 0) {
		f32 v;
		v = v0; v0 = v2; v2 = v;
		v = v1; v1 = v3; v3 = v;
	}

	vdata[ 0] = frame[ 0]; // x
	vdata[ 1] = frame[ 1]; // y
	vdata[ 2] = frame[ 2]; // z
	vdata[ 3] = u0;
	vdata[ 4] = v0;

	vdata[ 5] = frame[ 5]; // x
	vdata[ 6] = frame[ 6]; // y
	vdata[ 7] = frame[ 7]; // z
	vdata[ 8] = u1;
	vdata[ 9] = v1;

	vdata[10] = frame[10]; // x
	vdata[11] = frame[11]; // y
	vdata[12] = frame[12]; // z
	vdata[13] = u2;
	vdata[14] = v2;

	vdata[15] = frame[15]; // x
	vdata[16] = frame[16]; // y
	vdata[17] = frame[17]; // z
	vdata[18] = u3;
	vdata[19] = v3;

	*vdata_ += 20;

	idata[0] = slot*4 + 0;
	idata[1] = slot*4 + 1;
	idata[2] = slot*4 + 2;
	idata[3] = slot*4 + 0;
	idata[4] = slot*4 + 2;
	idata[5] = slot*4 + 3;

	*idata_ += 6;

	bgfx::setTransform(to_float_ptr(_data.world[sprite_id]));
	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setIndexBuffer(&tib, slot*6, 6);
}

void RenderWorld::LodGroupManager::allocate(u32 num)
{
	CE_ENSURE(num > _data.size);

	const u32 bytes = 0
		+ num*sizeof(UnitId) + alignof(UnitId)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(s32) + alignof(s32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(Matrix4x4) + alignof(Matrix4x4)
		+ num*sizeof(OBB) + alignof(OBB)
		+ num*sizeof(Sphere) + alignof(Sphere)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(MeshId) + alignof(MeshId)
		+ num*sizeof(f32) + alignof(f32)
		+ num*sizeof(MeshId) + alignof(MeshId)
		+ num*sizeof(u32) + alignof(u32)
		;

	LodGroupInstanceData new_data;
	new_data.size = _data.size;
	new_data.capacity = num;
	new_data.buffer = _allocator->allocate(bytes);

	new_data.unit = (UnitId *)memory::align_top(new_data.buffer, alignof(UnitId));
	new_data.first_entry = (u32 *)memory::align_top(new_data.unit + num, alignof(u32));
	new_data.level_count = (u32 *)memory::align_top(new_data.first_entry + num, alignof(u32));
	new_data.level = (s32 *)memory::align_top(new_data.level_count + num, alignof(s32));
	new_data.fade_mode = (u32 *)memory::align_top(new_data.level + num, alignof(u32));
	new_data.world = (Matrix4x4 *)memory::align_top(new_data.fade_mode + num, alignof(Matrix4x4));
	new_data.obb = (OBB *)memory::align_top(new_data.world + num, alignof(OBB));
	new_data.sphere = (Sphere *)memory::align_top(new_data.obb + num, alignof(Sphere));
	new_data.current_level = (u32 *)memory::align_top(new_data.sphere + num, alignof(u32));
	new_data.previous_level = (u32 *)memory::align_top(new_data.current_level + num, alignof(u32));
	new_data.previous_mesh = (MeshId *)memory::align_top(new_data.previous_level + num, alignof(MeshId));
	new_data.fade_time = (f32 *)memory::align_top(new_data.previous_mesh + num, alignof(f32));
	new_data.selected_mesh = (MeshId *)memory::align_top(new_data.fade_time + num, alignof(MeshId));
	new_data.flags = (u32 *)memory::align_top(new_data.selected_mesh + num, alignof(u32));

	memcpy(new_data.unit, _data.unit, _data.size * sizeof(UnitId));
	memcpy(new_data.first_entry, _data.first_entry, _data.size * sizeof(u32));
	memcpy(new_data.level_count, _data.level_count, _data.size * sizeof(u32));
	memcpy(new_data.level, _data.level, _data.size * sizeof(s32));
	memcpy(new_data.fade_mode, _data.fade_mode, _data.size * sizeof(u32));
	memcpy(new_data.world, _data.world, _data.size * sizeof(Matrix4x4));
	memcpy(new_data.obb, _data.obb, _data.size * sizeof(OBB));
	memcpy(new_data.sphere, _data.sphere, _data.size * sizeof(Sphere));
	memcpy(new_data.current_level, _data.current_level, _data.size * sizeof(u32));
	memcpy(new_data.previous_level, _data.previous_level, _data.size * sizeof(u32));
	memcpy(new_data.previous_mesh, _data.previous_mesh, _data.size * sizeof(MeshId));
	memcpy(new_data.fade_time, _data.fade_time, _data.size * sizeof(f32));
	memcpy(new_data.selected_mesh, _data.selected_mesh, _data.size * sizeof(MeshId));
	memcpy(new_data.flags, _data.flags, _data.size * sizeof(u32));

	_allocator->deallocate(_data.buffer);
	_data = new_data;
}

void RenderWorld::LodGroupManager::grow()
{
	allocate(_data.capacity * 2 + 1);
}

void RenderWorld::LodGroupManager::create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const char *data = (const char *)components_data;
	culling_set::reserve_objects(*_render_world, num);

	// Create LOD groups.
	for (u32 i = 0; i < num; ++i) {
		const LodGroupDesc *desc = (const LodGroupDesc *)data;
		const LodDesc *levels = (const LodDesc *)(desc + 1);
		UnitId unit = unit_lookup[unit_index[i]];

		CE_ASSERT(desc->num_levels > 0, "LOD group must have at least one level");
		CE_ASSERT(desc->level == -1 || (u32)desc->level < desc->num_levels, "Invalid LOD group level");
		CE_ASSERT(!hash_map::has(_map, unit), "Unit already has a LOD group component");

		TransformId ti = _render_world->_scene_graph->instance(unit);
		CE_ASSERT(is_valid(ti), "LOD Group Component requires a Transform Component");

		if (_data.size == _data.capacity)
			grow();

		const u32 group_idx = _data.size++;
		_data.unit[group_idx] = unit;
		_data.level_count[group_idx] = desc->num_levels;
		_data.level[group_idx] = desc->level;
		_data.fade_mode[group_idx] = desc->fade_mode;
		_data.world[group_idx] = _render_world->_scene_graph->world_pose(ti);
		_data.current_level[group_idx] = UINT32_MAX;
		_data.previous_level[group_idx] = UINT32_MAX;
		_data.previous_mesh[group_idx] = { UINT32_MAX };
		_data.fade_time[group_idx] = 0.0f;
		_data.selected_mesh[group_idx] = { UINT32_MAX };
		_data.flags[group_idx] = 0u;

		u32 first_entry_idx = UINT32_MAX;
		u32 prev_entry_idx = UINT32_MAX;
		u32 l = 0;

		// Allocate LOD entries.
		while (l < desc->num_levels) {
			const u32 entry_idx = alloc_entry();

			if (first_entry_idx == UINT32_MAX)
				first_entry_idx = entry_idx;
			if (prev_entry_idx != UINT32_MAX)
				_entries[prev_entry_idx].next = entry_idx;

			LodGroupEntry &entry = _entries[entry_idx];

			// Lookup mesh instances.
			while (l < desc->num_levels && entry.count < countof(entry.levels)) {
				const u32 slot = entry.count++;
				entry.levels[slot].screen_size = levels[l].screen_size;
				entry.levels[slot].mesh = { UINT32_MAX };

				if (levels[l].unit_index != UINT32_MAX) {
					const UnitId mesh_unit = unit_lookup[levels[l].unit_index];
					const MeshId mesh = _render_world->mesh_instance(mesh_unit);
					CE_ASSERT(is_valid(mesh), "LOD group level requires a Mesh Renderer Component");
					const u32 mesh_i = _render_world->_mesh_manager.index(mesh);
					CE_ASSERT(_render_world->_mesh_manager._data.lod_group_unit[mesh_i] == UNIT_INVALID, "Mesh already belongs to a LOD group");

					entry.levels[slot].mesh = mesh;
					_render_world->_mesh_manager._data.lod_group_unit[mesh_i] = unit;

					_render_world->_mesh_manager._data.flags[mesh_i] |= RenderableFlags::SKIP_CULLING | RenderableFlags::DIRTY;
					_render_world->_mesh_manager._dirty = true;

					culling_set::remove(_render_world->_cullable_objects, CullableType::MESH, mesh_i);
					culling_set::remove(_render_world->_cullable_shadow_casters, CullableType::MESH, mesh_i);
				}

				++l;
			}

			prev_entry_idx = entry_idx;
		}

		_data.first_entry[group_idx] = first_entry_idx;
		update_bounds(group_idx);

		culling_set::add(_render_world->_cullable_objects
			, { _data.world[group_idx]
				, _data.sphere[group_idx]
				, _data.obb[group_idx]
				, group_idx
				, CullableType::LOD_GROUP
			}
			);

		hash_map::set(_map, unit, group_idx);

		data = (const char *)(levels + desc->num_levels);
	}
}

void RenderWorld::LodGroupManager::update_bounds(u32 lod_group)
{
	CE_ASSERT(lod_group < _data.size, "Index out of bounds");

	bool has_bounds = false;
	OBB bounds;
	Sphere bounds_sphere;
	Matrix4x4 world_inv = _data.world[lod_group];
	invert(world_inv);

	u32 entry_idx = _data.first_entry[lod_group];
	while (entry_idx != UINT32_MAX) {
		const LodGroupEntry &entry = _entries[entry_idx];

		for (u32 s = 0; s < entry.count; ++s) {
			const MeshId mesh = entry.levels[s].mesh;
			if (!is_valid(mesh))
				continue;

			const u32 mesh_i = _render_world->_mesh_manager.index(mesh);
			OBB obb = _render_world->_mesh_manager._data.obb[mesh_i];
			obb.tm = obb.tm * _render_world->_mesh_manager._data.world[mesh_i] * world_inv;

			Sphere mesh_sphere;
			sphere::transform(mesh_sphere
				, _render_world->_mesh_manager._data.sphere[mesh_i]
				, _render_world->_mesh_manager._data.world[mesh_i] * world_inv
				);

			if (!has_bounds) {
				bounds = obb;
				bounds_sphere = mesh_sphere;
				has_bounds = true;
			} else {
				bounds = obb::merge(bounds, obb);
				bounds_sphere = sphere::merge(bounds_sphere, mesh_sphere);
			}
		}

		entry_idx = entry.next;
	}

	if (!has_bounds) {
		_data.obb[lod_group].tm = MATRIX4X4_IDENTITY;
		_data.obb[lod_group].half_extents = VECTOR3_ZERO;
		_data.sphere[lod_group] = { VECTOR3_ZERO, 0.0f };
	} else {
		_data.obb[lod_group] = bounds;
		_data.sphere[lod_group] = bounds_sphere;
	}
}

void RenderWorld::LodGroupManager::detach_mesh(MeshId mesh)
{
	const u32 mesh_i = _render_world->_mesh_manager.index(mesh);
	const UnitId lod_group_unit = _render_world->_mesh_manager._data.lod_group_unit[mesh_i];
	if (lod_group_unit == UNIT_INVALID)
		return;

	const LodGroupId lod_group = this->lod_group(lod_group_unit);
	CE_ENSURE(is_valid(lod_group));

	u32 entry_idx = _data.first_entry[lod_group.i];
	while (entry_idx != UINT32_MAX) {
		LodGroupEntry &entry = _entries[entry_idx];

		for (u32 i = 0; i < entry.count; ++i) {
			if (entry.levels[i].mesh.i != mesh.i)
				continue;

			entry.levels[i].mesh = { UINT32_MAX };
			_render_world->_mesh_manager._data.lod_group_unit[mesh_i] = UNIT_INVALID;
			if (_data.selected_mesh[lod_group.i].i == mesh.i) {
				_data.current_level[lod_group.i] = UINT32_MAX;
				_data.selected_mesh[lod_group.i] = { UINT32_MAX };
			}
			if (_data.previous_mesh[lod_group.i].i == mesh.i) {
				_data.previous_level[lod_group.i] = UINT32_MAX;
				_data.previous_mesh[lod_group.i] = { UINT32_MAX };
				_data.fade_time[lod_group.i] = 0.0f;
			}
			update_bounds(lod_group.i);
			_data.flags[lod_group.i] |= RenderableFlags::DIRTY;
			_dirty = true;
			return;
		}

		entry_idx = entry.next;
	}

	CE_FATAL("LOD group mesh not found");
}

void RenderWorld::LodGroupManager::destroy(LodGroupId lod_group)
{
	CE_ASSERT(lod_group.i < _data.size, "Index out of bounds");

	const u32 last = _data.size - 1;
	const UnitId u = _data.unit[lod_group.i];
	const UnitId last_u = _data.unit[last];

	culling_set::fixup(_render_world->_cullable_objects, CullableType::LOD_GROUP, lod_group.i, last);

	u32 entry_idx = _data.first_entry[lod_group.i];
	while (entry_idx != UINT32_MAX) {
		LodGroupEntry &entry = _entries[entry_idx];

		for (u32 i = 0; i < entry.count; ++i) {
			const MeshId mesh = entry.levels[i].mesh;
			if (!is_valid(mesh))
				continue;

			const u32 mesh_i = _render_world->_mesh_manager.index(mesh);
			_render_world->_mesh_manager._data.lod_group_unit[mesh_i] = UNIT_INVALID;
			_render_world->_mesh_manager._data.flags[mesh_i] &= ~RenderableFlags::SKIP_CULLING;
			_render_world->_mesh_manager._data.flags[mesh_i] |= RenderableFlags::DIRTY;
			_render_world->_mesh_manager._data.prev_flags[mesh_i] = 0u;
		}

		entry_idx = entry.next;
	}
	_render_world->_mesh_manager._dirty = true;

	free_entry_chain(_data.first_entry[lod_group.i]);

	_data.unit[lod_group.i] = _data.unit[last];
	_data.first_entry[lod_group.i] = _data.first_entry[last];
	_data.level_count[lod_group.i] = _data.level_count[last];
	_data.level[lod_group.i] = _data.level[last];
	_data.fade_mode[lod_group.i] = _data.fade_mode[last];
	_data.world[lod_group.i] = _data.world[last];
	_data.obb[lod_group.i] = _data.obb[last];
	_data.sphere[lod_group.i] = _data.sphere[last];
	_data.current_level[lod_group.i] = _data.current_level[last];
	_data.previous_level[lod_group.i] = _data.previous_level[last];
	_data.previous_mesh[lod_group.i] = _data.previous_mesh[last];
	_data.fade_time[lod_group.i] = _data.fade_time[last];
	_data.selected_mesh[lod_group.i] = _data.selected_mesh[last];
	_data.flags[lod_group.i] = _data.flags[last];

	--_data.size;

	hash_map::set(_map, last_u, lod_group.i);
	hash_map::remove(_map, u);
}

bool RenderWorld::LodGroupManager::has(UnitId unit)
{
	return is_valid(lod_group(unit));
}

LodGroupId RenderWorld::LodGroupManager::lod_group(UnitId unit)
{
	return make_instance(hash_map::get(_map, unit, UINT32_MAX));
}

void RenderWorld::LodGroupManager::select_level(u32 lod_group, const Matrix4x4 &view_proj, f32 dt)
{
	CE_ASSERT(lod_group < _data.size, "Index out of bounds");

	const s32 level = _data.level[lod_group];
	const bool automatic = level < 0;
	f32 screen_size = 0.0f;

	if (automatic) {
		Vector3 vertices[8];
		OBB obb = _data.obb[lod_group];
		obb.tm = obb.tm * _data.world[lod_group];
		obb::to_vertices(vertices, obb);

		f32 min_y =  FLT_MAX;
		f32 max_y = -FLT_MAX;

		// Project OBB corners to compute the screen-space height.
		for (u32 i = 0; i < countof(vertices); ++i) {
			const Vector4 p = { vertices[i].x, vertices[i].y, vertices[i].z, 1.0f };
			const Vector4 clip = p * view_proj;
			const f32 inv_w = 1.0f / clip.w;
			const f32 ndc_y = clip.y * inv_w;

			min_y = min(min_y, ndc_y);
			max_y = max(max_y, ndc_y);
		}

		const f32 screen_height = max_y - min_y;
		screen_size = clamp(screen_height * 0.5f, 0.0f, 1.0f);
	}

	u32 target_level = 0;
	MeshId target_mesh = { UINT32_MAX };
	bool target_found = false;
	u32 level_index = 0;
	u32 entry_idx = _data.first_entry[lod_group];

	// Resolve target level and mesh.
	while (entry_idx != UINT32_MAX) {
		const LodGroupEntry &entry = _entries[entry_idx];

		for (u32 s = 0; s < entry.count; ++s) {
			const LodLevelData &lod_level = entry.levels[s];

			if (automatic) {
				if (!target_found || screen_size <= lod_level.screen_size) {
					target_level = level_index;
					target_mesh = lod_level.mesh;
					target_found = true;
				}
			} else if (level_index == (u32)level) {
				target_level = level_index;
				target_mesh = lod_level.mesh;
				target_found = true;
				break;
			}

			++level_index;
		}

		if (!automatic && target_found)
			break;

		entry_idx = entry.next;
	}

	CE_ASSERT(target_found, "LOD group has no selected level");

	const u32 old_level = _data.current_level[lod_group];
	if (target_level != old_level) {
		const MeshId old_mesh = _data.selected_mesh[lod_group];

		_data.current_level[lod_group] = target_level;
		_data.selected_mesh[lod_group] = target_mesh;

		if (_data.fade_mode[lod_group] == LodFadeMode::CROSSFADE) {
			_data.previous_level[lod_group] = old_level;
			_data.previous_mesh[lod_group] = old_mesh;
			_data.fade_time[lod_group] = 0.0f;
		} else {
			_data.previous_level[lod_group] = UINT32_MAX;
			_data.previous_mesh[lod_group] = { UINT32_MAX };
			_data.fade_time[lod_group] = _render_world->_pipeline->_render_settings.lod_fade_duration;
		}
	}

	if (_data.fade_mode[lod_group] == LodFadeMode::CROSSFADE
		&& is_valid(_data.previous_mesh[lod_group])
		) {
		const f32 fade_duration = _render_world->_pipeline->_render_settings.lod_fade_duration;

		if (fade_duration <= 0.0f) {
			_data.fade_time[lod_group] = 0.0f;
			_data.previous_level[lod_group] = UINT32_MAX;
			_data.previous_mesh[lod_group] = { UINT32_MAX };
		} else {
			_data.fade_time[lod_group] += dt;

			const f32 current_fade = clamp(_data.fade_time[lod_group] / fade_duration, 0.0f, 1.0f);
			if (current_fade >= 1.0f) {
				_data.previous_level[lod_group] = UINT32_MAX;
				_data.previous_mesh[lod_group] = { UINT32_MAX };
			}
		}
	}
}

void RenderWorld::LodGroupManager::destroy()
{
	_allocator->deallocate(_data.buffer);
}

u32 RenderWorld::LodGroupManager::alloc_entry()
{
	if (_free_list != UINT32_MAX) {
		const u32 entry_idx = _free_list;
		LodGroupEntry &entry = _entries[entry_idx];
		_free_list = entry.next;
		entry.count = 0;
		entry.next = UINT32_MAX;
		return entry_idx;
	}

	LodGroupEntry entry;
	memset(&entry, 0, sizeof(entry));
	entry.next = UINT32_MAX;
	array::push_back(_entries, entry);
	return array::size(_entries) - 1;
}

void RenderWorld::LodGroupManager::free_entry_chain(u32 entry_idx)
{
	while (entry_idx != UINT32_MAX) {
		LodGroupEntry &entry = _entries[entry_idx];
		const u32 next = entry.next;
		entry.count = 0;
		entry.next = _free_list;
		_free_list = entry_idx;
		entry_idx = next;
	}
}

void RenderWorld::LightManager::allocate(u32 num)
{
	CE_ENSURE(num > _data.size);

	// Reserve the culling and sorting scratch space when the light storage grows.
	array::resize(_sort_keys, num);
	array::reserve(_directional_lights, num);
	array::reserve(_local_lights_omni, min(num, (u32)MAX_NUM_LIGHTS));
	array::reserve(_local_lights_spot, min(num, (u32)MAX_NUM_LIGHTS));
	culling_set::reserve(_render_world->_cullable_lights, num);

	const u32 bytes = 0
		+ num*sizeof(UnitId) + alignof(UnitId)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(Matrix4x4) + alignof(Matrix4x4)
		+ num*sizeof(ShaderData) + alignof(ShaderData)
		+ num*sizeof(f32) + alignof(f32)
		+ num*sizeof(f32) + alignof(f32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(ProjectionTexture) + alignof(ProjectionTexture)
#if CROWN_CAN_RELOAD
		+ num*sizeof(TextureResource *) + alignof(TextureResource *)
#endif
;

	LightInstanceData new_data;
	new_data.size = _data.size;
	new_data.capacity = num;
	new_data.buffer = _allocator->allocate(bytes);

	new_data.unit = (UnitId *)memory::align_top(new_data.buffer, alignof(UnitId));
	new_data.flag = (u32 *)memory::align_top(new_data.unit + num, alignof(u32));
	new_data.prev_flags = (u32 *)memory::align_top(new_data.flag + num, alignof(u32));
	new_data.type = (u32 *)memory::align_top(new_data.prev_flags + num, alignof(u32));
	new_data.world = (Matrix4x4 *)memory::align_top(new_data.type + num, alignof(Matrix4x4));
	new_data.shader = (ShaderData *)memory::align_top(new_data.world + num, alignof(ShaderData));
	new_data.cookie_data = (ProjectionTexture *)memory::align_top(new_data.shader + num, alignof(ProjectionTexture));
#if CROWN_CAN_RELOAD
	new_data.cookie_resource = (const TextureResource **)memory::align_top(new_data.cookie_data + num, alignof(TextureResource *));
#endif

	memcpy(new_data.unit, _data.unit, _data.size * sizeof(*new_data.unit));
	memcpy(new_data.flag, _data.flag, _data.size * sizeof(*new_data.flag));
	memcpy(new_data.prev_flags, _data.prev_flags, _data.size * sizeof(*new_data.prev_flags));
	memcpy(new_data.type, _data.type, _data.size * sizeof(*new_data.type));
	memcpy(new_data.world, _data.world, _data.size * sizeof(*new_data.world));
	memcpy(new_data.shader, _data.shader, _data.size * sizeof(ShaderData));
	memcpy(new_data.cookie_data, _data.cookie_data, _data.size * sizeof(*new_data.cookie_data));
#if CROWN_CAN_RELOAD
	memcpy(new_data.cookie_resource, _data.cookie_resource, _data.size * sizeof(*new_data.cookie_resource));
#endif

	_allocator->deallocate(_data.buffer);
	_data = new_data;
}

void RenderWorld::LightManager::grow()
{
	allocate(_data.capacity * 2 + 1);
}

void RenderWorld::LightManager::create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const LightDesc *lights = (LightDesc *)components_data;

	for (u32 i = 0; i < num; ++i) {
		UnitId unit = unit_lookup[unit_index[i]];
		CE_ASSERT(!hash_map::has(_map, unit), "Unit already has a mesh component");

		TransformId ti = _render_world->_scene_graph->instance(unit);
		CE_ASSERT(is_valid(ti), "Light Component requires a Transform Component");

		if (_data.size == _data.capacity)
			grow();

		Matrix4x4 tm = _render_world->_scene_graph->world_pose(ti);
		Vector3 dir = -z(tm);
		normalize(dir);

		const u32 last = _data.size;

		_data.unit[last]               = unit;
		_data.flag[last]               = lights[i].flags | RenderableFlags::DIRTY;
		_data.prev_flags[last]         = 0;
		_data.type[last]               = lights[i].type;
		_data.world[last]              = tm;
		_data.shader[last].color       = lights[i].color;
		_data.shader[last].intensity   = lights[i].intensity;
		_data.shader[last].position    = translation(tm);
		_data.shader[last].range       = lights[i].range;
		_data.shader[last].direction   = dir;
		_data.shader[last].spot_angle  = lights[i].spot_angle;
		_data.shader[last].shadow_bias = lights[i].shadow_bias * s_bias_scale[lights[i].type].depth_bias;
		_data.shader[last].shadow_bias_normal = lights[i].shadow_bias_normal * s_bias_scale[lights[i].type].normal_bias;
		_data.shader[last].atlas_offset = VECTOR2_ZERO;
		_data.shader[last].map_size    = 0.0f;
		_data.shader[last].shadow_texel_scale = 0.0f;
		_data.shader[last].has_cookie  = 0.0f;
		_data.shader[last].cookie_rect = VECTOR4_ZERO;
		_data.shader[last].cookie_up   = VECTOR4_ZERO;
		_data.shader[last].cookie_transform = {
			lights[i].cookie_transform.x,
			lights[i].cookie_transform.y,
			lights[i].cookie_transform.z,
			1.0f / max(lights[i].cookie_transform.x, 0.001f)
		};
		_data.shader[last].mvp[0]      = MATRIX4X4_IDENTITY;
		_data.shader[last].mvp[1]      = MATRIX4X4_IDENTITY;
		_data.shader[last].mvp[2]      = MATRIX4X4_IDENTITY;
		_data.shader[last].mvp[3]      = MATRIX4X4_IDENTITY;

		_dirty = true;
		++_data.size;
		_render_world->light_set_cookie({ last }, lights[i].cookie);
		hash_map::set(_map, unit, last);
	}
}

void RenderWorld::LightManager::destroy(LightId light)
{
	CE_ASSERT(light.i < _data.size, "Index out of bounds");

	const u32 last      = _data.size - 1;
	const UnitId u      = _data.unit[light.i];
	const UnitId last_u = _data.unit[last];

	culling_set::fixup(_render_world->_cullable_lights, CullableType::LIGHT, light.i, last);

	_data.unit[light.i] = _data.unit[last];
	_data.flag[light.i] = _data.flag[last];
	_data.prev_flags[light.i] = _data.prev_flags[last];
	_data.type[light.i] = _data.type[last];
	_data.world[light.i] = _data.world[last];
	_data.shader[light.i] = _data.shader[last];
	_data.cookie_data[light.i] = _data.cookie_data[last];
#if CROWN_CAN_RELOAD
	_data.cookie_resource[light.i] = _data.cookie_resource[last];
#endif

	--_data.size;

	hash_map::set(_map, last_u, light.i);
	hash_map::remove(_map, u);
}

bool RenderWorld::LightManager::has(UnitId unit)
{
	return is_valid(light(unit));
}

LightId RenderWorld::LightManager::light(UnitId unit)
{
	return make_instance(hash_map::get(_map, unit, UINT32_MAX));
}

void RenderWorld::LightManager::destroy()
{
	_allocator->deallocate(_data.buffer);
}

void RenderWorld::LightManager::debug_draw(u32 offset, u32 count, DebugLine &dl, bool draw_bounds)
{
	for (u32 i = offset; i < offset + count; ++i) {
		const Vector3 pos = _data.shader[i].position;
		const Vector3 dir = _data.shader[i].direction;

		switch (_data.type[i]) {
		case LightType::DIRECTIONAL: {
			const Vector3 end = pos + dir*3.0f;
			dl.add_line(pos, end, COLOR4_YELLOW);
			dl.add_cone(pos + dir*2.8f, end, 0.1f, COLOR4_YELLOW);
			break;
		}

		case LightType::OMNI:
		case LightType::SPOT:
			if (_data.type[i] == LightType::OMNI) {
				dl.add_sphere(pos, _data.shader[i].range, COLOR4_YELLOW);
			} else {
				const f32 angle  = _data.shader[i].spot_angle;
				const f32 range  = _data.shader[i].range;
				const f32 radius = ftan(angle)*range;
				dl.add_cone(pos + range*dir, pos, radius, COLOR4_YELLOW, 36, 4);
			}

			if (draw_bounds) {
				Sphere s;
				sphere::transform(s, local_sphere(*this, i), _data.world[i]);
				dl.add_sphere(s.c, s.r, COLOR4_YELLOW);
			}
			break;

		default:
			CE_FATAL("Unknown light type");
			break;
		}
	}
}

void RenderWorld::DecalManager::allocate(u32 num)
{
	CE_ENSURE(num > _data.size);

	array::reserve(_sort_keys, num);

	const u32 bytes = 0
		+ num*sizeof(UnitId) + alignof(UnitId)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(Matrix4x4) + alignof(Matrix4x4)
		+ num*sizeof(ProjectionTexture) + alignof(ProjectionTexture)
		+ num*sizeof(Vector3) + alignof(Vector3)
		+ num*sizeof(f32) + alignof(f32)
		+ num*sizeof(u32) + alignof(u32)
		+ num*sizeof(u32) + alignof(u32)
#if CROWN_CAN_RELOAD
		+ num*sizeof(TextureResource *) + alignof(TextureResource *)
#endif
;

	DecalInstanceData new_data;
	new_data.size = _data.size;
	new_data.capacity = num;
	new_data.buffer = _allocator->allocate(bytes);

	new_data.unit = (UnitId *)memory::align_top(new_data.buffer, alignof(UnitId));
	new_data.flags = (u32 *)memory::align_top(new_data.unit + num, alignof(u32));
	new_data.prev_flags = (u32 *)memory::align_top(new_data.flags + num, alignof(u32));
	new_data.world = (Matrix4x4 *)memory::align_top(new_data.prev_flags + num, alignof(Matrix4x4));
	new_data.texture_data = (ProjectionTexture *)memory::align_top(new_data.world + num, alignof(ProjectionTexture));
	new_data.color = (Vector3 *)memory::align_top(new_data.texture_data + num, alignof(Vector3));
	new_data.opacity = (f32 *)memory::align_top(new_data.color + num, alignof(f32));
	new_data.sort_order = (u32 *)memory::align_top(new_data.opacity + num, alignof(u32));
	new_data.cull_mask = (u32 *)memory::align_top(new_data.sort_order + num, alignof(u32));
#if CROWN_CAN_RELOAD
	new_data.texture_resource = (const TextureResource **)memory::align_top(new_data.cull_mask + num, alignof(TextureResource *));
#endif

	if (_data.size != 0) {
		memcpy(new_data.unit, _data.unit, _data.size * sizeof(*new_data.unit));
		memcpy(new_data.flags, _data.flags, _data.size * sizeof(*new_data.flags));
		memcpy(new_data.prev_flags, _data.prev_flags, _data.size * sizeof(*new_data.prev_flags));
		memcpy(new_data.world, _data.world, _data.size * sizeof(*new_data.world));
		memcpy(new_data.texture_data, _data.texture_data, _data.size * sizeof(*new_data.texture_data));
		memcpy(new_data.color, _data.color, _data.size * sizeof(*new_data.color));
		memcpy(new_data.opacity, _data.opacity, _data.size * sizeof(*new_data.opacity));
		memcpy(new_data.sort_order, _data.sort_order, _data.size * sizeof(*new_data.sort_order));
		memcpy(new_data.cull_mask, _data.cull_mask, _data.size * sizeof(*new_data.cull_mask));
#if CROWN_CAN_RELOAD
		memcpy(new_data.texture_resource, _data.texture_resource, _data.size * sizeof(*new_data.texture_resource));
#endif
	}

	_allocator->deallocate(_data.buffer);
	_data = new_data;
}

void RenderWorld::DecalManager::grow()
{
	allocate(_data.capacity * 2 + 1);
}

void RenderWorld::DecalManager::create_instances(const void *components_data
	, u32 num
	, const UnitId *unit_lookup
	, const u32 *unit_index
	)
{
	const DecalDesc *decals = (const DecalDesc *)components_data;
	culling_set::reserve_objects(*_render_world, num);

	for (u32 i = 0; i < num; ++i) {
		const UnitId unit = unit_lookup[unit_index[i]];
		CE_ASSERT(!hash_map::has(_map, unit), "Unit already has a decal component");

		const TransformId ti = _render_world->_scene_graph->instance(unit);
		CE_ASSERT(is_valid(ti), "Decal component requires a transform component");

		if (_data.size == _data.capacity)
			grow();

		const u32 last = _data.size;

		_data.unit[last]       = unit;
		_data.flags[last]      = decals[i].flags | RenderableFlags::DIRTY;
		_data.prev_flags[last] = 0;
		_data.world[last]      = _render_world->_scene_graph->world_pose(ti);
		_data.color[last]      = decals[i].color;
		_data.opacity[last]    = decals[i].opacity;
		_data.sort_order[last] = decals[i].sort_order;
		_data.cull_mask[last]  = decals[i].cull_mask;

		_dirty = true;
		++_data.size;
		_render_world->decal_set_texture(make_instance(last), decals[i].texture);
		hash_map::set(_map, unit, last);
	}
}

void RenderWorld::DecalManager::destroy(DecalId decal)
{
	CE_ASSERT(decal.i < _data.size, "Index out of bounds");

	const u32 last      = _data.size - 1;
	const UnitId u      = _data.unit[decal.i];
	const UnitId last_u = _data.unit[last];

	culling_set::fixup(_render_world->_cullable_objects, CullableType::DECAL, decal.i, last);

	_data.unit[decal.i]         = _data.unit[last];
	_data.flags[decal.i]        = _data.flags[last];
	_data.prev_flags[decal.i]   = _data.prev_flags[last];
	_data.world[decal.i]        = _data.world[last];
	_data.texture_data[decal.i] = _data.texture_data[last];
	_data.color[decal.i]        = _data.color[last];
	_data.opacity[decal.i]      = _data.opacity[last];
	_data.sort_order[decal.i]   = _data.sort_order[last];
	_data.cull_mask[decal.i]    = _data.cull_mask[last];
#if CROWN_CAN_RELOAD
	_data.texture_resource[decal.i] = _data.texture_resource[last];
#endif

	--_data.size;

	hash_map::set(_map, last_u, decal.i);
	hash_map::remove(_map, u);
}

bool RenderWorld::DecalManager::has(UnitId unit)
{
	return is_valid(decal(unit));
}

DecalId RenderWorld::DecalManager::decal(UnitId unit)
{
	return make_instance(hash_map::get(_map, unit, UINT32_MAX));
}

void RenderWorld::DecalManager::destroy()
{
	_allocator->deallocate(_data.buffer);
}

} // namespace crown
