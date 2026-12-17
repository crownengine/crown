/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "core/containers/types.h"
#include "core/math/types.h"
#include "core/strings/string_id.h"
#include "device/pipeline.h"
#include "resource/mesh_resource.h"
#include "resource/mesh_skeleton_resource.h"
#include "resource/shader_resource.h"
#include "resource/types.h"
#include "world/types.h"
#include <bgfx/bgfx.h>

namespace crown
{
struct CullableType
{
	enum Enum
	{
		MESH,
		SPRITE,
		LOD_GROUP,
		LIGHT,
		DECAL
	};
};

struct Cullable
{
	Matrix4x4 world;          ///< World pose of the object.
	Sphere sphere;            ///< Culling sphere of the object in local space.
	OBB obb;
	u32 id;                   ///< ID of the object.
	CullableType::Enum type;  ///< Type of the object.
};

struct CullingSet
{
	Array<Sphere> sphere_w;
	Array<OBB> obb_w;
	Array<u32> id;
	Array<CullableType::Enum> type;
	Array<u32> visible;
	Array<u32> render;

	explicit CullingSet(Allocator &a)
		: sphere_w(a)
		, obb_w(a)
		, id(a)
		, type(a)
		, visible(a)
		, render(a)
	{
	}
};

struct LodLevelData
{
	f32 screen_size; ///< Screen-height threshold in [0, 1].
	MeshId mesh;     ///< Mesh instance for this level.
};

struct LodGroupEntry
{
	LodLevelData levels[3]; ///<
	u32 count;              ///< Occupied slots in this chunk.
	u32 next;               ///< Next chunk index, or UINT32_MAX.
};

struct DecalSortKey
{
	u32 cull_index;
	UnitId unit;
	f32 distance;
};

/// Manages graphics objects in a World.
///
/// @ingroup World
struct RenderWorld
{
	///
	RenderWorld(Allocator &a
		, ResourceManager &rm
		, ShaderManager &sm
		, MaterialManager &mm
		, UnitManager &um
		, Pipeline &pl
		, SceneGraph &sg
		);

	///
	~RenderWorld();

	/// Creates a new mesh instance.
	/// The descriptor must be followed by its MaterialDesc entries.
	MeshId mesh_create(UnitId unit, const MeshRendererDesc &mrd);

	/// Destroys the @a mesh.
	void mesh_destroy(MeshId mesh);

	/// Returns the ID of the mesh owned by the *unit*.
	MeshId mesh_instance(UnitId unit);

	/// Sets the @a geometry of the @a mesh. @a geometry must be a valid geometry name inside @a
	/// mesh_resource.
	/// Keeps matching slot materials, removes absent slots, and initializes new slots with the first material.
	void mesh_set_geometry(MeshId mesh, StringId64 mesh_resource, StringId32 geometry);

	/// Assigns the @a skeleton and selects the corresponding fixed animation bounds.
	void mesh_set_skeleton(MeshId mesh, const AnimationSkeletonInstance *skeleton);

	/// Returns the material bound to @a slot, or the first slot's material when @a slot is omitted.
	/// The slot must exist on the mesh instance.
	Material *mesh_material(MeshId mesh, StringId32 slot = StringId32(0u));

	/// Assigns @a material_resource to the specified @a slot.
	/// If the mesh has no default slot, assigning the default slot assigns all slots.
	void mesh_set_material(MeshId mesh, StringId32 slot, StringId64 material_resource);

	/// Returns whether the @a mesh instance has the specified @a slot.
	bool mesh_has_material(MeshId mesh, StringId32 slot);

	/// Sets whether the @a mesh is @a visible.
	void mesh_set_visible(MeshId mesh, bool visible);

	/// Sets whether the @a mesh casts shadows.
	void mesh_set_cast_shadows(MeshId mesh, bool cast_shadows);

	/// Sets the render layer mask of the @a mesh.
	void mesh_set_render_layer(MeshId mesh, u32 render_layer);

	/// Returns the OBB of the @a mesh.
	OBB mesh_obb(MeshId mesh);

	/// Returns the distance along ray (from, dir) to intersection point with @a mesh
	/// or -1.0 if no intersection.
	f32 mesh_cast_ray(MeshId mesh, const Vector3 &from, const Vector3 &dir);

	/// Creates a new sprite instance.
	SpriteId sprite_create(UnitId unit, const SpriteRendererDesc &srd);

	/// Destroys the sprite @a i.
	void sprite_destroy(SpriteId sprite);

	/// Returns the ID of the sprite owned by the *unit*.
	SpriteId sprite_instance(UnitId unit);

	/// Sets the @a sprite_resource of the @a sprite.
	void sprite_set_sprite(SpriteId sprite, StringId64 sprite_resource_name);

	/// Returns the material of the @a sprite.
	Material *sprite_material(SpriteId sprite);

	/// Sets the material @a id of the @a sprite.
	void sprite_set_material(SpriteId sprite, StringId64 id);

	/// Sets the frame @a index of the @a sprite.
	/// The @a index automatically wraps if it greater than
	/// the total number of frames in the @a sprite.
	void sprite_set_frame(SpriteId sprite, u32 index);

	/// Sets whether the @a sprite is @a visible.
	void sprite_set_visible(SpriteId sprite, bool visible);

	/// Sets whether to flip the @a sprite on the x-axis.
	void sprite_flip_x(SpriteId sprite, bool flip);

	/// Sets whether to flip the @a sprite on the y-axis.
	void sprite_flip_y(SpriteId sprite, bool flip);

	/// Sets the layer of the @a sprite.
	void sprite_set_layer(SpriteId sprite, u32 layer);

	/// Sets the depth of the @a sprite.
	void sprite_set_depth(SpriteId sprite, u32 depth);

	/// Returns the OBB of the @a sprite.
	OBB sprite_obb(SpriteId sprite);

	/// Returns the distance along ray (from, dir) to intersection point with
	/// @a sprite or -1.0 if no intersection.
	f32 sprite_cast_ray(SpriteId sprite, const Vector3 &from, const Vector3 &dir, u32 &layer, u32 &depth);

	/// Returns the ID of the LOD group owned by the *unit*.
	LodGroupId lod_group_instance(UnitId unit);

	/// Creates a new LOD group instance.
	LodGroupId lod_group_create(UnitId unit, s32 level, LodFadeMode::Enum mode, const UnitId *mesh_units, const f32 *screen_sizes, u32 num_levels);

	/// Destroys the @a lod_group.
	void lod_group_destroy(LodGroupId lod_group);

	/// Returns the local-space Oriented-Bounding-Box of the @a lod_group.
	OBB lod_group_obb(LodGroupId lod_group);

	/// Sets the local-space Oriented-Bounding-Box of the @a lod_group.
	void lod_group_set_obb(LodGroupId lod_group, const OBB &obb);

	/// Sets the LOD level to render. Pass -1 to enable automatic LOD selection.
	void lod_group_set_level(LodGroupId lod_group, s32 level);

	/// Sets the fade @a mode of the @a lod_group.
	void lod_group_set_mode(LodGroupId lod_group, LodFadeMode::Enum mode);

	/// Creates a new light instance.
	LightId light_create(UnitId unit, const LightDesc &ld);

	/// Destroys the @a light.
	void light_destroy(LightId light);

	/// Returns the ID of the light owned by the *unit*.
	LightId light_instance(UnitId unit);

	/// Returns the type of the @a light.
	LightType::Enum light_type(LightId light);

	/// Returns the color of the @a light.
	Color4 light_color(LightId light);

	/// Returns the range of the @a light.
	f32 light_range(LightId light);

	/// Returns the intensity of the @a light.
	f32 light_intensity(LightId light);

	/// Returns the spot angle of the @a light.
	f32 light_spot_angle(LightId light);

	/// Returns the normalized shadow bias of the @a light.
	f32 light_shadow_bias(f32 &normal_bias, LightId light);

	/// Sets the @a type of the @a light.
	void light_set_type(LightId light, LightType::Enum type);

	/// Sets the @a color of the @a light.
	void light_set_color(LightId light, const Color4 &color);

	/// Sets the @a range of the @a light.
	void light_set_range(LightId light, f32 range);

	/// Sets the @a intensity of the @a light.
	void light_set_intensity(LightId light, f32 intensity);

	/// Sets the spot @a angle of the @a light.
	void light_set_spot_angle(LightId light, f32 angle);

	/// Sets the normalized shadow @a bias_depth and @a bias_normal of the @a light.
	void light_set_shadow_bias(LightId light, f32 bias_depth, f32 bias_normal);

	/// Sets the @a cookie texture resource of the @a light.
	void light_set_cookie(LightId light, StringId64 cookie);

	/// Removes the cookie texture resource of the @a light.
	void light_remove_cookie(LightId light);

	/// Sets the cookie @a scale and local X/Y @a offset.
	void light_set_cookie_scale_and_offset(LightId light, f32 scale, const Vector2 &offset);

	/// Sets whether the @a light casts shadows.
	void light_set_cast_shadows(LightId light, bool cast_shadows);

	/// Fills @a dl with debug lines from the @a light.
	void light_debug_draw(LightId light, DebugLine &dl, bool draw_bounds = true);

	/// Creates a decal on a unit with a transform.
	DecalId decal_create(UnitId unit, const DecalDesc &desc);

	/// Destroys the @a decal.
	void decal_destroy(DecalId decal);

	/// Returns the ID of the decal owned by @a unit.
	DecalId decal_instance(UnitId unit);

	/// Sets the projected texture. Pass RESOURCE_NAME_INVALID to remove it.
	void decal_set_texture(DecalId decal, StringId64 texture);

	///
	void decal_set_color(DecalId decal, const Vector3 &color);

	///
	void decal_set_opacity(DecalId decal, f32 opacity);

	/// Lower sort orders are projected first.
	void decal_set_sort_order(DecalId decal, u32 sort_order);

	///
	void decal_set_visible(DecalId decal, bool visible);

	/// Projects the @a decal onto meshes sharing at least one bit with @a cull_mask.
	void decal_set_cull_mask(DecalId decal, u32 cull_mask);

	/// Returns the world-space projection volume.
	OBB decal_obb(DecalId decal);

	///
	void fog_create_instances(const void *components_data
		, u32 num
		, const UnitId *unit_lookup
		, const u32 *unit_index
		);

	/// Creates a new fog instance for the @a unit and returns its id.
	/// Note that the fog component is limited to one instance per
	/// World. Every call to this function will overwrite any
	/// previously created fog instance.
	FogId fog_create(UnitId unit, const FogDesc &desc);

	/// Destroys the @a fog instance.
	void fog_destroy(FogId fog);

	/// Returns the ID of the fog owned by the @a unit.
	FogId fog_instance(UnitId unit);

	/// Sets the @a color of the @a fog.
	void fog_set_color(FogId fog, Vector3 color);

	/// Sets the @a density of the @a fog.
	void fog_set_density(FogId fog, float density);

	/// Sets the minimum @a range of the @a fog.
	void fog_set_range_min(FogId fog, float range);

	/// Sets the maximum @a range of the @a fog.
	void fog_set_range_max(FogId fog, float range);

	/// Sets the sun @a blend of the @a fog.
	void fog_set_sun_blend(FogId fog, float sun_blend);

	/// Sets whether the @a fog is @a enabled.
	void fog_set_enabled(FogId fog, bool enable);

	///
	void global_lighting_create_instances(const void *components_data
		, u32 num
		, const UnitId *unit_lookup
		, const u32 *unit_index
		);

	/// Creates a new global lighting instance for @a unit and returns its id.
	GlobalLightingId global_lighting_create(UnitId unit, const GlobalLightingDesc &desc);

	///
	void global_lighting_destroy(u32 global_lighting);

	///
	GlobalLightingId global_lighting_instance(UnitId unit);

	///
	void global_lighting_set_skydome_map(StringId64 texture_name);

	///
	void global_lighting_set_skydome_intensity(f32 intensity);

	///
	void global_lighting_set_ambient_color(Color4 color);

	///
	void global_lighting_set_shadow_distance(f32 distance);

	///
	void bloom_create_instances(const void *components_data
		, u32 num
		, const UnitId *unit_lookup
		, const u32 *unit_index
		);

	/// Creates a new bloom instance for @a unit and returns its id.
	BloomId bloom_create(UnitId unit, const BloomDesc &desc);

	///
	void bloom_destroy(u32 bloom);

	///
	BloomId bloom_instance(UnitId unit);

	///
	void bloom_set_enabled(bool enabled);

	///
	void bloom_set_weight(float mix);

	///
	void bloom_set_intensity(float intensity);

	///
	void bloom_set_threshold(float threshold);

	///
	void color_grading_create_instances(const void *components_data
		, u32 num
		, const UnitId *unit_lookup
		, const u32 *unit_index
		);

	///
	ColorGradingId color_grading_create(UnitId unit, const ColorGradingDesc &desc);

	///
	void color_grading_destroy(u32 color_grading);

	///
	ColorGradingId color_grading_instance(UnitId unit);

	///
	void color_grading_set_enabled(bool enabled);

	///
	void color_grading_set_exposure_bias(float exposure_bias);

	///
	void color_grading_set_contrast(float contrast);

	///
	void color_grading_set_saturation(float saturation);

	///
	void color_grading_set_color_filter(Color4 color_filter);

	///
	void tonemap_create_instances(const void *components_data
		, u32 num
		, const UnitId *unit_lookup
		, const u32 *unit_index
		);

	///
	TonemapId tonemap_create(UnitId unit, const TonemapDesc &desc);

	///
	void tonemap_destroy(u32 tonemap);

	///
	TonemapId tonemap_instance(UnitId unit);

	///
	void tonemap_set_type(TonemapType::Enum type);

	///
	void vignette_create_instances(const void *components_data
		, u32 num
		, const UnitId *unit_lookup
		, const u32 *unit_index
		);

	///
	VignetteId vignette_create(UnitId unit, const VignetteDesc &desc);

	///
	void vignette_destroy(u32 vignette);

	///
	VignetteId vignette_instance(UnitId unit);

	///
	void vignette_set_enabled(bool enabled);

	///
	void vignette_set_radius(f32 radius);

	///
	void vignette_set_softness(f32 softness);

	///
	void vignette_set_roundness(f32 roundness);

	///
	void vignette_set_color(Color4 color);

	///
	void vignette_set_center(Vector2 center);

	///
	void update_transforms(const UnitId *begin, const UnitId *end, const Matrix4x4 *world);

	///
	void sync_cullable_sets();

	///
	void render(f32 dt
		, const Matrix4x4 &view
		, const Matrix4x4 &cull_proj
		, const Matrix4x4 &persp
		, const Vector4 &viewport
		, UnitId skydome_unit
		, DebugLine &dl
		);

	/// Sets whether to @a enable debug drawing
	void enable_debug_drawing(bool enable);

	/// Sets whether @a unit is selected.
	void selection(UnitId unit, bool selected);

	/// Fills @a dl with debug lines
	void debug_draw(DebugLine &dl);

	///
	void unit_destroyed_callback(UnitId unit);

	///
	void reload_materials(const MaterialResource *old_resource, const MaterialResource *new_resource);

	///
	void reload_meshes(const MeshResource *old_resource, const MeshResource *new_resource);

	///
	void reload_sprites(const SpriteResource *old_resource, const SpriteResource *new_resource);

	///
	void reload_textures(const TextureResource *old_resource, const TextureResource *new_resource);

	/// Callback to customize drawing of objects.
	typedef void (*DrawOverride)(u8 view_id, UnitId unit_id, RenderWorld *rw);

	/// List of meshes to be rendered.
	struct MeshManager
	{
		struct MaterialBinding
		{
			Material *material;
			const MaterialResource *resource;
			u32 index_offset;
			u32 num_indices;
			u32 next; ///< Next binding, or UINT32_MAX.
			u32 next_draw;
		};

		struct MeshData
		{
			bgfx::VertexBufferHandle vbh;
			bgfx::IndexBufferHandle ibh;
			u32 opaque_head;
			u32 transparent_head;
			u32 render_layer;
		};

		struct MeshInstanceData
		{
			u32 size;
			u32 capacity;
			u32 bindings_size; ///< Includes mesh heads and bindings on the free list.
			u32 bindings_capacity;
			u32 bindings_free_list;
			void *buffer;

			UnitId *unit;
			const MeshResource **resource;
			const MeshGeometry **geometry;
			MeshData *mesh;
			MaterialBinding *bindings; ///< bindings[i] is the first binding of mesh i.
			StringId32 *slots;         ///< Slot name. Zero means a free binding.
			Matrix4x4 *world;
			OBB *obb;
			Sphere *sphere;
			const AnimationSkeletonInstance **skeleton;
			UnitId *lod_group_unit; ///< Unit that owns this mesh's LOD group, or invalid.
			u32 *flags;
			u32 *prev_flags;
			u32 *draw_cache; ///< BGFX transform index if unskinned, bone texture row if skinned.
			StringId32 *geometry_name; ///< Needed for animation bounds in all builds.
		};

		Allocator *_allocator;
		RenderWorld *_render_world;
		struct Index
		{
			MeshId id;
			u32 index;
			u32 next;
		};

		enum
		{
			MAX_MESHES      = 1 << 20,
			MESH_INDEX_MASK = MAX_MESHES - 1,
			MESH_ID_ADD     = MAX_MESHES
		};

		HashMap<UnitId, MeshId> _map;
		Array<Index> _indices;
		u32 _free_list;
		MeshInstanceData _data;
		bool _dirty;

		///
		MeshManager(Allocator &a, RenderWorld *rw)
			: _allocator(&a)
			, _render_world(rw)
			, _map(a)
			, _indices(a)
			, _free_list(UINT32_MAX)
			, _dirty(true)
		{
			memset(&_data, 0, sizeof(_data));
			_data.bindings_free_list = UINT32_MAX;
		}

		///
		void allocate(u32 num, u32 num_bindings);

		///
		void grow();

		///
		void create_instances(const void *components_data
			, u32 num
			, const UnitId *unit_lookup
			, const u32 *unit_index
			);

		///
		void set_material(u32 mesh_i, StringId32 slot, StringId64 material_resource);

		void update_draw_bindings(u32 mesh_i);

		/// Returns the additional binding chain starting at binding_i to the free list.
		void free_materials(u32 binding_i);

		/// Returns the slot's material, or NULL if the instance has no matching binding.
		Material *material(u32 mesh_i, StringId32 slot);

		///
		void destroy(MeshId mesh);

		///
		bool has(UnitId unit);

		///
		void set_geometry(u32 mesh_i, const MeshResource *mr, StringId32 geometry);

		///
		MeshId mesh(UnitId unit);

		///
		void destroy();

		///
		void swap(u32 inst_a, u32 inst_b);

		///
		MeshId alloc_id(u32 index);

		///
		u32 index(MeshId mesh);

		///
		void set_instance_data(u32 ii, SceneGraph &scene_graph, u32 index_offset = 0, u32 num_indices = UINT32_MAX);

		///
		void draw_shadow_casters(u8 view, SceneGraph &scene_graph, u32 stencil = BGFX_STENCIL_NONE);

		///
	};

	/// List of meshes to be rendered.
	struct SpriteManager
	{
		struct SpriteInstanceData
		{
			u32 size;
			u32 capacity;
			void *buffer;

			UnitId *unit;
			const SpriteResource **resource;
			Material **material;
			u32 *frame;
			Matrix4x4 *world;
			OBB *obb;
			Sphere *sphere;
			u32 *flags;
			u32 *prev_flags;
			u32 *layer;
			u32 *depth;
#if CROWN_CAN_RELOAD
			const MaterialResource **material_resource;
#endif
		};

		Allocator *_allocator;
		RenderWorld *_render_world;
		HashMap<UnitId, u32> _map;
		SpriteInstanceData _data;
		bool _dirty;

		///
		SpriteManager(Allocator &a, RenderWorld *rw)
			: _allocator(&a)
			, _render_world(rw)
			, _map(a)
			, _dirty(true)
		{
			memset(&_data, 0, sizeof(_data));
		}

		///
		void create_instances(const void *components_data
			, u32 num
			, const UnitId *unit_lookup
			, const u32 *unit_index
			);

		///
		void destroy(SpriteId sprite);

		///
		bool has(UnitId unit);

		///
		SpriteId sprite(UnitId unit);

		///
		void allocate(u32 num);

		///
		void grow();

		///
		void destroy();

		///
		void swap(u32 inst_a, u32 inst_b);

		///
		void set_instance_data(f32 **vdata, u16 **idata, bgfx::TransientVertexBuffer &tvb, bgfx::TransientIndexBuffer &tib, u32 sprite_id, u32 slot);

		///
		SpriteId make_instance(u32 i)
		{
			SpriteId inst = { i }; return inst;
		}
	};

	struct LodGroupManager
	{
		struct LodGroupInstanceData
		{
			u32 size;
			u32 capacity;
			void *buffer;

			UnitId *unit;
			u32 *first_entry;
			u32 *level_count;
			s32 *level;
			u32 *fade_mode;
			Matrix4x4 *world;
			OBB *obb;
			Sphere *sphere;
			u32 *current_level;
			u32 *previous_level;
			MeshId *previous_mesh;
			f32 *fade_time;
			MeshId *selected_mesh;
			u32 *flags;
		};

		Allocator *_allocator;
		RenderWorld *_render_world;
		LodGroupInstanceData _data;
		Array<LodGroupEntry> _entries;
		u32 _free_list;
		HashMap<UnitId, u32> _map;
		bool _dirty;

		///
		LodGroupManager(Allocator &a, RenderWorld *rw)
			: _allocator(&a)
			, _render_world(rw)
			, _entries(a)
			, _free_list(UINT32_MAX)
			, _map(a)
			, _dirty(false)
		{
			memset(&_data, 0, sizeof(_data));
		}

		///
		void allocate(u32 num);

		///
		void grow();

		///
		void create_instances(const void *components_data
			, u32 num
			, const UnitId *unit_lookup
			, const u32 *unit_index
			);

		///
		void update_bounds(u32 lod_group);

		///
		void detach_mesh(MeshId mesh);

		///
		void destroy(LodGroupId lod_group);

		///
		bool has(UnitId unit);

		///
		LodGroupId lod_group(UnitId unit);

		///
		void select_level(u32 lod_group, const Matrix4x4 &view_proj, f32 dt);

		///
		void destroy();

		///
		u32 alloc_entry();

		///
		void free_entry_chain(u32 entry);

		///
		LodGroupId make_instance(u32 i)
		{
			LodGroupId inst = { i }; return inst;
		}
	};

	struct LightManager
	{
		// This data is fed to the shader as-is.
		// Keep it in sync with "core/shaders/lighting.shader"!
		struct ShaderData
		{                             // Offset (Vec4 units)
			Vector3 color;            // 0
			f32 intensity;            //
			Vector3 position;         // 1
			f32 range;                //
			Vector3 direction;        // 2
			f32 spot_angle;           //
			f32 cast_shadows;         // 3.x
			f32 has_cookie;           // 3.y
			f32 shadow_bias;          // 3.z
			f32 shadow_bias_normal;   // 3.w   Shadow normal-offset bias in texels.
			Matrix4x4 mvp[4];         // 4-19  Model-View-Proj-Crop. Sun uses mvp[0..1] for cascade split planes.
			Vector2 atlas_offset;     // 20.xy Shadow tile origin in the atlas.
			f32 map_size;             // 20.z  Tile size in shadow map atlas. Sign encodes omni atlas Y direction.
			f32 shadow_texel_scale;   // 20.w  World units per texel per unit perspective depth.
			Vector4 cookie_transform; // 21    Scale, local X/Y offsets and reciprocal scale.
			Vector4 cookie_up;        // 22    World-space light up.xyz and render-target originBottomLeft in w.
			Vector4 cookie_rect;      // 23    Texel centers of normalized light's cookie tile (min_u, min_v, max_u, max_v) .
		};

		struct LightInstanceData
		{
			u32 size;
			u32 capacity;
			void *buffer;

			UnitId *unit;
			u32 *flag;            // RenderableFlags::Enum
			u32 *prev_flags;
			u32 *type;            // LightType::Enum
			Matrix4x4 *world;
			ShaderData *shader;
			ProjectionTexture *cookie_data;
#if CROWN_CAN_RELOAD
			const TextureResource **cookie_resource;
#endif
		};

		Allocator *_allocator;
		RenderWorld *_render_world;
		HashMap<UnitId, u32> _map;
		LightInstanceData _data;
		bool _dirty;
		Array<u32> _directional_lights; // Indices to directional lights sorted by intensity.
		Array<u32> _local_lights_omni;  // Indices to spot lights that will be rendered this frame.
		Array<u32> _local_lights_spot;  // Indices to omni lights that will be rendered this frame.
		Array<f32> _sort_keys;

		///
		explicit LightManager(Allocator &a, RenderWorld *rw)
			: _allocator(&a)
			, _render_world(rw)
			, _map(a)
			, _dirty(true)
			, _directional_lights(a)
			, _local_lights_omni(a)
			, _local_lights_spot(a)
			, _sort_keys(a)
		{
			memset(&_data, 0, sizeof(_data));
		}

		///
		void create_instances(const void *components_data
			, u32 num
			, const UnitId *unit_lookup
			, const u32 *unit_index
			);

		///
		void destroy(LightId light);

		///
		bool has(UnitId unit);

		///
		LightId light(UnitId unit);

		///
		void debug_draw(u32 start_index, u32 num, DebugLine &dl, bool draw_bounds);

		///
		void allocate(u32 num);

		///
		void grow();

		///
		void destroy();

		///
		LightId make_instance(u32 i)
		{
			LightId inst = { i }; return inst;
		}
	};

	struct DecalManager
	{
		struct DecalInstanceData
		{
			u32 size;
			u32 capacity;
			void *buffer;

			UnitId *unit;
			u32 *flags;
			u32 *prev_flags;
			Matrix4x4 *world;
			ProjectionTexture *texture_data;
			Vector3 *color;
			f32 *opacity;
			u32 *sort_order;
			u32 *cull_mask;
#if CROWN_CAN_RELOAD
			const TextureResource **texture_resource;
#endif
		};

		Allocator *_allocator;
		RenderWorld *_render_world;
		HashMap<UnitId, u32> _map;
		DecalInstanceData _data;
		bool _dirty;
		Array<DecalSortKey> _sort_keys;

		///
		explicit DecalManager(Allocator &a, RenderWorld *rw)
			: _allocator(&a)
			, _render_world(rw)
			, _map(a)
			, _dirty(true)
			, _sort_keys(a)
		{
			memset(&_data, 0, sizeof(_data));
		}

		///
		void create_instances(const void *components_data
			, u32 num
			, const UnitId *unit_lookup
			, const u32 *unit_index
			);

		///
		void destroy(DecalId decal);

		///
		bool has(UnitId unit);

		///
		DecalId decal(UnitId unit);

		///
		void allocate(u32 num);

		///
		void grow();

		///
		void destroy();

		///
		DecalId make_instance(u32 i)
		{
			DecalId inst = { i }; return inst;
		}
	};

	u32 _marker;
	ResourceManager *_resource_manager;
	ShaderManager *_shader_manager;
	MaterialManager *_material_manager;
	UnitManager *_unit_manager;
	Pipeline *_pipeline;
	SceneGraph *_scene_graph;
	f64 _time_origin;

	bool _debug_drawing;
	MeshManager _mesh_manager;
	SpriteManager _sprite_manager;
	LodGroupManager _lod_group_manager;
	LightManager _light_manager;
	DecalManager _decal_manager;

	CullingSet _cullable_objects;
	CullingSet _cullable_shadow_casters;
	CullingSet _cullable_lights;

	UnitDestroyCallback _unit_destroy_callback;

	// Fog.
	UnitId _fog_unit;
	FogId _fog;
	FogDesc _fog_desc;

	// Global lighting.
	UnitId _global_lighting_unit;
	GlobalLightingDesc _global_lighting_desc;

	// Bloom.
	UnitId _bloom_unit;
	BloomDesc _bloom_desc;

	// Color grading.
	UnitId _color_grading_unit;
	ColorGradingDesc _color_grading_desc;

	// Tonemap.
	UnitId _tonemap_unit;
	TonemapDesc _tonemap_desc;

	// Vignette.
	UnitId _vignette_unit;
	VignetteDesc _vignette_desc;
};

} // namespace crown
