/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "core/containers/types.h"
#include "device/types.h"
#include "resource/material_resource.h"
#include "resource/render_config_resource.h"
#include "resource/shader_resource.h"
#include "world/types.h"
#include <bgfx/bgfx.h>
#include <bgfx/platform.h>

struct stbrp_context;
struct stbrp_node;

#define LIGHT_SIZE 24     // Size of a light in vec4 units.
#define MAX_NUM_LIGHTS 32 // Maximum number of lights per frame.
#define MAX_NUM_SPRITE_LAYERS 8
#define MAX_NUM_CASCADES 4
#define LIGHTS_DATA_SLOT 12
#define BONES_DATA_SLOT 14
#define CASCADED_SHADOW_MAP_SLOT MATERIAL_MAX_TEXTURE_SLOTS
#define LOCAL_LIGHTS_SHADOW_MAP_SLOT 11
#define LOCAL_LIGHTS_MAX_SHADOW_CASTERS 16 // Maximum number of local shadow-casting lights per frame.
CE_STATIC_ASSERT(LOCAL_LIGHTS_MAX_SHADOW_CASTERS <= MAX_NUM_LIGHTS);
#define LOCAL_LIGHTS_SM_MAX_VIEWS (LOCAL_LIGHTS_MAX_SHADOW_CASTERS * 4) // Worst case all omni casters.
#define DECAL_SIZE 5 // Size of a decal in vec4 units.
#define MAX_NUM_DECALS 32
CE_STATIC_ASSERT(MAX_NUM_DECALS * DECAL_SIZE <= MAX_NUM_LIGHTS * LIGHT_SIZE);
CE_STATIC_ASSERT(MAX_NUM_DECALS % 4 == 0);
#define MAX_NUM_PROJECTIONS (MAX_NUM_LIGHTS + MAX_NUM_DECALS)
#define PROJECTION_ATLAS_SLOT 13
#define BLOOM_MIPS 6

struct View
{
	enum Enum
	{
		CASCADE_CLEAR,
		CASCADE_0,
		CASCADE_LAST          = CASCADE_0 + MAX_NUM_CASCADES,
		SM_LOCAL_CLEAR        = CASCADE_LAST,
		SM_LOCAL_0,
		SM_LOCAL_LAST         = SM_LOCAL_0 + LOCAL_LIGHTS_SM_MAX_VIEWS,
		PROJECTION_ATLAS_0    = SM_LOCAL_LAST,
		PROJECTION_ATLAS_LAST = PROJECTION_ATLAS_0 + MAX_NUM_PROJECTIONS,
		MESH                  = PROJECTION_ATLAS_LAST,
		TRANSPARENT,
		BLOOM_COPY,
		BLOOM_DOWNSAMPLE_0,
		BLOOM_DOWNSAMPLE_LAST = BLOOM_DOWNSAMPLE_0 + BLOOM_MIPS - 1,
		BLOOM_UPSAMPLE_0,
		BLOOM_UPSAMPLE_LAST   = BLOOM_UPSAMPLE_0 + BLOOM_MIPS - 1,
		BLOOM_COMBINE,
		VIGNETTE,
		TONEMAP,

		SDR, // SDR rendering below.

		SPRITE_0              = SDR,
		SPRITE_LAST           = SPRITE_0 + MAX_NUM_SPRITE_LAYERS,
		WORLD_GUI             = SPRITE_LAST,
		SELECTION,
		OUTLINE,
		OUTLINE_BLIT,
		DEBUG,
		UPSCALE,
		SCREEN_GUI,
		GRAPH,
		BLIT,
		IMGUI,

		COUNT
	};
};

namespace crown
{
struct PipelineOutput
{
	enum Enum { WINDOW, OFFSCREEN };
};

struct ExportBuffer
{
	enum State { FREE, LEASED, RETIRED };
	bgfx::TextureHandle texture;
	bgfx::ExternalTextureInfo info;
	u32 generation;
	u32 id;
	State state;
};

/// Cached per light and decal so rendering never has to follow a resource pointer.
struct ProjectionTexture
{
	bgfx::TextureHandle handle;
	u16 width;
	u16 height;
	u64 generation;
};

/// Persistent texture tiles shared by light cookies and decals.
struct ProjectionAtlas
{
	struct Entry
	{
		u64 generation;
		u16 x, y;
		u16 width, height;
	};

	struct Request
	{
		Entry tile;
		bgfx::TextureHandle texture;
		Vector4 rect;
		bool blit;
	};

	bgfx::UniformHandle _sampler;
	bgfx::TextureHandle _texture;
	bgfx::FrameBufferHandle _frame_buffer;
	stbrp_context *_packer;
	stbrp_node *_nodes;
	Entry *_entries;
	Request _requests[MAX_NUM_PROJECTIONS];
	u32 _num_requests;
	u32 _num_resolved;
	u32 _num_cached;
	u32 _num_packed;
	bool _repack_next_frame;
	u16 _width;
	u16 _height;

	///
	void create(RenderSettings &settings);

	///
	void destroy();

	/// Request textures in descending priority. Repeated requests share a tile.
	u32 request(const ProjectionTexture &texture);

	/// Finish packing before any shader reads this frame's texture coordinates.
	void resolve(Pipeline &pipeline);

	/// Normalized texel-center bounds, or zero if the projection is unavailable.
	Vector4 rect(u32 request) const;
};

/// Render pipeline.
///
/// @ingroup Device
struct Pipeline
{
	ShaderManager *_shader_manager;
	RenderSettings _render_settings;
	PipelineOutput::Enum _output;
	const char *_export_path;
	Array<ExportBuffer *> _export_buffers;
	ExportBuffer *_pending_export;
	u32 _export_generation;
	u32 _next_export_id;
	bool _export_error_sent;
	bool _export_waiting_for_buffer;
	bgfx::TextureHandle _screenshot_texture;

	// Main output color/depth handles.
	bgfx::FrameBufferHandle _color_sdr;
	bgfx::FrameBufferHandle _scene_sdr;
	u16 _render_width;
	u16 _render_height;
	bgfx::TextureHandle _color_textures[2];
	bgfx::TextureHandle _depth_texture;
	bgfx::FrameBufferHandle _colors[2];
	f64 _elapsed_time;
	bgfx::UniformHandle _time_data;
	bgfx::UniformHandle _color_map;
	bgfx::UniformHandle _depth_map;

	// Selection/outline handles.
	bgfx::TextureHandle _selection_texture;
	bgfx::TextureHandle _selection_depth_texture;
	bgfx::FrameBufferHandle _selection_frame_buffer;
	bgfx::UniformHandle _selection_map;
	bgfx::UniformHandle _selection_depth_map;
	bgfx::TextureHandle _outline_color_texture;
	bgfx::FrameBufferHandle _outline_frame_buffer;
	bgfx::UniformHandle _outline_color_map;
	bgfx::UniformHandle _outline_color;
	bgfx::UniformHandle _unit_id;
	bgfx::UniformHandle _outline_msaa_samples;

	// Cascaded shadow mapping.
	bgfx::TextureHandle _sun_shadow_map_texture;
	bgfx::FrameBufferHandle _sun_shadow_map_frame_buffer;
	bgfx::UniformHandle _u_cascaded_shadow_map;
	bgfx::UniformHandle _u_cascaded_lights;
	bgfx::UniformHandle _u_cascade_shadow_texel_size;
	bgfx::UniformHandle _u_shadow_map_params;
	bgfx::TextureHandle _local_lights_shadow_map_texture;
	bgfx::FrameBufferHandle _local_lights_shadow_map_frame_buffer;
	bgfx::UniformHandle _u_local_lights_shadow_map;
	bgfx::UniformHandle _u_local_lights_params;

	// Lighting.
	struct LightingData
	{
		Vector4 lights[MAX_NUM_LIGHTS * LIGHT_SIZE];
		Vector4 decals[MAX_NUM_DECALS * DECAL_SIZE];
		u32 num_light_vectors;
		u32 num_decal_vectors;
	};

	bgfx::UniformHandle _lights_num;
	bgfx::UniformHandle _decal_indices;
	bgfx::UniformHandle _lights_data;
	bgfx::UniformHandle _ambient_color;
	bgfx::TextureHandle _lights_data_texture;
	LightingData _lights_data_buffer[2]; // Keep bgfx::makeRef data alive for two frames.
	LightingData *_lights_cpu;
	LightingData *_lights_gpu;
	bgfx::UniformHandle _fog_data;
	bgfx::UniformHandle _lighting_params;

	// Skinning.
	bgfx::UniformHandle _bones_data_sampler;
	bgfx::UniformHandle _bones_data_size;
	bgfx::TextureHandle _bones_texture;
	u32 _bones_texture_height;
	u32 _bones_row;
	Array<Matrix4x4> _bones_data[2]; // bgfx::makeRef needs the source to survive two bgfx::frame() calls.
	Array<Matrix4x4> *_bones_cpu;
	Array<Matrix4x4> *_bones_gpu;

	ProjectionAtlas _projection_atlas;

	// Bloom.
	bgfx::FrameBufferHandle _bloom_frame_buffers[BLOOM_MIPS];
	bgfx::UniformHandle _bloom_map;
	bgfx::UniformHandle _map_pixel_size;
	bgfx::UniformHandle _bloom_params;
	BloomDesc _bloom;

	// Color grading and tonemap.
	bgfx::UniformHandle _color_grading_desc_uniform;
	ColorGradingDesc _color_grading_desc;
	bgfx::UniformHandle _tonemap_type;
	TonemapDesc _tonemap;

	// Vignette
	bgfx::UniformHandle _vignette_desc_uniform;
	VignetteDesc _vignette;

	// Default shaders.
	ShaderData _blit_shader;
	ShaderData _blit_blend_shader;
	ShaderData _gui_shader;
	ShaderData _gui_3d_shader;
	ShaderData _debug_line_depth_enabled_shader;
	ShaderData _debug_line_shader;
	ShaderData _outline_shader;
	ShaderData _outline_msaa_shader;
	ShaderData _selection_shader;
	ShaderData _selection_skinning_shader;
	ShaderData _shadow_shader;
	ShaderData _shadow_skinning_shader;
	ShaderData _skydome_shader;
	ShaderData _bloom_downsample_shader;
	ShaderData _bloom_upsample_shader;
	ShaderData _bloom_combine_shader;
	ShaderData _tonemap_shader;
	ShaderData _vignette_shader;
	ShaderData _bloom_copy_shader;

	///
	Pipeline(ShaderManager &sm);

	///
	bool selection_enabled() const;

	///
	void create(u16 width
		, u16 height
		, const RenderSettings &render_settings
		, const char *export_path
		, PipelineOutput::Enum output
		);

	///
	void destroy();
	void retire_exports();
	void destroy_exports();

	///
	void reset(u16 width, u16 height);

	/// Queues a copy of the SDR output and returns its readback completion frame.
	bool readback(u32 &ready_frame, void *data, u16 width, u16 height);

	///
	bool export_pending() const;
	void finish_export();
	bool release_export_buffer(u32 generation, u32 id);

	///
	void render(u16 width, u16 height, const Matrix4x4 &view, const Matrix4x4 &proj);

	///
	void begin_frame();
	void end_frame();

	/// Adds @a num Vector4s to the shared lights data buffer.
	void add_lights_data(const Vector4 *data, u32 num);

	/// Adds a palette to the shared bone atlas.
	void add_bones_data(u32 &row, const Matrix4x4 *bones, u32 num_bones);

	/// Binds a previously added palette.
	void bind_bones_data(u32 row);

	void create_sun_shadow_map();
	void create_local_lights_shadow_map();

	///
	void draw_local_lights_stencil(u16 tile_size, u16 tile_cols);

	///
	void reload_shaders(const ShaderResource *old_resource, const ShaderResource *new_resource);

	///
	void set_local_lights_params_uniform();

	///
	void set_global_lighting_params(GlobalLightingDesc *global_lighting);

	/// Set the elapsed game time for the current world.
	void set_time_uniform(f64 time_origin) const;
};

} // namespace crown
