/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "config.h"
#include "core/containers/types.h"
#include "core/filesystem/types.h"
#include "core/math/types.h"
#include "core/memory/types.h"
#include "core/strings/string_id.h"
#include "core/strings/dynamic_string.h"
#include "core/strings/types.h"
#include "core/types.h"
#include "resource/types.h"
#include <bgfx/bgfx.h>

namespace crown
{
struct UniformType
{
	enum Enum
	{
		FLOAT,
		VECTOR2,
		VECTOR3,
		VECTOR4,
		MATRIX4X4,

		COUNT
	};
};

struct ShaderBackend
{
	enum Enum
	{
		ESSL,
		GLSL,
		HLSL,
		SPIRV,

		COUNT
	};
};

struct ShaderResource
{
	enum { MAX_SAMPLERS = 16 };

	struct Sampler
	{
		u32 name;
		u32 state;
		u32 stage;
	};
};

struct ShaderData
{
	u64 state;
	u32 stencil_front;
	u32 stencil_back;
	u32 num_samplers;
	ShaderResource::Sampler samplers[ShaderResource::MAX_SAMPLERS];
	bgfx::ProgramHandle program;
#if CROWN_CAN_RELOAD
	const void *resource;
#endif
};

#if CROWN_CAN_COMPILE
struct UniformEditor
{
	enum Enum
	{
		DEFAULT,
		COLOR,
		BOOL,
		COUNT
	};
};

struct UniformMetadata
{
	ALLOCATOR_AWARE;
	UniformType::Enum type;
	char name[128];
	Vector4 val;
	Vector4 min;
	Vector4 max;
	DynamicString label;
	DynamicString tooltip;
	UniformEditor::Enum editor;

	explicit UniformMetadata(Allocator &a);
};

struct ShaderDefineMetadata
{
	ALLOCATOR_AWARE;
	DynamicString name;
	DynamicString label;
	DynamicString tooltip;

	explicit ShaderDefineMetadata(Allocator &a);
};

struct ShaderDefinitionMetadata
{
	ALLOCATOR_AWARE;
	DynamicString name;
	Vector<ShaderDefineMetadata> defines;

	explicit ShaderDefinitionMetadata(Allocator &a);
};

struct SamplerMetadata
{
	ALLOCATOR_AWARE;
	u32 name;
	u32 state;
	u32 stage;
	char uniform_name[128];
	bool has_metadata;
	DynamicString label;
	DynamicString tooltip;

	explicit SamplerMetadata(Allocator &a);
};

struct ShaderVariantMetadata
{
	ALLOCATOR_AWARE;
	DynamicString shader;
	Vector<DynamicString> defines;
	Vector<UniformMetadata> uniforms;
	Vector<SamplerMetadata> samplers;

	explicit ShaderVariantMetadata(Allocator &a);
};

namespace shader_compiler
{
	/// Split a material's shader variant into its name and defines.
	void parse_variant(StringView &name, Vector<StringView> &defines, const char *shader);

	/// Serializes editor metadata separately from runtime resources.
	void metadata_json(Buffer &output
		, u32 resource_version
		, const char *source_path
		, const HashMap<DynamicString, u32> &dependencies
		, const DynamicString &library
		, const Vector<ShaderDefinitionMetadata> &shaders
		, const Vector<ShaderVariantMetadata> &variants
		);
	/// Clears cached shader metadata used by material compilation.
	void clear_metadata_cache();

	/// Compiles a @a shader variant and writes it to @a fb. The shader must be defined inside @a
	/// shader_library. If @a shader_library is empty it tries to find a suitable one in the source
	/// directories and returns it via @a shader_library itself.
	s32 compile_variant(bool &has_code
		, FileBuffer &fb
		, Vector<UniformMetadata> *uniform_meta
		, DynamicString &shader_library
		, StringId32 &shader_id
		, StringView &shader
		, Vector<StringView> &defines
		, CompileOptions &opts
		, Vector<SamplerMetadata> *sampler_meta = NULL
		);

} // namespace shader_compiler
#endif // if CROWN_CAN_COMPILE

} // namespace crown
