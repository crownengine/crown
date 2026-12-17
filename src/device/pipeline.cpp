/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "core/containers/array.inl"
#include "core/math/color4.inl"
#include "core/math/matrix4x4.inl"
#include "core/memory/allocator.h"
#include "core/memory/globals.h"
#include "core/memory/memory.inl"
#include "core/profiler.inl"
#include "core/strings/string_id.inl"
#include "core/types.h"
#include "device/export_transport.h"
#include "device/log.h"
#include "device/pipeline.h"
#include "world/shader_manager.h"
#include <bgfx/platform.h>
#include <bx/math.h>
#define STB_RECT_PACK_IMPLEMENTATION
#include <stb_rect_pack.h>
#include <stdint.h>
#if CROWN_PLATFORM_LINUX
#include <unistd.h>
#endif

LOG_SYSTEM(PIPELINE, "pipeline")

namespace crown
{
// GSK's GPU renderer may keep four frames in flight. Keep one additional
// buffer available to the producer so GTK can submit the frame that retires
// the oldest texture lease.
static const u32 EXPORT_BUFFER_COUNT = 5;

/*
 * Copyright 2011-2017 Branimir Karadzic. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx#license-bsd-2-clause
 */
struct PosTexCoord0Vertex
{
	float m_x;
	float m_y;
	float m_z;
	float m_u;
	float m_v;

	static void init()
	{
		ms_layout.begin();
		ms_layout.add(bgfx::Attrib::Position,  3, bgfx::AttribType::Float);
		ms_layout.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float);
		ms_layout.end();
	}

	static bgfx::VertexLayout ms_layout;
};

bgfx::VertexLayout PosTexCoord0Vertex::ms_layout;

/*
 * Copyright 2011-2017 Branimir Karadzic. All rights reserved.
 * License: https://github.com/bkaradzic/bgfx#license-bsd-2-clause
 */
static bool screenSpaceQuad(float _textureWidth, float _textureHeight, float _texelHalf, bool _originBottomLeft, float _width = 1.0f, float _height = 1.0f)
{
	if (3 == bgfx::getAvailTransientVertexBuffer(3, PosTexCoord0Vertex::ms_layout)) {
		bgfx::TransientVertexBuffer tvb;
		bgfx::allocTransientVertexBuffer(&tvb, 3, PosTexCoord0Vertex::ms_layout);
		PosTexCoord0Vertex *vertex = (PosTexCoord0Vertex *)tvb.data;

		const float minx = -_width;
		const float maxx =  _width;
		const float miny =  _height;
		const float maxy = -_height;

		const float texelHalfW = _texelHalf/_textureWidth;
		const float texelHalfH = _texelHalf/_textureHeight;
		const float minu = -1.0f + texelHalfW;
		const float maxu =  1.0f + texelHalfH;

		const float zz = 0.0f;

		float minv = texelHalfH;
		float maxv = 2.0f + texelHalfH;

		if (_originBottomLeft) {
			float temp = minv;
			minv = maxv;
			maxv = temp;

			minv -= 1.0f;
			maxv -= 1.0f;
		}

		vertex[0].m_x = maxx;
		vertex[0].m_y = maxy;
		vertex[0].m_z = zz;
		vertex[0].m_u = maxu;
		vertex[0].m_v = maxv;

		vertex[1].m_x = maxx;
		vertex[1].m_y = miny;
		vertex[1].m_z = zz;
		vertex[1].m_u = maxu;
		vertex[1].m_v = minv;

		vertex[2].m_x = minx;
		vertex[2].m_y = miny;
		vertex[2].m_z = zz;
		vertex[2].m_u = minu;
		vertex[2].m_v = minv;

		bgfx::setVertexBuffer(0, &tvb);
		return true;
	}

	return false;
}

struct PosVertex
{
	float x;
	float y;
	float z;

	static void init()
	{
		pos_layout.begin();
		pos_layout.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float);
		pos_layout.end();
	}

	static bgfx::VertexLayout pos_layout;
};

bgfx::VertexLayout PosVertex::pos_layout;

static void lookup_default_shaders(Pipeline &pl)
{
	pl._blit_shader = pl._shader_manager->shader(STRING_ID_32("blit", UINT32_C(0x045f02bb)));
	pl._gui_shader = pl._shader_manager->shader(STRING_ID_32("gui", UINT32_C(0x66dbf9a2)));
	pl._gui_3d_shader = pl._shader_manager->shader(STRING_ID_32("gui+DEPTH_ENABLED", UINT32_C(0xd594a1a5)));
	pl._debug_line_depth_enabled_shader = pl._shader_manager->shader(STRING_ID_32("debug_line+DEPTH_ENABLED", UINT32_C(0x8819e848)));
	pl._debug_line_shader = pl._shader_manager->shader(STRING_ID_32("debug_line", UINT32_C(0xbc06e973)));
	pl._outline_shader = pl._shader_manager->shader(STRING_ID_32("outline", UINT32_C(0xb6b58d80)));
	pl._outline_msaa_shader = pl._shader_manager->shader(STRING_ID_32("outline+MSAA_DEPTH", UINT32_C(0xeb4b24a0)));
	pl._selection_shader = pl._shader_manager->shader(STRING_ID_32("selection", UINT32_C(0x17c0bc11)));
	pl._selection_skinning_shader = pl._shader_manager->shader(STRING_ID_32("selection+SKINNING", UINT32_C(0x69b27030)));
	pl._blit_blend_shader = pl._shader_manager->shader(STRING_ID_32("blit+BLEND_ENABLED", UINT32_C(0xb4fe5db5)));
	pl._shadow_shader = pl._shader_manager->shader(STRING_ID_32("shadow", UINT32_C(0xaceb94a8)));
	pl._shadow_skinning_shader = pl._shader_manager->shader(STRING_ID_32("shadow+SKINNING", UINT32_C(0x34005875)));
	pl._skydome_shader = pl._shader_manager->shader(STRING_ID_32("skydome", UINT32_C(0x524dca1c)));
	pl._bloom_downsample_shader = pl._shader_manager->shader(STRING_ID_32("bloom_downsample", UINT32_C(0x2399e6ad)));
	pl._bloom_upsample_shader = pl._shader_manager->shader(STRING_ID_32("bloom_upsample", UINT32_C(0x26773c9c)));
	pl._bloom_combine_shader = pl._shader_manager->shader(STRING_ID_32("bloom_combine", UINT32_C(0x4413efa4)));
	pl._tonemap_shader = pl._shader_manager->shader(STRING_ID_32("tonemap", UINT32_C(0x7089b06b)));
	pl._vignette_shader = pl._shader_manager->shader(STRING_ID_32("vignette", UINT32_C(0xb77c3567)));
	pl._bloom_copy_shader = pl._shader_manager->shader(STRING_ID_32("bloom_copy", UINT32_C(0x439d45d5)));
}

Pipeline::Pipeline(ShaderManager &sm)
	: _shader_manager(&sm)
	, _output(PipelineOutput::WINDOW)
	, _export_path(NULL)
	, _export_buffers(default_allocator())
	, _pending_export(NULL)
	, _export_generation(0)
	, _next_export_id(0)
	, _export_error_sent(false)
	, _export_waiting_for_buffer(false)
	, _screenshot_texture(BGFX_INVALID_HANDLE)
	, _color_sdr(BGFX_INVALID_HANDLE)
	, _scene_sdr(BGFX_INVALID_HANDLE)
	, _render_width(0)
	, _render_height(0)
	, _depth_texture(BGFX_INVALID_HANDLE)
	, _elapsed_time(0.0)
	, _time_data(BGFX_INVALID_HANDLE)
	, _color_map(BGFX_INVALID_HANDLE)
	, _depth_map(BGFX_INVALID_HANDLE)
	, _selection_texture(BGFX_INVALID_HANDLE)
	, _selection_depth_texture(BGFX_INVALID_HANDLE)
	, _selection_frame_buffer(BGFX_INVALID_HANDLE)
	, _selection_map(BGFX_INVALID_HANDLE)
	, _selection_depth_map(BGFX_INVALID_HANDLE)
	, _outline_color_texture(BGFX_INVALID_HANDLE)
	, _outline_frame_buffer(BGFX_INVALID_HANDLE)
	, _outline_color_map(BGFX_INVALID_HANDLE)
	, _outline_color(BGFX_INVALID_HANDLE)
	, _unit_id(BGFX_INVALID_HANDLE)
	, _outline_msaa_samples(BGFX_INVALID_HANDLE)
	, _sun_shadow_map_texture(BGFX_INVALID_HANDLE)
	, _sun_shadow_map_frame_buffer(BGFX_INVALID_HANDLE)
	, _local_lights_shadow_map_texture(BGFX_INVALID_HANDLE)
	, _local_lights_shadow_map_frame_buffer(BGFX_INVALID_HANDLE)
	, _lights_data_buffer()
	, _lights_cpu(&_lights_data_buffer[0])
	, _lights_gpu(&_lights_data_buffer[1])
	, _bones_data_sampler(BGFX_INVALID_HANDLE)
	, _bones_data_size(BGFX_INVALID_HANDLE)
	, _bones_texture(BGFX_INVALID_HANDLE)
	, _bones_texture_height(0)
	, _bones_row(0)
	, _bones_data {Array<Matrix4x4>(default_allocator()), Array<Matrix4x4>(default_allocator())}
	, _bones_cpu(&_bones_data[0])
	, _bones_gpu(&_bones_data[1])
	, _projection_atlas()
	, _bloom_map(BGFX_INVALID_HANDLE)
	, _map_pixel_size(BGFX_INVALID_HANDLE)
	, _bloom_params(BGFX_INVALID_HANDLE)
	, _color_grading_desc_uniform(BGFX_INVALID_HANDLE)
	, _tonemap_type(BGFX_INVALID_HANDLE)
	, _vignette_desc_uniform(BGFX_INVALID_HANDLE)
	, _vignette()
{
	for (u32 i = 0; i < countof(_color_textures); ++i)
		_color_textures[i] = BGFX_INVALID_HANDLE;

	for (u32 i = 0; i < countof(_colors); ++i)
		_colors[i] = BGFX_INVALID_HANDLE;

	// Bloom.
	for (u32 i = 0; i < countof(_bloom_frame_buffers); ++i)
		_bloom_frame_buffers[i] = BGFX_INVALID_HANDLE;

	lookup_default_shaders(*this);
}

bool Pipeline::selection_enabled() const
{
	return (CROWN_PLATFORM_LINUX || CROWN_PLATFORM_WINDOWS)
		&& (_render_settings.flags & RenderSettingsFlags::SELECTION) != 0
		;
}

void Pipeline::create(u16 width
	, u16 height
	, const RenderSettings &render_settings
	, const char *export_path
	, PipelineOutput::Enum output
	)
{
	_render_settings = render_settings;
	_output = output;
	_export_path = export_path;

	_time_data = bgfx::createUniform("_time_data", bgfx::UniformType::Vec4);
	_color_map = bgfx::createUniform("s_color_map", bgfx::UniformType::Sampler);

	if (selection_enabled()) {
		_depth_map = bgfx::createUniform("s_depth_map", bgfx::UniformType::Sampler);
		_selection_map = bgfx::createUniform("s_selection_map", bgfx::UniformType::Sampler);
		_selection_depth_map = bgfx::createUniform("s_selection_depth_map", bgfx::UniformType::Sampler);
		_outline_color_map = bgfx::createUniform("s_color_map", bgfx::UniformType::Sampler);
		_outline_color = bgfx::createUniform("u_outline_color", bgfx::UniformType::Vec4);
		_unit_id = bgfx::createUniform("u_unit_id", bgfx::UniformType::Vec4);
		_outline_msaa_samples = bgfx::createUniform("u_outline_msaa_samples", bgfx::UniformType::Vec4);
	}

	_u_cascaded_shadow_map = bgfx::createUniform("u_cascaded_shadow_map", bgfx::UniformType::Sampler);
	_u_cascaded_lights = bgfx::createUniform("u_cascaded_lights", bgfx::UniformType::Mat4, MAX_NUM_CASCADES);
	_u_cascade_shadow_texel_size = bgfx::createUniform("u_cascade_shadow_texel_size", bgfx::UniformType::Vec4);
	_u_shadow_map_params = bgfx::createUniform("u_shadow_map_params", bgfx::UniformType::Vec4, 2);

	_sun_shadow_map_texture = bgfx::createTexture2D(1
		, 1
		, false
		, 1
		, bgfx::TextureFormat::D32F
		, BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL
		);
	_local_lights_shadow_map_texture = bgfx::createTexture2D(1
		, 1
		, false
		, 1
		, bgfx::TextureFormat::D24S8
		, BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL
		);

	_u_local_lights_shadow_map = bgfx::createUniform("u_local_lights_shadow_map", bgfx::UniformType::Sampler);
	_u_local_lights_params = bgfx::createUniform("u_local_lights_params", bgfx::UniformType::Vec4);

	_lights_num = bgfx::createUniform("u_lights_num", bgfx::UniformType::Vec4, 1);
	_decal_indices = bgfx::createUniform("u_decal_indices", bgfx::UniformType::Vec4, MAX_NUM_DECALS/4);
	_lights_data = bgfx::createUniform("u_lights_data", bgfx::UniformType::Sampler);
	_ambient_color = bgfx::createUniform("u_ambient_color", bgfx::UniformType::Vec4);
	_lights_data_texture = bgfx::createTexture2D(MAX_NUM_LIGHTS * LIGHT_SIZE
		, 2
		, false
		, 1
		, bgfx::TextureFormat::RGBA32F
		, BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT
		);

	_fog_data = bgfx::createUniform("u_fog_data", bgfx::UniformType::Vec4, 3);
	_lighting_params = bgfx::createUniform("u_lighting_params", bgfx::UniformType::Vec4);
	// Skinning.
	_bones_data_sampler = bgfx::createUniform("u_bones_data", bgfx::UniformType::Sampler);
	_bones_data_size = bgfx::createUniform("u_bones_data_size", bgfx::UniformType::Vec4);
	_bones_texture_height = min(u32(16384), u32(bgfx::getCaps()->limits.maxTextureSize));
	CE_ASSERT(bgfx::getCaps()->limits.maxTextureSize >= 64, "Bone texture requires a minimum width of 64 texels");

	_projection_atlas.create(_render_settings);

	_bloom_map = bgfx::createUniform("s_bloom_map", bgfx::UniformType::Sampler);
	_map_pixel_size = bgfx::createUniform("u_map_pixel_size", bgfx::UniformType::Vec4);
	_bloom_params = bgfx::createUniform("u_bloom_params", bgfx::UniformType::Vec4);

	_color_grading_desc_uniform = bgfx::createUniform("u_color_grading_desc", bgfx::UniformType::Vec4, 2);
	_tonemap_type = bgfx::createUniform("u_tonemap_type", bgfx::UniformType::Vec4);
	_vignette_desc_uniform = bgfx::createUniform("u_vignette_desc", bgfx::UniformType::Vec4, 2);

	PosTexCoord0Vertex::init();
	PosVertex::init();

	reset(width, height);
}

void Pipeline::destroy()
{
	if (bgfx::isValid(_screenshot_texture))
		bgfx::destroy(_screenshot_texture);
	_screenshot_texture = BGFX_INVALID_HANDLE;

	retire_exports();
	_pending_export = NULL;

	// Unbind all views that may still point to our framebuffers.
	for (u32 id = 0; id < View::COUNT; ++id)
		bgfx::setViewFrameBuffer(id, BGFX_INVALID_HANDLE);

	if (bgfx::isValid(_bones_texture))
		bgfx::destroy(_bones_texture);
	_bones_texture = BGFX_INVALID_HANDLE;
	bgfx::destroy(_bones_data_size);
	_bones_data_size = BGFX_INVALID_HANDLE;
	bgfx::destroy(_bones_data_sampler);
	_bones_data_sampler = BGFX_INVALID_HANDLE;

	bgfx::destroy(_lighting_params);
	_lighting_params = BGFX_INVALID_HANDLE;
	bgfx::destroy(_fog_data);
	_fog_data = BGFX_INVALID_HANDLE;
	bgfx::destroy(_lights_data_texture);
	_lights_data_texture = BGFX_INVALID_HANDLE;
	bgfx::destroy(_lights_data);
	_lights_data = BGFX_INVALID_HANDLE;
	bgfx::destroy(_ambient_color);
	_ambient_color = BGFX_INVALID_HANDLE;
	bgfx::destroy(_decal_indices);
	_decal_indices = BGFX_INVALID_HANDLE;
	bgfx::destroy(_lights_num);
	_lights_num = BGFX_INVALID_HANDLE;

	_projection_atlas.destroy();

	// Destroy local-lights shadow map resources.
	bgfx::destroy(_u_local_lights_params);
	_u_local_lights_params = BGFX_INVALID_HANDLE;
	bgfx::destroy(_u_local_lights_shadow_map);
	_u_local_lights_shadow_map = BGFX_INVALID_HANDLE;
	if (bgfx::isValid(_local_lights_shadow_map_frame_buffer))
		bgfx::destroy(_local_lights_shadow_map_frame_buffer);
	_local_lights_shadow_map_frame_buffer = BGFX_INVALID_HANDLE;
	bgfx::destroy(_local_lights_shadow_map_texture);
	_local_lights_shadow_map_texture = BGFX_INVALID_HANDLE;

	// Destroy cascaded shadow map resources.
	bgfx::destroy(_u_cascaded_lights);
	_u_cascaded_lights = BGFX_INVALID_HANDLE;
	bgfx::destroy(_u_cascade_shadow_texel_size);
	_u_cascade_shadow_texel_size = BGFX_INVALID_HANDLE;
	bgfx::destroy(_u_shadow_map_params);
	_u_shadow_map_params = BGFX_INVALID_HANDLE;
	bgfx::destroy(_u_cascaded_shadow_map);
	_u_cascaded_shadow_map = BGFX_INVALID_HANDLE;
	if (bgfx::isValid(_sun_shadow_map_frame_buffer))
		bgfx::destroy(_sun_shadow_map_frame_buffer);
	_sun_shadow_map_frame_buffer = BGFX_INVALID_HANDLE;
	bgfx::destroy(_sun_shadow_map_texture);
	_sun_shadow_map_texture = BGFX_INVALID_HANDLE;

	// Destroy vignette resources
	bgfx::destroy(_vignette_desc_uniform);
	_vignette_desc_uniform = BGFX_INVALID_HANDLE;

	// Destroy color-grading and tonemap resources.
	bgfx::destroy(_tonemap_type);
	_tonemap_type = BGFX_INVALID_HANDLE;
	bgfx::destroy(_color_grading_desc_uniform);
	_color_grading_desc_uniform = BGFX_INVALID_HANDLE;

	// Destroy bloom resources.
	bgfx::destroy(_bloom_params);
	_bloom_params = BGFX_INVALID_HANDLE;

	bgfx::destroy(_map_pixel_size);
	_map_pixel_size = BGFX_INVALID_HANDLE;

	bgfx::destroy(_bloom_map);
	_bloom_map = BGFX_INVALID_HANDLE;

	for (u32 i = 0; i < countof(_bloom_frame_buffers); ++i) {
		if (bgfx::isValid(_bloom_frame_buffers[i]))
			bgfx::destroy(_bloom_frame_buffers[i]);
		_bloom_frame_buffers[i] = BGFX_INVALID_HANDLE;
	}

	if (selection_enabled()) {
		bgfx::destroy(_unit_id);
		_unit_id = BGFX_INVALID_HANDLE;
		bgfx::destroy(_outline_msaa_samples);
		_outline_msaa_samples = BGFX_INVALID_HANDLE;
		bgfx::destroy(_outline_color);
		_outline_color = BGFX_INVALID_HANDLE;
		bgfx::destroy(_outline_color_map);
		_outline_color_map = BGFX_INVALID_HANDLE;

		bgfx::destroy(_outline_frame_buffer);
		_outline_frame_buffer = BGFX_INVALID_HANDLE;
		bgfx::destroy(_outline_color_texture);
		_outline_color_texture = BGFX_INVALID_HANDLE;

		bgfx::destroy(_selection_depth_map);
		_selection_depth_map = BGFX_INVALID_HANDLE;
		bgfx::destroy(_selection_map);
		_selection_map = BGFX_INVALID_HANDLE;

		bgfx::destroy(_depth_map);
		_depth_map = BGFX_INVALID_HANDLE;

		bgfx::destroy(_selection_frame_buffer);
		_selection_frame_buffer = BGFX_INVALID_HANDLE;
		bgfx::destroy(_selection_depth_texture);
		_selection_depth_texture = BGFX_INVALID_HANDLE;
		bgfx::destroy(_selection_texture);
		_selection_texture = BGFX_INVALID_HANDLE;
	}

	bgfx::destroy(_time_data);
	_time_data = BGFX_INVALID_HANDLE;
	bgfx::destroy(_color_map);
	_color_map = BGFX_INVALID_HANDLE;

	for (u32 i = 0; i < countof(_colors); ++i) {
		bgfx::destroy(_colors[i]);
		_colors[i] = BGFX_INVALID_HANDLE;
	}

	bgfx::destroy(_color_sdr);
	_color_sdr = BGFX_INVALID_HANDLE;
	if (bgfx::isValid(_scene_sdr))
		bgfx::destroy(_scene_sdr);
	_scene_sdr = BGFX_INVALID_HANDLE;

	bgfx::destroy(_depth_texture);
	_depth_texture = BGFX_INVALID_HANDLE; // Destroyed by bgfx.

	for (u32 i = 0; i < countof(_color_textures); ++i) {
		bgfx::destroy(_color_textures[i]);
		_color_textures[i] = BGFX_INVALID_HANDLE;
	}
}

void Pipeline::retire_exports()
{
	for (u32 i = 0; i < array::size(_export_buffers);) {
		ExportBuffer *buffer = _export_buffers[i];
		if (buffer->state == ExportBuffer::LEASED || buffer->state == ExportBuffer::RETIRED) {
			buffer->state = ExportBuffer::RETIRED;
			++i;
		} else {
			bgfx::destroy(buffer->texture);
			CE_DELETE(default_allocator(), buffer);
			_export_buffers[i] = array::back(_export_buffers);
			array::pop_back(_export_buffers);
		}
	}
}

void Pipeline::destroy_exports()
{
	for (u32 i = 0; i < array::size(_export_buffers); ++i) {
		ExportBuffer *buffer = _export_buffers[i];
		bgfx::destroy(buffer->texture);
		CE_DELETE(default_allocator(), buffer);
	}
	array::clear(_export_buffers);
}

void Pipeline::begin_frame()
{
	_projection_atlas._num_cached = _projection_atlas._num_requests;
	_projection_atlas._num_requests = 0;
	_projection_atlas._num_resolved = 0;
	_lights_cpu->num_light_vectors = 0;
	_lights_cpu->num_decal_vectors = 0;
	_bones_row = 0;
	array::clear(*_bones_cpu);
}

void Pipeline::end_frame()
{
	exchange(_lights_cpu, _lights_gpu);
	if (_lights_gpu->num_light_vectors != 0) {
		bgfx::updateTexture2D(_lights_data_texture
			, 0
			, 0
			, 0
			, 0
			, (u16)_lights_gpu->num_light_vectors
			, 1
			, bgfx::makeRef(_lights_gpu->lights, _lights_gpu->num_light_vectors * sizeof(Vector4))
			);
	}

	if (_lights_gpu->num_decal_vectors != 0) {
		bgfx::updateTexture2D(_lights_data_texture
			, 0
			, 0
			, 0
			, 1
			, (u16)_lights_gpu->num_decal_vectors
			, 1
			, bgfx::makeRef(_lights_gpu->decals, _lights_gpu->num_decal_vectors * sizeof(Vector4))
			);
	}

	if (_bones_row != 0) {
		exchange(_bones_cpu, _bones_gpu);
		bgfx::updateTexture2D(_bones_texture
			, 0
			, 0
			, 0
			, 0
			, 64
			, (u16)_bones_row
			, bgfx::makeRef(array::begin(*_bones_gpu), array::size(*_bones_gpu) * sizeof(Matrix4x4))
			);
	}
}

void Pipeline::add_lights_data(const Vector4 *data, u32 num)
{
	CE_ASSERT(num > 0, "Light data must not be empty");
	CE_ASSERT(num % LIGHT_SIZE == 0, "Light data must contain complete lights");
	const u32 offset = _lights_cpu->num_light_vectors;
	CE_ASSERT(offset + num <= countof(_lights_cpu->lights), "Lights data texture capacity exceeded");
	memcpy(_lights_cpu->lights + offset, data, num * sizeof(Vector4));
	_lights_cpu->num_light_vectors += num;
	for (u32 i = offset; i < offset + num; i += LIGHT_SIZE)
		_lights_cpu->lights[i] = to_linear(_lights_cpu->lights[i]);
}

void Pipeline::add_bones_data(u32 &row, const Matrix4x4 *bones, u32 num_bones)
{
	CE_ASSERT(num_bones > 0, "Skeleton must contain bones");
	const u32 num_rows = (num_bones + 15)/16; // Each row stores 16 matrices of four RGBA texels each.
	CE_ASSERT(_bones_row + num_rows <= _bones_texture_height, "Bone texture capacity exceeded");

	if (!bgfx::isValid(_bones_texture)) {
		_bones_texture = bgfx::createTexture2D(64
			, (u16)_bones_texture_height
			, false
			, 1
			, bgfx::TextureFormat::RGBA32F
			, BGFX_SAMPLER_MIN_POINT
			| BGFX_SAMPLER_MAG_POINT
			| BGFX_SAMPLER_MIP_POINT
			| BGFX_SAMPLER_U_CLAMP
			| BGFX_SAMPLER_V_CLAMP
			);
	}

	row = _bones_row;
	_bones_row += num_rows;
	const u32 num_matrices = _bones_row * 16;
	array::reserve(*_bones_cpu, num_matrices);
	array::resize(*_bones_cpu, num_matrices);
	memcpy(array::begin(*_bones_cpu) + row * 16, bones, num_bones * sizeof(bones[0]));
}

void Pipeline::bind_bones_data(u32 row)
{
	const Vector4 texture_size = { 1.0f / _bones_texture_height, f32(row), 0.0f, 0.0f };
	bgfx::setUniform(_bones_data_size, &texture_size);
	bgfx::setTexture(BONES_DATA_SLOT, _bones_data_sampler, _bones_texture);
}

void Pipeline::reset(u16 width, u16 height)
{
	const f32 scale = selection_enabled() ? 1.0f : _render_settings.render_scale;
	_render_width = max(u16(1), u16(width * scale));
	_render_height = max(u16(1), u16(height * scale));
	const bool scaled = _render_width != width || _render_height != height;

	if (bgfx::isValid(_screenshot_texture))
		bgfx::destroy(_screenshot_texture);
	_screenshot_texture = BGFX_INVALID_HANDLE;

	if (_export_path != NULL) {
		++_export_generation;
		_export_error_sent = false;
		_export_waiting_for_buffer = false;
		retire_exports();
		const u64 required_caps = BGFX_CAPS_TEXTURE_BLIT | BGFX_CAPS_TEXTURE_EXPORT;
		if ((bgfx::getCaps()->supported & required_caps) == required_caps) {
			for (u32 i = 0; i < EXPORT_BUFFER_COUNT; ++i) {
				ExportBuffer *buffer = CE_NEW(default_allocator(), ExportBuffer)();
				buffer->texture = bgfx::createTexture2D(width
					, height
					, false
					, 1
					, bgfx::TextureFormat::RGBA8
					, BGFX_TEXTURE_EXPORT | BGFX_TEXTURE_BLIT_DST
					);
				buffer->info = {};
				buffer->info.handle = (void *)(intptr_t)-1;
				buffer->generation = _export_generation;
				buffer->id = ++_next_export_id;
				buffer->state = ExportBuffer::FREE;
				array::push_back(_export_buffers, buffer);
			}
		} else {
			CrownExportPacket packet = {};
			packet.magic = CROWN_EXPORT_MAGIC;
			packet.version = CROWN_EXPORT_VERSION;
			packet.kind = CROWN_EXPORT_ERROR;
			packet.error = CROWN_EXPORT_UNSUPPORTED;
			export_send(_export_path, &packet, -1);
			_export_error_sent = true;
		}
	}
	u64 depth_texture_flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	u64 color_texture_flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if ((_render_settings.flags & RenderSettingsFlags::MSAA) != 0) {
		u64 msaa_flags = u64(1 + _render_settings.msaa_quality) << BGFX_TEXTURE_RT_MSAA_SHIFT;
		if (CROWN_PLATFORM_LINUX /* || CROWN_PLATFORM_WINDOWS */)
			depth_texture_flags |= msaa_flags | BGFX_TEXTURE_MSAA_SAMPLE;
		else
			depth_texture_flags |= msaa_flags | BGFX_TEXTURE_RT_WRITE_ONLY;
		color_texture_flags |= msaa_flags;
	} else {
		depth_texture_flags |= BGFX_TEXTURE_RT;
		color_texture_flags |= BGFX_TEXTURE_RT;
	}

	// Create main frame buffers.
	_depth_texture = bgfx::createTexture2D(_render_width
		, _render_height
		, false
		, 1
		, bgfx::TextureFormat::D24S8
		, depth_texture_flags
		);

	for (u32 i = 0; i < countof(_color_textures); ++i) {
		if (bgfx::isValid(_color_textures[i]))
			bgfx::destroy(_color_textures[i]);
		_color_textures[i] = bgfx::createTexture2D(_render_width
			, _render_height
			, false
			, 1
			, bgfx::TextureFormat::RGBA16F
			, color_texture_flags
			);
		const bgfx::TextureHandle _main_frame_buffer_attachments[] =
		{
			_color_textures[i],
			_depth_texture
		};
		if (bgfx::isValid(_colors[i]))
			bgfx::destroy(_colors[i]);
		_colors[i] = bgfx::createFrameBuffer(countof(_main_frame_buffer_attachments), _main_frame_buffer_attachments);
	}

	// Create SDR frame buffer.
	const bgfx::TextureHandle sdr_attach[] =
	{
		bgfx::createTexture2D(_render_width
			, _render_height
			, false
			, 1
			, bgfx::TextureFormat::RGBA8
			, color_texture_flags
			),
		_depth_texture
	};
	if (bgfx::isValid(_color_sdr))
		bgfx::destroy(_color_sdr);
	if (bgfx::isValid(_scene_sdr))
		bgfx::destroy(_scene_sdr);

	const bgfx::FrameBufferHandle scene_sdr = bgfx::createFrameBuffer(countof(sdr_attach), sdr_attach, true);
	_color_sdr = scene_sdr;
	_scene_sdr = BGFX_INVALID_HANDLE;
	if (scaled) {
		_scene_sdr = scene_sdr;
		_color_sdr = bgfx::createFrameBuffer(width, height, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
	}

	if (selection_enabled()) {
		// Create selection frame buffer.
		if (bgfx::isValid(_selection_texture))
			bgfx::destroy(_selection_texture);
		_selection_texture = bgfx::createTexture2D(width
			, height
			, false
			, 1
			, bgfx::TextureFormat::R32U
			, BGFX_TEXTURE_RT
			);
		if (bgfx::isValid(_selection_depth_texture))
			bgfx::destroy(_selection_depth_texture);
		_selection_depth_texture = bgfx::createTexture2D(width
			, height
			, false
			, 1
			, bgfx::TextureFormat::D24
			, BGFX_TEXTURE_RT
			);
		const bgfx::TextureHandle _selection_frame_buffer_attachments[] =
		{
			_selection_texture,
			_selection_depth_texture
		};
		if (bgfx::isValid(_selection_frame_buffer))
			bgfx::destroy(_selection_frame_buffer);
		_selection_frame_buffer = bgfx::createFrameBuffer(countof(_selection_frame_buffer_attachments), _selection_frame_buffer_attachments);

		// Create outline frame buffer.
		if (bgfx::isValid(_outline_color_texture))
			bgfx::destroy(_outline_color_texture);
		_outline_color_texture = bgfx::createTexture2D(width
			, height
			, false
			, 1
			, bgfx::TextureFormat::BGRA8
			, BGFX_TEXTURE_RT
			);

		const bgfx::TextureHandle _outline_frame_buffer_attachments[] =
		{
			_outline_color_texture
		};
		if (bgfx::isValid(_outline_frame_buffer))
			bgfx::destroy(_outline_frame_buffer);
		_outline_frame_buffer = bgfx::createFrameBuffer(countof(_outline_frame_buffer_attachments), _outline_frame_buffer_attachments);
	}

	// Bloom.
	if ((_render_settings.flags & RenderSettingsFlags::BLOOM) != 0) {
		for (u32 i = 0; i < countof(_bloom_frame_buffers); ++i) {
			if (bgfx::isValid(_bloom_frame_buffers[i]))
				bgfx::destroy(_bloom_frame_buffers[i]);

			_bloom_frame_buffers[i] = bgfx::createFrameBuffer(max(u16(1), u16(_render_width >> i))
				, max(u16(1), u16(_render_height >> i))
				, bgfx::TextureFormat::RGBA16F
				, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP
				);
		}
	}

	const bgfx::Caps *caps = bgfx::getCaps();

	f32 ortho[16];
	bx::mtxOrtho(ortho, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 100.0f, 0.0f, caps->homogeneousDepth, bx::Handedness::Right);

	Matrix4x4 sm_local_clear_proj;
	bx::mtxOrtho(to_float_ptr(sm_local_clear_proj)
		, 0.0f
		, 1.0f
		, 1.0f
		, 0.0f
		, 0.0f
		, 100.0f
		, 0.0f
		, caps->homogeneousDepth
		);

	f32 screen_gui_ortho[16];
	bx::mtxOrtho(screen_gui_ortho
		, 0
		, width
		, 0
		, height
		, 0.0f
		, 1.0f
		, 0.0f
		, caps->homogeneousDepth
		, bx::Handedness::Right
		);
	Matrix4x4 screen_gui_proj = from_array(screen_gui_ortho);

	f32 graph_ortho[16];
	bx::mtxOrtho(graph_ortho
		, -width / 2.0f
		,  width / 2.0f
		, -height / 2.0f
		,  height / 2.0f
		, 0.0f
		, 1.0f
		, 0.0f
		, caps->homogeneousDepth
		, bx::Handedness::Right
		);
	Matrix4x4 graph_proj = from_array(graph_ortho);

	for (u32 id = 0; id < View::COUNT; ++id) {
		const char *view_name;

		if (id >= View::SPRITE_0 && id < View::SPRITE_LAST) {
			view_name = "sprite";
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			bgfx::setViewMode(id, bgfx::ViewMode::DepthAscending);
			bgfx::setViewFrameBuffer(id, scene_sdr);
		} else if (id == View::CASCADE_CLEAR) {
			view_name = "sm_cascade_clear";
			bgfx::setViewFrameBuffer(id, _sun_shadow_map_frame_buffer);
			bgfx::setViewRect(id, 0, 0, (u16)_render_settings.sun_shadow_map_size.x, (u16)_render_settings.sun_shadow_map_size.y);
			bgfx::setViewClear(id, BGFX_CLEAR_DEPTH, 0xffffffff, 1.0f, 0);
		} else if (id >= View::CASCADE_0 && id < View::CASCADE_LAST) {
			view_name = "sm_cascade";
			bgfx::setViewFrameBuffer(id, _sun_shadow_map_frame_buffer);
		} else if (id == View::SM_LOCAL_CLEAR) {
			view_name = "sm_local_lights_clear";
			bgfx::setViewClear(id, BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL, 0, 1.0f, 0);
			bgfx::setViewFrameBuffer(id, _local_lights_shadow_map_frame_buffer);
			bgfx::setViewRect(id, 0, 0, (u16)_render_settings.local_lights_shadow_map_size.x, (u16)_render_settings.local_lights_shadow_map_size.y);
			bgfx::setViewTransform(id, to_float_ptr(MATRIX4X4_IDENTITY), to_float_ptr(sm_local_clear_proj));
		} else if (id >= View::SM_LOCAL_0 && id < View::SM_LOCAL_LAST) {
			view_name = "sm_local_lights";
			bgfx::setViewFrameBuffer(id, _local_lights_shadow_map_frame_buffer);
		} else if (id >= View::PROJECTION_ATLAS_0 && id < View::PROJECTION_ATLAS_LAST) {
			view_name = "projection_atlas";
			if (bgfx::isValid(_projection_atlas._frame_buffer)) {
				bgfx::setViewFrameBuffer(id, _projection_atlas._frame_buffer);
				bgfx::setViewTransform(id, NULL, ortho);
			}
		} else if (id == View::MESH) {
			view_name = "mesh";
			bgfx::setViewClear(id, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x080808ff, 1.0f, 0);
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			bgfx::setViewFrameBuffer(id, _colors[0]);
		} else if (id == View::TRANSPARENT) {
			view_name = "transparent";
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			bgfx::setViewMode(id, bgfx::ViewMode::DepthDescending);
			bgfx::setViewFrameBuffer(id, _colors[0]);
		} else if (id == View::BLOOM_COPY) {
			view_name = "bloom_copy";
			if ((_render_settings.flags & RenderSettingsFlags::BLOOM) != 0) {
				bgfx::setViewFrameBuffer(id, _bloom_frame_buffers[0]);
				bgfx::setViewTransform(id, NULL, ortho);
				bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			}
		} else if (id >= View::BLOOM_DOWNSAMPLE_0 && id < View::BLOOM_DOWNSAMPLE_LAST) {
			view_name = "bloom_downsample";
			if ((_render_settings.flags & RenderSettingsFlags::BLOOM) != 0) {
				const u16 shift = u16(id - View::BLOOM_DOWNSAMPLE_0 + 1);
				bgfx::setViewTransform(id, NULL, ortho);
				bgfx::setViewRect(id, 0, 0, max(u16(1), u16(_render_width >> shift)), max(u16(1), u16(_render_height >> shift)));
				bgfx::setViewFrameBuffer(id, _bloom_frame_buffers[shift]);
			}
		} else if (id >= View::BLOOM_UPSAMPLE_0 && id < View::BLOOM_UPSAMPLE_LAST) {
			view_name = "bloom_upsample";
			if ((_render_settings.flags & RenderSettingsFlags::BLOOM) != 0) {
				const u16 shift = u16(countof(_bloom_frame_buffers) - 2 - (id - View::BLOOM_UPSAMPLE_0));
				bgfx::setViewTransform(id, NULL, ortho);
				bgfx::setViewRect(id, 0, 0, max(u16(1), u16(_render_width >> shift)), max(u16(1), u16(_render_height >> shift)));
				bgfx::setViewFrameBuffer(id, _bloom_frame_buffers[shift]);
			}
		} else if (id == View::BLOOM_COMBINE) {
			view_name = "bloom_combine";
			if ((_render_settings.flags & RenderSettingsFlags::BLOOM) != 0) {
				bgfx::setViewFrameBuffer(id, _colors[1]);
				bgfx::setViewTransform(id, NULL, ortho);
				bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			}
		} else if (id == View::VIGNETTE) {
			view_name = "vignette";
			bgfx::setViewTransform(id, NULL, ortho);
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
		} else if (id == View::TONEMAP) {
			view_name = "tonemap";
			bgfx::setViewFrameBuffer(id, scene_sdr);
			bgfx::setViewTransform(id, NULL, ortho);
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
		} else if (id == View::WORLD_GUI) {
			view_name = "world_gui";
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			bgfx::setViewMode(id, bgfx::ViewMode::DepthDescending);
			bgfx::setViewFrameBuffer(id, scene_sdr);
		} else if (id == View::SELECTION) {
			view_name = "selection";
			if (selection_enabled()) {
				bgfx::setViewClear(id, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, UNIT_INVALID._idx, 1.0f, 0);
				bgfx::setViewRect(id, 0, 0, width, height);
				bgfx::setViewFrameBuffer(id, _selection_frame_buffer);
			}
		} else if (id == View::OUTLINE) {
			view_name = "outline";
			if (selection_enabled()) {
				bgfx::setViewClear(id, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0xffffffff);
				bgfx::setViewFrameBuffer(id, _outline_frame_buffer);
				bgfx::setViewRect(id, 0, 0, width, height);
				bgfx::setViewTransform(id, NULL, ortho);
			}
		} else if (id == View::OUTLINE_BLIT) {
			view_name = "outline_blit";
			if (selection_enabled()) {
				bgfx::setViewFrameBuffer(id, _color_sdr);
				bgfx::setViewRect(id, 0, 0, width, height);
				bgfx::setViewTransform(id, NULL, ortho);
			}
		} else if (id == View::DEBUG) {
			view_name = "debug";
			bgfx::setViewRect(id, 0, 0, _render_width, _render_height);
			bgfx::setViewFrameBuffer(id, scene_sdr);
		} else if (id == View::UPSCALE) {
			view_name = "upscale";
			bgfx::setViewRect(id, 0, 0, width, height);
			bgfx::setViewFrameBuffer(id, _color_sdr);
			bgfx::setViewTransform(id, NULL, ortho);
		} else if (id == View::SCREEN_GUI) {
			view_name = "screen_gui";
			bgfx::setViewTransform(id, to_float_ptr(MATRIX4X4_IDENTITY), to_float_ptr(screen_gui_proj));
			bgfx::setViewRect(id, 0, 0, width, height);
			bgfx::setViewMode(id, bgfx::ViewMode::DepthDescending);
			bgfx::setViewFrameBuffer(id, _color_sdr);
		} else if (id == View::GRAPH) {
			view_name = "graph";
			bgfx::setViewTransform(id, to_float_ptr(MATRIX4X4_IDENTITY), to_float_ptr(graph_proj));
			bgfx::setViewRect(id, 0, 0, width, height);
			bgfx::setViewFrameBuffer(id, _color_sdr);
		} else if (id == View::BLIT) {
			view_name = "blit";
			bgfx::setViewMode(id, bgfx::ViewMode::Sequential);
			if (_output == PipelineOutput::OFFSCREEN) {
				// Switching away from SDR resolves its MSAA color before copying.
				bgfx::setViewFrameBuffer(id, _colors[0]);
			} else {
				bgfx::setViewFrameBuffer(id, BGFX_INVALID_HANDLE);
			}
			bgfx::setViewRect(id, 0, 0, width, height);
			bgfx::setViewTransform(id, NULL, ortho);
		} else if (id == View::IMGUI) {
			view_name = "imgui";
		} else {
			view_name = "unknown";
		}

		bgfx::setViewName(id, view_name);
	}
}

void Pipeline::create_sun_shadow_map()
{
	if (bgfx::isValid(_sun_shadow_map_frame_buffer))
		return;

	bgfx::destroy(_sun_shadow_map_texture);
	const u16 width = (u16)_render_settings.sun_shadow_map_size.x;
	const u16 height = (u16)_render_settings.sun_shadow_map_size.y;
	_sun_shadow_map_texture = bgfx::createTexture2D(width, height, false, 1
		, bgfx::TextureFormat::D32F
		, BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL
		);
	_sun_shadow_map_frame_buffer = bgfx::createFrameBuffer(1, &_sun_shadow_map_texture);
	bgfx::setViewFrameBuffer(View::CASCADE_CLEAR, _sun_shadow_map_frame_buffer);
	bgfx::setViewRect(View::CASCADE_CLEAR, 0, 0, width, height);
	for (u32 id = View::CASCADE_0; id < View::CASCADE_LAST; ++id)
		bgfx::setViewFrameBuffer(id, _sun_shadow_map_frame_buffer);
}

void Pipeline::create_local_lights_shadow_map()
{
	if (bgfx::isValid(_local_lights_shadow_map_frame_buffer))
		return;

	bgfx::destroy(_local_lights_shadow_map_texture);
	const u16 width = (u16)_render_settings.local_lights_shadow_map_size.x;
	const u16 height = (u16)_render_settings.local_lights_shadow_map_size.y;
	_local_lights_shadow_map_texture = bgfx::createTexture2D(width, height, false, 1
		, bgfx::TextureFormat::D24S8
		, BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL
		);
	_local_lights_shadow_map_frame_buffer = bgfx::createFrameBuffer(1, &_local_lights_shadow_map_texture);
	bgfx::setViewFrameBuffer(View::SM_LOCAL_CLEAR, _local_lights_shadow_map_frame_buffer);
	bgfx::setViewRect(View::SM_LOCAL_CLEAR, 0, 0, width, height);
	for (u32 id = View::SM_LOCAL_0; id < View::SM_LOCAL_LAST; ++id)
		bgfx::setViewFrameBuffer(id, _local_lights_shadow_map_frame_buffer);
}

void Pipeline::draw_local_lights_stencil(u16 tile_size, u16 tile_cols)
{
	CE_ENSURE(tile_size > 0);
	CE_ENSURE(tile_cols > 0);

	// Draw stencil "hourglass" pattern for omni lights.
	const u16 sm_w = (u16)_render_settings.local_lights_shadow_map_size.x;
	const f32 step = f32(tile_size) / f32(sm_w) * 0.5f;
	const s32 num_cols = tile_cols;
	const s32 num_rows = num_cols;
	const s32 num_pins = num_cols + 1;
	const s32 num_necks = num_pins - 1;
	const u32 num_vertices = num_pins*num_pins + num_necks*num_necks;
	const u32 num_triangles = num_necks*num_necks * 2;
	const u32 num_indices = num_triangles * 3;

	if (bgfx::getAvailTransientVertexBuffer(num_vertices, PosVertex::pos_layout) == num_vertices
		&& bgfx::getAvailTransientIndexBuffer(num_indices) == num_indices) {
		// Build vertex buffer.
		bgfx::TransientVertexBuffer vb;
		bgfx::allocTransientVertexBuffer(&vb, num_vertices, PosVertex::pos_layout);
		PosVertex *v = (PosVertex *)vb.data;

		for (s32 h = 0; h < num_pins + num_necks; ++h) {
			s32 start_w = h % 2;
			for (s32 w = start_w; w < num_pins + num_necks; w += 2) {
				const f32 xi = w * step;
				const f32 yi = h * step;
				*v++ = { xi, yi, 0.0f };
			}
		}

		// Build index buffer.
		bgfx::TransientIndexBuffer ib;
		bgfx::allocTransientIndexBuffer(&ib, num_indices);
		u16 *ind = (u16 *)ib.data;

		const s32 gap = num_cols + 1;
		const s32 row_stride = 2 * gap - 1;

		for (s32 r = 0; r < num_rows; ++r) {
			for (s32 c = 0; c < num_cols; ++c) {
				const s32 t = r * row_stride + c;
				// Top triangle.
				*ind++ = t;
				*ind++ = t + 1;
				*ind++ = t + gap;
				// Bottom triangle.
				*ind++ = t + gap;
				*ind++ = t + 2 * gap;
				*ind++ = t + 2 * gap - 1;
			}
		}

		bgfx::setState(0);
		bgfx::setStencil(BGFX_STENCIL_TEST_ALWAYS
			| BGFX_STENCIL_FUNC_REF(1)
			| BGFX_STENCIL_FUNC_RMASK(0xff)
			| BGFX_STENCIL_OP_FAIL_S_REPLACE
			| BGFX_STENCIL_OP_FAIL_Z_REPLACE
			| BGFX_STENCIL_OP_PASS_Z_REPLACE
			);
		bgfx::setVertexBuffer(0, &vb);
		bgfx::setIndexBuffer(&ib);
		bgfx::submit(View::SM_LOCAL_CLEAR, _shadow_shader.program);
	}
}

bool Pipeline::readback(u32 &ready_frame, void *data, u16 width, u16 height)
{
	const u64 required_caps = BGFX_CAPS_TEXTURE_BLIT | BGFX_CAPS_TEXTURE_READ_BACK;
	const u64 flags = BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK;
	if ((bgfx::getCaps()->supported & required_caps) != required_caps
		|| !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8, flags)) {
		loge(PIPELINE, "Screenshot readback is not supported by this renderer");
		return false;
	}

	if (!bgfx::isValid(_screenshot_texture)) {
		_screenshot_texture = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8, flags);
		if (!bgfx::isValid(_screenshot_texture)) {
			loge(PIPELINE, "Failed to create screenshot readback texture");
			return false;
		}
	}

	bgfx::touch(View::BLIT);
	bgfx::blit(View::BLIT, _screenshot_texture, 0, 0, bgfx::getTexture(_color_sdr));
	ready_frame = bgfx::readTexture(_screenshot_texture, data);
	return true;
}

bool Pipeline::export_pending() const
{
	return _pending_export != NULL;
}

void Pipeline::finish_export()
{
	ExportBuffer *buffer = _pending_export;
	if (buffer == NULL)
		return;
	_pending_export = NULL;
	int fd = -1;
#if CROWN_PLATFORM_LINUX
	fd = (int)(intptr_t)buffer->info.handle;
#endif
	CrownExportPacket packet = {};
	packet.magic = CROWN_EXPORT_MAGIC;
	packet.version = CROWN_EXPORT_VERSION;
	packet.generation = buffer->generation;
	packet.buffer_id = buffer->id;
	const bool invalid_handle =
#if CROWN_PLATFORM_WINDOWS
		buffer->info.handle == NULL || buffer->info.fenceHandle == NULL || buffer->info.fenceValue == 0;
#else
		fd < 0;
#endif
	if (invalid_handle || buffer->info.width == 0 || buffer->info.height == 0) {
#if CROWN_PLATFORM_LINUX
		if (fd >= 0)
			close(fd);
#endif
		buffer->state = ExportBuffer::FREE;
		if (!_export_error_sent) {
			packet.kind = CROWN_EXPORT_ERROR;
			packet.error = CROWN_EXPORT_FAILED;
			export_send(_export_path, &packet, -1);
			_export_error_sent = true;
		}
		return;
	}
	packet.kind = CROWN_EXPORT_FRAME;
	packet.width = buffer->info.width;
	packet.height = buffer->info.height;
	packet.stride = buffer->info.stride;
	packet.offset = buffer->info.offset;
	packet.size = buffer->info.size;
	packet.fourcc = buffer->info.fourcc;
	packet.modifier = buffer->info.modifier;
#if CROWN_PLATFORM_WINDOWS
	packet.resource_handle = (u64)(uintptr_t)buffer->info.handle;
	packet.fence_handle = (u64)(uintptr_t)buffer->info.fenceHandle;
	packet.fence_value = buffer->info.fenceValue;
#endif
	if (export_send(_export_path, &packet, fd) == 0)
		buffer->state = ExportBuffer::LEASED;
	else
		buffer->state = ExportBuffer::FREE;
#if CROWN_PLATFORM_LINUX
	close(fd);
#endif
}

bool Pipeline::release_export_buffer(u32 generation, u32 id)
{
	for (u32 i = 0; i < array::size(_export_buffers); ++i) {
		ExportBuffer *buffer = _export_buffers[i];
		if (buffer->generation != generation || buffer->id != id)
			continue;
		if (buffer->state == ExportBuffer::RETIRED) {
			bgfx::destroy(buffer->texture);
			CE_DELETE(default_allocator(), buffer);
			_export_buffers[i] = array::back(_export_buffers);
			array::pop_back(_export_buffers);
		} else if (buffer->state == ExportBuffer::LEASED) {
			buffer->state = ExportBuffer::FREE;
		}
		const bool redraw = _export_waiting_for_buffer && generation == _export_generation;
		if (redraw)
			_export_waiting_for_buffer = false;
		return redraw;
	}
	return false;
}

void Pipeline::render(u16 width, u16 height, const Matrix4x4 &view, const Matrix4x4 &proj)
{
	ScopedProfileScope scope("Pipeline::render");

	const bgfx::Caps *caps = bgfx::getCaps();

	const u32 samplerFlags = 0
		| BGFX_SAMPLER_MIN_POINT
		| BGFX_SAMPLER_MAG_POINT
		| BGFX_SAMPLER_MIP_POINT
		| BGFX_SAMPLER_U_CLAMP
		| BGFX_SAMPLER_V_CLAMP
		;

	const u32 bloom_sampler_flags = 0
		| BGFX_SAMPLER_MIN_ANISOTROPIC
		| BGFX_SAMPLER_MAG_ANISOTROPIC
		| BGFX_SAMPLER_MIP_POINT
		| BGFX_SAMPLER_U_CLAMP
		| BGFX_SAMPLER_V_CLAMP
		;

	for (u32 id = 0; id < View::COUNT; ++id) {
		if (id >= View::SPRITE_0 && id < View::SPRITE_LAST) {
			bgfx::setViewTransform(id, to_float_ptr(view), to_float_ptr(proj));
			bgfx::touch(id);
		} else if (id == View::CASCADE_CLEAR) {
			if (bgfx::isValid(_sun_shadow_map_frame_buffer))
				bgfx::touch(id);
		} else if (id == View::MESH || id == View::TRANSPARENT) {
			bgfx::setViewTransform(id, to_float_ptr(view), to_float_ptr(proj));
			bgfx::touch(id);
		} else if (id == View::WORLD_GUI) {
			bgfx::setViewTransform(id, to_float_ptr(view), to_float_ptr(proj));
			bgfx::touch(id);
		} else if (id == View::SELECTION) {
			if (selection_enabled()) {
				bgfx::setViewTransform(id, to_float_ptr(view), to_float_ptr(proj));
				bgfx::touch(id);
			}
		} else if (id == View::OUTLINE) {
			if (selection_enabled())
				bgfx::touch(id);
		} else if (id == View::OUTLINE_BLIT) {
			if (selection_enabled())
				bgfx::touch(id);
		} else if (id == View::DEBUG) {
			bgfx::setViewTransform(id, to_float_ptr(view), to_float_ptr(proj));
			bgfx::touch(id);
		} else if (id == View::SCREEN_GUI) {
			bgfx::touch(id);
		} else if (id == View::GRAPH) {
			bgfx::touch(id);
		} else if (id == View::BLIT) {
			if (_output == PipelineOutput::WINDOW)
				bgfx::touch(id);
		}
	}

	u32 color_index = 0;
	// Render bloom.
	if ((_render_settings.flags & RenderSettingsFlags::BLOOM) != 0 && _bloom.enabled) {
		// Calculate bloom's maximum amplification and use it to avoid FP16 overflow.
		//
		// With four mip levels and intensity I, this gives:
		//     gain = 1 + |I| + |I|^2 + |I|^3
		//
		// We then use:
		//     scale = 0.5f / gain;
		//
		// Scaling the input by that amount bounds the theoretical accumulated magnitude to:
		//     65504 * scale * gain = 32752
		f32 bloom_gain = 1.0f;
		for (u32 i = 1; i < countof(_bloom_frame_buffers); ++i)
			bloom_gain = 1.0f + bx::abs(_bloom.intensity) * bloom_gain;
		Vector4 bloom_params = { 0.5f / bloom_gain, _bloom.threshold, _bloom.weight, _bloom.intensity };

		// Copy color buffer to first bloom mip.
		bgfx::setTexture(0, _color_map, bgfx::getTexture(_colors[0]), bloom_sampler_flags);
		bgfx::setUniform(_bloom_params, &bloom_params);
		screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
		bgfx::setState(_bloom_copy_shader.state);
		bgfx::submit(View::BLOOM_COPY, _bloom_copy_shader.program);

		// Downsample.
		for (u32 i = 0; i < countof(_bloom_frame_buffers) - 1; ++i) {
			const u16 shift = i + 1;
			const u16 w = max(u16(1), u16(_render_width >> shift));
			const u16 h = max(u16(1), u16(_render_height >> shift));
			Vector4 pixel_size = { 1.0f/w, 1.0f/h, 0.0f, 0.0f };

			bgfx::setTexture(0, _color_map, bgfx::getTexture(_bloom_frame_buffers[i]), bloom_sampler_flags);
			bgfx::setUniform(_map_pixel_size, &pixel_size, sizeof(pixel_size)/sizeof(Vector4));
			screenSpaceQuad(w, h, 0.0f, caps->originBottomLeft);
			bgfx::setState(_bloom_downsample_shader.state);
			bgfx::submit(View::BLOOM_DOWNSAMPLE_0 + i, _bloom_downsample_shader.program);
		}

		// Upsample.
		for (u32 i = 0; i < countof(_bloom_frame_buffers) - 1; ++i) {
			const u16 shift = u16(countof(_bloom_frame_buffers) - 2 - i);
			const u16 w = max(u16(1), u16(_render_width >> shift));
			const u16 h = max(u16(1), u16(_render_height >> shift));
			Vector4 pixel_size = { 1.0f/w, 1.0f/h, 0.0f, 0.0f };

			bgfx::setTexture(0, _color_map, bgfx::getTexture(_bloom_frame_buffers[shift + 1]), bloom_sampler_flags);
			bgfx::setUniform(_map_pixel_size, &pixel_size, sizeof(pixel_size)/sizeof(Vector4));
			bgfx::setUniform(_bloom_params, &bloom_params);
			screenSpaceQuad(w, h, 0.0f, caps->originBottomLeft);
			bgfx::setState(_bloom_upsample_shader.state);
			bgfx::submit(View::BLOOM_UPSAMPLE_0 + i, _bloom_upsample_shader.program);
		}

		// Combine first bloom mip with main color texture.
		bloom_params.x = 2.0f * bloom_gain;
		bgfx::setTexture(0, _color_map, bgfx::getTexture(_colors[0]), samplerFlags);
		bgfx::setTexture(1, _bloom_map, bgfx::getTexture(_bloom_frame_buffers[0]), samplerFlags);
		bgfx::setUniform(_bloom_params, &bloom_params);
		screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
		bgfx::setState(_bloom_combine_shader.state);
		bgfx::submit(View::BLOOM_COMBINE, _bloom_combine_shader.program);
		color_index = 1;
	}

	if (_vignette.enabled) {
		bgfx::setTexture(0, _color_map, bgfx::getTexture(_colors[color_index]), samplerFlags);
		color_index = 1 - color_index;
		bgfx::setViewFrameBuffer(View::VIGNETTE, _colors[color_index]);
		bgfx::setUniform(_vignette_desc_uniform, &_vignette, sizeof(_vignette)/sizeof(Vector4));
		screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
		bgfx::setState(_vignette_shader.state);
		bgfx::submit(View::VIGNETTE, _vignette_shader.program);
	}

	// Color grading and tonemapping.
	bgfx::setTexture(0, _color_map, bgfx::getTexture(_colors[color_index]), samplerFlags);
	bgfx::setUniform(_color_grading_desc_uniform
		, &_color_grading_desc
		, sizeof(_color_grading_desc)/sizeof(Vector4)
		);
	bgfx::setUniform(_tonemap_type, &_tonemap, sizeof(_tonemap)/sizeof(Vector4));
	screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
	bgfx::setState(_tonemap_shader.state);
	bgfx::submit(View::TONEMAP, _tonemap_shader.program);

	if (selection_enabled()) {
		bgfx::setTexture(0, _selection_map, _selection_texture, samplerFlags);
		bgfx::setTexture(1, _selection_depth_map, _selection_depth_texture, samplerFlags);
		const bool msaa = (_render_settings.flags & RenderSettingsFlags::MSAA) != 0;
		bgfx::setTexture(2, _depth_map, _depth_texture, samplerFlags);
		if (msaa) {
			const Vector4 outline_msaa_samples = { f32(1u << _render_settings.msaa_quality), 0.0f, 0.0f, 0.0f };
			bgfx::setUniform(_outline_msaa_samples, &outline_msaa_samples);
		}
		screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
		const f32 outline_color[] = { 1.0f, 0.37f, 0.05f, 1.0f };
		bgfx::setUniform(_outline_color, outline_color);
		const ShaderData &outline_shader = msaa ? _outline_msaa_shader : _outline_shader;
		bgfx::setState(outline_shader.state);
		bgfx::submit(View::OUTLINE, outline_shader.program);

		bgfx::setTexture(0, _outline_color_map, _outline_color_texture, samplerFlags);
		screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
		bgfx::setState(_blit_blend_shader.state);
		bgfx::submit(View::OUTLINE_BLIT, _blit_blend_shader.program);
	}

	if (bgfx::isValid(_scene_sdr)) {
		bgfx::setTexture(0, _color_map, bgfx::getTexture(_scene_sdr), BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		screenSpaceQuad(_render_width, _render_height, 0.0f, caps->originBottomLeft);
		bgfx::setState(_blit_shader.state);
		bgfx::submit(View::UPSCALE, _blit_shader.program);
	}

	// Blit to backbuffer.
	if (_export_path != NULL && _pending_export == NULL) {
		for (u32 i = 0; i < array::size(_export_buffers); ++i) {
			ExportBuffer *buffer = _export_buffers[i];
			if (buffer->state != ExportBuffer::FREE)
				continue;
			buffer->info = {};
			buffer->info.handle = (void *)(intptr_t)-1;
			_pending_export = buffer;
			bgfx::touch(View::BLIT);
			bgfx::blit(View::BLIT, buffer->texture, 0, 0, bgfx::getTexture(_color_sdr));
			bgfx::exportTexture(buffer->info, buffer->texture);
			break;
		}
		_export_waiting_for_buffer = _pending_export == NULL && array::size(_export_buffers) != 0;
	}

	if (_output == PipelineOutput::WINDOW) {
		bgfx::setTexture(0, _color_map, bgfx::getTexture(_color_sdr), samplerFlags);
		screenSpaceQuad(width, height, 0.0f, caps->originBottomLeft);
		bgfx::setState(_blit_shader.state);
		bgfx::submit(View::BLIT, _blit_shader.program);
	}
}

void ProjectionAtlas::create(RenderSettings &settings)
{
	_sampler = bgfx::createUniform("u_projection_atlas", bgfx::UniformType::Sampler);
	_frame_buffer = BGFX_INVALID_HANDLE;
	_num_requests = 0;
	_num_resolved = 0;
	_num_cached = 0;
	_num_packed = 0;
	_repack_next_frame = false;

	const u32 features = RenderSettingsFlags::LIGHTS_COOKIE | RenderSettingsFlags::DECALS;
	const bgfx::Caps *caps = bgfx::getCaps();
	if ((settings.flags & features) == 0
		|| settings.projection_atlas_size.x > caps->limits.maxTextureSize
		|| settings.projection_atlas_size.y > caps->limits.maxTextureSize
		|| !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT)
		) {
		settings.flags &= ~features;
		// The mesh shader still requires a valid sampler.
		const u32 pixel = 0;
		_texture = bgfx::createTexture2D(1
			, 1
			, false
			, 1
			, bgfx::TextureFormat::RGBA8
			, BGFX_TEXTURE_NONE
			, bgfx::copy(&pixel, sizeof(pixel))
			);
		return;
	}

	_width = (u16)settings.projection_atlas_size.x;
	_height = (u16)settings.projection_atlas_size.y;
	_texture = bgfx::createTexture2D(_width
		, _height
		, false
		, 1
		, bgfx::TextureFormat::RGBA8
		, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP
		);
	_frame_buffer = bgfx::createFrameBuffer(1, &_texture);

	_packer = (stbrp_context *)default_allocator().allocate(sizeof(stbrp_context));
	_nodes = (stbrp_node *)default_allocator().allocate(sizeof(stbrp_node)*_width);
	stbrp_init_target(_packer, _width, _height, _nodes, _width);

	// Index by GPU handle and check the generation in case the handle was reused.
	_entries = (Entry *)default_allocator().allocate(sizeof(Entry)*caps->limits.maxTextures);
	memset(_entries, 0, sizeof(Entry)*caps->limits.maxTextures);
}

void ProjectionAtlas::destroy()
{
	if (bgfx::isValid(_frame_buffer)) {
		bgfx::destroy(_frame_buffer);
		default_allocator().deallocate(_packer);
		default_allocator().deallocate(_nodes);
		default_allocator().deallocate(_entries);
	}
	bgfx::destroy(_texture);
	bgfx::destroy(_sampler);
}

u32 ProjectionAtlas::request(const ProjectionTexture &texture)
{
	if (!bgfx::isValid(texture.handle)
		|| texture.width > _width
		|| texture.height > _height
		)
		return UINT32_MAX;

	for (u32 i = 0; i < _num_requests; ++i) {
		if (_requests[i].tile.generation == texture.generation)
			return i;
	}

	if (_num_requests == MAX_NUM_PROJECTIONS)
		return UINT32_MAX;

	Request &r = _requests[_num_requests];
	if (_num_requests >= _num_cached || r.tile.generation != texture.generation) {
		r.tile = { texture.generation, 0, 0, texture.width, texture.height };
		r.texture = texture.handle;
		_num_cached = 0;
	}
	return _num_requests++;
}

void ProjectionAtlas::resolve(Pipeline &pipeline)
{
	const u32 num = _num_requests;
	const u32 first = _num_resolved;
	_num_resolved = num;

	// Reuse the matching prefix of last frame's requests, including misses.
	bool repack = first == 0 && _repack_next_frame;
	if (first == num || (!repack && num <= _num_cached))
		return;

	const bool flip = bgfx::getCaps()->originBottomLeft;
	for (u32 i = first; i < num; ) {
		if (repack && i == 0) {
			// The skyline packer cannot free individual tiles. Start over
			// with just the visible set in priority order.
			stbrp_init_target(_packer, _width, _height, _nodes, _width);
			_num_cached = 0;
			_num_packed = 0;
			_repack_next_frame = false;
		}

		Request &r = _requests[i];
		Entry &tile = r.tile;
		const Entry &old = _entries[r.texture.idx];
		if (!repack && tile.width == old.width && tile.height == old.height) {
			tile.x = old.x;
			tile.y = old.y;
		} else {
			stbrp_rect packed = { 0, tile.width, tile.height, 0, 0, 0 };
			stbrp_pack_rects(_packer, &packed, 1);
			if (!packed.was_packed) {
				if (!repack && first == 0) {
					repack = true;
					i = 0;
					continue;
				}

				// Earlier worlds already reference their tiles. Defer a repack
				// until the next frame only if there are unused tiles to reclaim.
				if (first != 0 && !_repack_next_frame) {
					u32 used = 0;
					for (u32 j = 0; j < i; ++j)
						used += _requests[j].rect.z != 0.0f;
					_repack_next_frame = used < _num_packed;
				}

				r.rect = VECTOR4_ZERO;
				++i;
				continue;
			}
			++_num_packed;
			tile.x = packed.x;
			tile.y = packed.y;
		}

		r.blit = old.generation != tile.generation || old.x != tile.x || old.y != tile.y;
		const u16 y = flip ? _height - tile.y - tile.height : tile.y;
		r.rect = {
			(tile.x + 0.5f) / _width,
			(y + 0.5f) / _height,
			(tile.x + tile.width - 0.5f) / _width,
			(y + tile.height - 0.5f) / _height
		};
		++i;
	}

	if (repack)
		memset(_entries, 0, sizeof(Entry)*bgfx::getCaps()->limits.maxTextures);

	u16 view = View::PROJECTION_ATLAS_0 + first;
	for (u32 i = first; i < num; ++i) {
		Request &r = _requests[i];
		if (r.rect.z == 0.0f)
			continue;

		const Entry &tile = r.tile;
		if (r.blit && !screenSpaceQuad(tile.width, tile.height, 0.0f, flip)) {
			r.rect = VECTOR4_ZERO;
			_repack_next_frame = true;
			continue;
		}

		_entries[r.texture.idx] = tile;
		if (!r.blit)
			continue;

		bgfx::setViewRect(view, tile.x, tile.y, tile.width, tile.height);
		bgfx::setTexture(0, pipeline._color_map, r.texture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		bgfx::setState(pipeline._blit_shader.state);
		bgfx::submit(view++, pipeline._blit_shader.program);
	}
}

Vector4 ProjectionAtlas::rect(u32 request) const
{
	return request == UINT32_MAX ? VECTOR4_ZERO : _requests[request].rect;
}

void Pipeline::reload_shaders(const ShaderResource *old_resource, const ShaderResource *new_resource)
{
	CE_UNUSED_2(old_resource, new_resource);
	lookup_default_shaders(*this);
}

void Pipeline::set_local_lights_params_uniform()
{
	Vector4 params;
	params.x = f32((_render_settings.flags & RenderSettingsFlags::LOCAL_LIGHTS_DISTANCE_CULLING) != 0);
	params.y = _render_settings.local_lights_distance_culling_fade;
	params.z = _render_settings.local_lights_distance_culling_cutoff;
	bgfx::setUniform(_u_local_lights_params, &params, sizeof(params)/sizeof(Vector4));
}

void Pipeline::set_global_lighting_params(GlobalLightingDesc *global_lighting)
{
	Vector4 params;
	params.x = global_lighting->ambient_color.x;
	params.y = global_lighting->ambient_color.y;
	params.z = global_lighting->ambient_color.z;
	params.w = global_lighting->shadow_distance;

	bgfx::setUniform(_lighting_params, &params, sizeof(params)/sizeof(Vector4));
}

void Pipeline::set_time_uniform(f64 time_origin) const
{
	const Vector4 time = { f32(_elapsed_time - time_origin), 0.0f, 0.0f, 0.0f };
	bgfx::setUniform(_time_data, &time);
}

} // namespace crown
