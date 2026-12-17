/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"
#include "core/containers/hash_map.inl"
#include "core/containers/hash_set.inl"
#include "core/containers/vector.inl"
#include "core/filesystem/file_buffer.inl"
#include "core/filesystem/file_memory.inl"
#include "core/filesystem/filesystem.h"
#include "core/json/json.h"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/math/constants.h"
#include "core/memory/allocator.h"
#include "core/memory/temp_allocator.inl"
#include "core/option.inl"
#include "core/process.h"
#include "core/profiler.inl"
#include "core/strings/dynamic_string.inl"
#include "core/strings/line_reader.inl"
#include "core/strings/string_id.inl"
#include "core/strings/string_stream.inl"
#include "core/thread/scoped_mutex.inl"
#include "core/thread/task_manager.h"
#include "device/device.h"
#include "device/log.h"
#include "resource/compile_options.inl"
#include "resource/data_compiler.h"
#include "resource/expression_language.inl"
#include "resource/resource_manager.h"
#include "resource/shader_resource.h"
#include "world/shader_manager.h"
#include <algorithm> // std::sort
#include <ctype.h>   // isalnum, isalpha, isdigit
#include <float.h>   // FLT_MAX
#include <stdlib.h>  // strtoull
#include <string.h>

LOG_SYSTEM(SHADER_RESOURCE, "shader_resource")

namespace crown
{
namespace shader_resource_internal
{
	void online(StringId64 id, ResourceManager &rm)
	{
		device()->_shader_manager->online(id, rm);
	}

	void offline(StringId64 id, ResourceManager &rm)
	{
		device()->_shader_manager->offline(id, rm);
	}

} // namespace shader_resource_internal

#if CROWN_CAN_COMPILE
UniformMetadata::UniformMetadata(Allocator &a)
	: type(UniformType::COUNT)
	, val(VECTOR4_ZERO)
	, min({ -FLT_MAX, -FLT_MAX, -FLT_MAX, -FLT_MAX })
	, max({ FLT_MAX, FLT_MAX, FLT_MAX, FLT_MAX })
	, label(a)
	, tooltip(a)
	, editor(UniformEditor::COUNT)
{
	name[0] = '\0';
}

ShaderDefineMetadata::ShaderDefineMetadata(Allocator &a)
	: name(a)
	, label(a)
	, tooltip(a)
{
}

ShaderDefinitionMetadata::ShaderDefinitionMetadata(Allocator &a)
	: name(a)
	, defines(a)
{
}

SamplerMetadata::SamplerMetadata(Allocator &a)
	: name(0)
	, state(0)
	, stage(0)
	, has_metadata(false)
	, label(a)
	, tooltip(a)
{
	uniform_name[0] = '\0';
}

ShaderVariantMetadata::ShaderVariantMetadata(Allocator &a)
	: shader(a)
	, defines(a)
	, uniforms(a)
	, samplers(a)
{
}

namespace shader_resource_internal
{
	static const char *shaderc_paths[] =
	{
		EXE_PATH("shaderc"),
#if CROWN_DEBUG
		EXE_PATH("shaderc-debug")
#elif CROWN_DEVELOPMENT
		EXE_PATH("shaderc-development")
#else
		EXE_PATH("shaderc-release")
#endif
	};

	struct ShadercTarget
	{
		const char *platform;
		const char *profile;
		ShaderBackend::Enum backend;
	};

	static const ShadercTarget default_shaderc_target[] =
	{
		{ "android", "300_es", ShaderBackend::ESSL  }, // Platform::ANDROID
		{ "android", "300_es", ShaderBackend::ESSL  }, // Platform::ANDROID_ARM64
		{ "asm.js",  "300_es", ShaderBackend::ESSL  }, // Platform::HTML5
		{ "asm.js",  "300_es", ShaderBackend::ESSL  }, // Platform::HTML5_WASM64
		{ "linux",   "spirv",  ShaderBackend::SPIRV }, // Platform::LINUX
		{ "windows", "s_4_0",  ShaderBackend::HLSL  }  // Platform::WINDOWS
	};
	CE_STATIC_ASSERT(countof(default_shaderc_target) == Platform::COUNT);

	static const ShadercTarget linux_shaderc_targets[] =
	{
		{ "linux", "spirv", ShaderBackend::SPIRV },
		{ "linux", "150",   ShaderBackend::GLSL  }
	};
	CE_STATIC_ASSERT(countof(linux_shaderc_targets) <= ShaderBackend::COUNT);

	struct ShadercTargetList
	{
		const ShadercTarget *targets;
		u32 count;
	};

	static ShadercTargetList shaderc_targets(Platform::Enum platform)
	{
		if (platform == Platform::LINUX)
			return { linux_shaderc_targets, countof(linux_shaderc_targets) };

		return { &default_shaderc_target[platform], 1 };
	}

	struct ShadercFlags
	{
		enum Enum
		{
			PREPROCESS   = (1 << 0), ///< Preprocess only.
			KEEPCOMMENTS = (1 << 1), ///< Do not discard comments.
		};
	};

	struct DepthFunc
	{
		enum Enum
		{
			LESS,
			LEQUAL,
			EQUAL,
			GEQUAL,
			GREATER,
			NOTEQUAL,
			NEVER,
			ALWAYS,

			COUNT
		};
	};

	struct BlendFunc
	{
		enum Enum
		{
			ZERO,
			ONE,
			SRC_COLOR,
			INV_SRC_COLOR,
			SRC_ALPHA,
			INV_SRC_ALPHA,
			DST_ALPHA,
			INV_DST_ALPHA,
			DST_COLOR,
			INV_DST_COLOR,
			SRC_ALPHA_SAT,
			FACTOR,
			INV_FACTOR,

			COUNT
		};
	};

	struct BlendEquation
	{
		enum Enum
		{
			ADD,
			SUB,
			REVSUB,
			MIN,
			MAX,

			COUNT
		};
	};

	struct CullMode
	{
		enum Enum
		{
			CW,
			CCW,
			NONE,

			COUNT
		};
	};

	struct PrimitiveType
	{
		enum Enum
		{
			PT_TRIANGLES,
			PT_TRISTRIP,
			PT_LINES,
			PT_LINESTRIP,
			PT_POINTS,

			COUNT
		};
	};

	struct SamplerFilter
	{
		enum Enum
		{
			POINT,
			ANISOTROPIC,

			COUNT
		};
	};

	struct SamplerWrap
	{
		enum Enum
		{
			MIRROR,
			CLAMP,
			BORDER,

			COUNT
		};
	};

	struct StencilFunc
	{
		enum Enum
		{
			LESS,
			LEQUAL,
			EQUAL,
			GEQUAL,
			GREATER,
			NOTEQUAL,
			NEVER,
			ALWAYS,

			COUNT
		};
	};

	struct StencilOp
	{
		enum Enum
		{
			ZERO,
			KEEP,
			REPLACE,
			INCR,
			INCRSAT,
			DECR,
			DECRSAT,
			INVERT,

			COUNT
		};
	};

	static const struct
	{
		const char *name;
		DepthFunc::Enum value;
	} _depth_test_map[] =
	{
		{ "less",     DepthFunc::LESS     },
		{ "lequal",   DepthFunc::LEQUAL   },
		{ "equal",    DepthFunc::EQUAL    },
		{ "gequal",   DepthFunc::GEQUAL   },
		{ "greater",  DepthFunc::GREATER  },
		{ "notequal", DepthFunc::NOTEQUAL },
		{ "never",    DepthFunc::NEVER    },
		{ "always",   DepthFunc::ALWAYS   }
	};
	CE_STATIC_ASSERT(countof(_depth_test_map) == DepthFunc::COUNT);

	static const struct
	{
		const char *name;
		BlendFunc::Enum value;
	} _blend_func_map[] =
	{
		{ "zero",          BlendFunc::ZERO          },
		{ "one",           BlendFunc::ONE           },
		{ "src_color",     BlendFunc::SRC_COLOR     },
		{ "inv_src_color", BlendFunc::INV_SRC_COLOR },
		{ "src_alpha",     BlendFunc::SRC_ALPHA     },
		{ "inv_src_alpha", BlendFunc::INV_SRC_ALPHA },
		{ "dst_alpha",     BlendFunc::DST_ALPHA     },
		{ "inv_dst_alpha", BlendFunc::INV_DST_ALPHA },
		{ "dst_color",     BlendFunc::DST_COLOR     },
		{ "inv_dst_color", BlendFunc::INV_DST_COLOR },
		{ "src_alpha_sat", BlendFunc::SRC_ALPHA_SAT },
		{ "factor",        BlendFunc::FACTOR        },
		{ "inv_factor",    BlendFunc::INV_FACTOR    }
	};
	CE_STATIC_ASSERT(countof(_blend_func_map) == BlendFunc::COUNT);

	static const struct
	{
		const char *name;
		BlendEquation::Enum value;
	} _blend_equation_map[] =
	{
		{ "add",    BlendEquation::ADD    },
		{ "sub",    BlendEquation::SUB    },
		{ "revsub", BlendEquation::REVSUB },
		{ "min",    BlendEquation::MIN    },
		{ "max",    BlendEquation::MAX    }
	};
	CE_STATIC_ASSERT(countof(_blend_equation_map) == BlendEquation::COUNT);

	static const struct
	{
		const char *name;
		CullMode::Enum value;
	} _cull_mode_map[] =
	{
		{ "cw",   CullMode::CW   },
		{ "ccw",  CullMode::CCW  },
		{ "none", CullMode::NONE }
	};
	CE_STATIC_ASSERT(countof(_cull_mode_map) == CullMode::COUNT);

	static const struct
	{
		const char *name;
		PrimitiveType::Enum value;
	} _primitive_type_map[] =
	{
		{ "pt_triangles", PrimitiveType::PT_TRIANGLES },
		{ "pt_tristrip",  PrimitiveType::PT_TRISTRIP  },
		{ "pt_lines",     PrimitiveType::PT_LINES     },
		{ "pt_linestrip", PrimitiveType::PT_LINESTRIP },
		{ "pt_points",    PrimitiveType::PT_POINTS    }
	};
	CE_STATIC_ASSERT(countof(_primitive_type_map) == PrimitiveType::COUNT);

	static const struct
	{
		const char *name;
		SamplerFilter::Enum value;
	} _sampler_filter_map[] =
	{
		{ "point",       SamplerFilter::POINT       },
		{ "anisotropic", SamplerFilter::ANISOTROPIC }
	};
	CE_STATIC_ASSERT(countof(_sampler_filter_map) == SamplerFilter::COUNT);

	static const struct
	{
		const char *name;
		SamplerWrap::Enum value;
	} _sampler_wrap_map[] =
	{
		{ "mirror", SamplerWrap::MIRROR },
		{ "clamp",  SamplerWrap::CLAMP  },
		{ "border", SamplerWrap::BORDER }
	};
	CE_STATIC_ASSERT(countof(_sampler_wrap_map) == SamplerWrap::COUNT);

	static const struct
	{
		const char *name;
		StencilFunc::Enum value;
	} _stencil_test_map[] =
	{
		{ "less",     StencilFunc::LESS     },
		{ "lequal",   StencilFunc::LEQUAL   },
		{ "equal",    StencilFunc::EQUAL    },
		{ "gequal",   StencilFunc::GEQUAL   },
		{ "greater",  StencilFunc::GREATER  },
		{ "notequal", StencilFunc::NOTEQUAL },
		{ "never",    StencilFunc::NEVER    },
		{ "always",   StencilFunc::ALWAYS   }
	};
	CE_STATIC_ASSERT(countof(_stencil_test_map) == StencilFunc::COUNT);

	static const struct
	{
		const char *name;
		StencilOp::Enum value;
	} _stencil_op_map[] =
	{
		{ "zero",    StencilOp::ZERO    },
		{ "keep",    StencilOp::KEEP    },
		{ "replace", StencilOp::REPLACE },
		{ "incr",    StencilOp::INCR    },
		{ "incrsat", StencilOp::INCRSAT },
		{ "decr",    StencilOp::DECR    },
		{ "decrsat", StencilOp::DECRSAT },
		{ "invert",  StencilOp::INVERT  }
	};
	CE_STATIC_ASSERT(countof(_stencil_op_map) == StencilOp::COUNT);

	static const u64 _bgfx_depth_func_map[] =
	{
		BGFX_STATE_DEPTH_TEST_LESS,     // DepthFunc::LESS
		BGFX_STATE_DEPTH_TEST_LEQUAL,   // DepthFunc::LEQUAL
		BGFX_STATE_DEPTH_TEST_EQUAL,    // DepthFunc::EQUAL
		BGFX_STATE_DEPTH_TEST_GEQUAL,   // DepthFunc::GEQUAL
		BGFX_STATE_DEPTH_TEST_GREATER,  // DepthFunc::GREATER
		BGFX_STATE_DEPTH_TEST_NOTEQUAL, // DepthFunc::NOTEQUAL
		BGFX_STATE_DEPTH_TEST_NEVER,    // DepthFunc::NEVER
		BGFX_STATE_DEPTH_TEST_ALWAYS    // DepthFunc::ALWAYS
	};
	CE_STATIC_ASSERT(countof(_bgfx_depth_func_map) == DepthFunc::COUNT);

	static const u64 _bgfx_blend_func_map[] =
	{
		BGFX_STATE_BLEND_ZERO,          // BlendFunc::ZERO
		BGFX_STATE_BLEND_ONE,           // BlendFunc::ONE
		BGFX_STATE_BLEND_SRC_COLOR,     // BlendFunc::SRC_COLOR
		BGFX_STATE_BLEND_INV_SRC_COLOR, // BlendFunc::INV_SRC_COLOR
		BGFX_STATE_BLEND_SRC_ALPHA,     // BlendFunc::SRC_ALPHA
		BGFX_STATE_BLEND_INV_SRC_ALPHA, // BlendFunc::INV_SRC_ALPHA
		BGFX_STATE_BLEND_DST_ALPHA,     // BlendFunc::DST_ALPHA
		BGFX_STATE_BLEND_INV_DST_ALPHA, // BlendFunc::INV_DST_ALPHA
		BGFX_STATE_BLEND_DST_COLOR,     // BlendFunc::DST_COLOR
		BGFX_STATE_BLEND_INV_DST_COLOR, // BlendFunc::INV_DST_COLOR
		BGFX_STATE_BLEND_SRC_ALPHA_SAT, // BlendFunc::SRC_ALPHA_SAT
		BGFX_STATE_BLEND_FACTOR,        // BlendFunc::FACTOR
		BGFX_STATE_BLEND_INV_FACTOR     // BlendFunc::INV_FACTOR
	};
	CE_STATIC_ASSERT(countof(_bgfx_blend_func_map) == BlendFunc::COUNT);

	static const u64 _bgfx_blend_equation_map[] =
	{
		BGFX_STATE_BLEND_EQUATION_ADD,    // BlendEquation::ADD
		BGFX_STATE_BLEND_EQUATION_SUB,    // BlendEquation::SUB
		BGFX_STATE_BLEND_EQUATION_REVSUB, // BlendEquation::REVSUB
		BGFX_STATE_BLEND_EQUATION_MIN,    // BlendEquation::MIN
		BGFX_STATE_BLEND_EQUATION_MAX     // BlendEquation::MAX
	};
	CE_STATIC_ASSERT(countof(_bgfx_blend_equation_map) == BlendEquation::COUNT);

	static const u64 _bgfx_cull_mode_map[] =
	{
		BGFX_STATE_CULL_CW,  // CullMode::CW
		BGFX_STATE_CULL_CCW, // CullMode::CCW
		0                    // CullMode::NONE
	};
	CE_STATIC_ASSERT(countof(_bgfx_cull_mode_map) == CullMode::COUNT);

	static const u64 _bgfx_primitive_type_map[] =
	{
		0,                       // PrimitiveType::PT_TRIANGLES
		BGFX_STATE_PT_TRISTRIP,  // PrimitiveType::PT_TRISTRIP
		BGFX_STATE_PT_LINES,     // PrimitiveType::PT_LINES
		BGFX_STATE_PT_LINESTRIP, // PrimitiveType::PT_LINESTRIP
		BGFX_STATE_PT_POINTS     // PrimitiveType::PT_POINTS
	};
	CE_STATIC_ASSERT(countof(_bgfx_primitive_type_map) == PrimitiveType::COUNT);

	static const u32 _bgfx_sampler_filter_min_map[] =
	{
		BGFX_SAMPLER_MIN_POINT,      // SamplerFilter::POINT
		BGFX_SAMPLER_MIN_ANISOTROPIC // SamplerFilter::ANISOTROPIC
	};
	CE_STATIC_ASSERT(countof(_bgfx_sampler_filter_min_map) == SamplerFilter::COUNT);

	static const u32 _bgfx_sampler_filter_mag_map[] =
	{
		BGFX_SAMPLER_MAG_POINT,      // SamplerFilter::POINT
		BGFX_SAMPLER_MAG_ANISOTROPIC // SamplerFilter::ANISOTROPIC
	};
	CE_STATIC_ASSERT(countof(_bgfx_sampler_filter_mag_map) == SamplerFilter::COUNT);

	static const u32 _bgfx_sampler_wrap_u_map[] =
	{
		BGFX_SAMPLER_U_MIRROR, // SamplerWrap::MIRROR
		BGFX_SAMPLER_U_CLAMP,  // SamplerWrap::CLAMP
		BGFX_SAMPLER_U_BORDER  // SamplerWrap::BORDER
	};
	CE_STATIC_ASSERT(countof(_bgfx_sampler_wrap_u_map) == SamplerWrap::COUNT);

	static const u32 _bgfx_sampler_wrap_v_map[] =
	{
		BGFX_SAMPLER_V_MIRROR, // SamplerWrap::MIRROR
		BGFX_SAMPLER_V_CLAMP,  // SamplerWrap::CLAMP
		BGFX_SAMPLER_V_BORDER  // SamplerWrap::BORDER
	};
	CE_STATIC_ASSERT(countof(_bgfx_sampler_wrap_v_map) == SamplerWrap::COUNT);

	static const u32 _bgfx_sampler_wrap_w_map[] =
	{
		BGFX_SAMPLER_W_MIRROR, // SamplerWrap::MIRROR
		BGFX_SAMPLER_W_CLAMP,  // SamplerWrap::CLAMP
		BGFX_SAMPLER_W_BORDER  // SamplerWrap::BORDER
	};
	CE_STATIC_ASSERT(countof(_bgfx_sampler_wrap_w_map) == SamplerWrap::COUNT);

	static const u32 _bgfx_stencil_func_map[] =
	{
		BGFX_STENCIL_TEST_LESS,     // StencilFunc::LESS
		BGFX_STENCIL_TEST_LEQUAL,   // StencilFunc::LEQUAL
		BGFX_STENCIL_TEST_EQUAL,    // StencilFunc::EQUAL
		BGFX_STENCIL_TEST_GEQUAL,   // StencilFunc::GEQUAL
		BGFX_STENCIL_TEST_GREATER,  // StencilFunc::GREATER
		BGFX_STENCIL_TEST_NOTEQUAL, // StencilFunc::NOTEQUAL
		BGFX_STENCIL_TEST_NEVER,    // StencilFunc::NEVER
		BGFX_STENCIL_TEST_ALWAYS    // StencilFunc::ALWAYS
	};
	CE_STATIC_ASSERT(countof(_bgfx_stencil_func_map) == StencilFunc::COUNT);

	static const u32 _bgfx_stencil_fail_op_map[] =
	{
		BGFX_STENCIL_OP_FAIL_S_ZERO,    // StencilOp::ZERO
		BGFX_STENCIL_OP_FAIL_S_KEEP,    // StencilOp::KEEP
		BGFX_STENCIL_OP_FAIL_S_REPLACE, // StencilOp::REPLACE
		BGFX_STENCIL_OP_FAIL_S_INCR,    // StencilOp::INCR
		BGFX_STENCIL_OP_FAIL_S_INCRSAT, // StencilOp::INCRSAT
		BGFX_STENCIL_OP_FAIL_S_DECR,    // StencilOp::DECR
		BGFX_STENCIL_OP_FAIL_S_DECRSAT, // StencilOp::DECRSAT
		BGFX_STENCIL_OP_FAIL_S_INVERT,  // StencilOp::INVERT
	};
	CE_STATIC_ASSERT(countof(_bgfx_stencil_fail_op_map) == StencilOp::COUNT);

	static const u32 _bgfx_stencil_depth_fail_op_map[] =
	{
		BGFX_STENCIL_OP_FAIL_Z_ZERO,    // StencilOp::ZERO
		BGFX_STENCIL_OP_FAIL_Z_KEEP,    // StencilOp::KEEP
		BGFX_STENCIL_OP_FAIL_Z_REPLACE, // StencilOp::REPLACE
		BGFX_STENCIL_OP_FAIL_Z_INCR,    // StencilOp::INCR
		BGFX_STENCIL_OP_FAIL_Z_INCRSAT, // StencilOp::INCRSAT
		BGFX_STENCIL_OP_FAIL_Z_DECR,    // StencilOp::DECR
		BGFX_STENCIL_OP_FAIL_Z_DECRSAT, // StencilOp::DECRSAT
		BGFX_STENCIL_OP_FAIL_Z_INVERT,  // StencilOp::INVERT
	};
	CE_STATIC_ASSERT(countof(_bgfx_stencil_depth_fail_op_map) == StencilOp::COUNT);

	static const u32 _bgfx_stencil_depth_pass_op_map[] =
	{
		BGFX_STENCIL_OP_PASS_Z_ZERO,    // StencilOp::ZERO
		BGFX_STENCIL_OP_PASS_Z_KEEP,    // StencilOp::KEEP
		BGFX_STENCIL_OP_PASS_Z_REPLACE, // StencilOp::REPLACE
		BGFX_STENCIL_OP_PASS_Z_INCR,    // StencilOp::INCR
		BGFX_STENCIL_OP_PASS_Z_INCRSAT, // StencilOp::INCRSAT
		BGFX_STENCIL_OP_PASS_Z_DECR,    // StencilOp::DECR
		BGFX_STENCIL_OP_PASS_Z_DECRSAT, // StencilOp::DECRSAT
		BGFX_STENCIL_OP_PASS_Z_INVERT,  // StencilOp::INVERT
	};
	CE_STATIC_ASSERT(countof(_bgfx_stencil_depth_pass_op_map) == StencilOp::COUNT);

	static DepthFunc::Enum name_to_depth_func(const char *name)
	{
		for (u32 i = 0; i < countof(_depth_test_map); ++i) {
			if (strcmp(name, _depth_test_map[i].name) == 0)
				return _depth_test_map[i].value;
		}

		return DepthFunc::COUNT;
	}

	static BlendFunc::Enum name_to_blend_func(const char *name)
	{
		for (u32 i = 0; i < countof(_blend_func_map); ++i) {
			if (strcmp(name, _blend_func_map[i].name) == 0)
				return _blend_func_map[i].value;
		}

		return BlendFunc::COUNT;
	}

	static BlendEquation::Enum name_to_blend_equation(const char *name)
	{
		for (u32 i = 0; i < countof(_blend_equation_map); ++i) {
			if (strcmp(name, _blend_equation_map[i].name) == 0)
				return _blend_equation_map[i].value;
		}

		return BlendEquation::COUNT;
	}

	static CullMode::Enum name_to_cull_mode(const char *name)
	{
		for (u32 i = 0; i < countof(_cull_mode_map); ++i) {
			if (strcmp(name, _cull_mode_map[i].name) == 0)
				return _cull_mode_map[i].value;
		}

		return CullMode::COUNT;
	}

	static PrimitiveType::Enum name_to_primitive_type(const char *name)
	{
		for (u32 i = 0; i < countof(_primitive_type_map); ++i) {
			if (strcmp(name, _primitive_type_map[i].name) == 0)
				return _primitive_type_map[i].value;
		}

		return PrimitiveType::COUNT;
	}

	static SamplerFilter::Enum name_to_sampler_filter(const char *name)
	{
		for (u32 i = 0; i < countof(_sampler_filter_map); ++i) {
			if (strcmp(name, _sampler_filter_map[i].name) == 0)
				return _sampler_filter_map[i].value;
		}

		return SamplerFilter::COUNT;
	}

	static SamplerWrap::Enum name_to_sampler_wrap(const char *name)
	{
		for (u32 i = 0; i < countof(_sampler_wrap_map); ++i) {
			if (strcmp(name, _sampler_wrap_map[i].name) == 0)
				return _sampler_wrap_map[i].value;
		}

		return SamplerWrap::COUNT;
	}

	static StencilFunc::Enum name_to_stencil_func(const char *name)
	{
		for (u32 i = 0; i < countof(_stencil_test_map); ++i) {
			if (strcmp(name, _stencil_test_map[i].name) == 0)
				return _stencil_test_map[i].value;
		}

		return StencilFunc::COUNT;
	}

	static StencilOp::Enum name_to_stencil_op(const char *name)
	{
		for (u32 i = 0; i < countof(_stencil_op_map); ++i) {
			if (strcmp(name, _stencil_op_map[i].name) == 0)
				return _stencil_op_map[i].value;
		}

		return StencilOp::COUNT;
	}

	struct FunctionOp
	{
		enum Enum
		{
			OP_LOGIC_AND,
			OP_LOGIC_OR,
			OP_LOGIC_NOT,
			OP_DEFINED,

			COUNT
		};
	};

	const char *function_names[] =
	{
		"&&",
		"||",
		"!",
		"defined"
	};
	CE_STATIC_ASSERT(countof(function_names) == FunctionOp::COUNT);

	expression_language::Function function_values[] =
	{
		{ FunctionOp::OP_LOGIC_AND,  5, 2 },
		{ FunctionOp::OP_LOGIC_OR,   4, 2 },
		{ FunctionOp::OP_LOGIC_NOT, 16, 1 },
		{ FunctionOp::OP_DEFINED,   17, 1 }
	};
	CE_STATIC_ASSERT(countof(function_values) == FunctionOp::COUNT);

	static s32 run_shaderc(Process &pr
		, CompileOptions &opts
		, const ShadercTarget &target
		, const char *infile
		, const char *outfile
		, const char *varying
		, const char *type
		, const Vector<DynamicString> &defines
		, const u32 flags = 0
		)
	{
		Array<const char *> argv(default_allocator());

		const char *shaderc = opts.exe_path(shaderc_paths, countof(shaderc_paths));
		RETURN_IF_FALSE(SHADER_RESOURCE, shaderc != NULL, opts, "shaderc not found");

		array::push_back(argv, shaderc);
		array::push_back(argv, (const char *)"-f");
		array::push_back(argv, infile);
		array::push_back(argv, (const char *)"-o");
		array::push_back(argv, outfile);
		array::push_back(argv, (const char *)"--varyingdef");
		array::push_back(argv, varying);
		array::push_back(argv, (const char *)"--type");
		array::push_back(argv, type);
		array::push_back(argv, (const char *)"--platform");
		array::push_back(argv, target.platform);
		if (flags & ShadercFlags::PREPROCESS)
			array::push_back(argv, (const char *)"--preprocess");
		if (flags & ShadercFlags::KEEPCOMMENTS)
			array::push_back(argv, (const char *)"--keepcomments");

		StringStream defines_string(default_allocator());
		for (u32 i = 0; i < vector::size(defines); ++i)
			defines_string << defines[i].c_str() << ";";

		if (array::size(defines_string) > 0) {
			array::push_back(argv, (const char *)"--define");
			array::push_back(argv, string_stream::c_str(defines_string));
		}

		array::push_back(argv, (const char *)"--profile");
		array::push_back(argv, target.profile);

		array::push_back(argv, (const char *)NULL);
		return pr.spawn(array::begin(argv), CROWN_PROCESS_STDOUT_PIPE | CROWN_PROCESS_STDERR_MERGE);
	}

	static void wait_shaderc_process(CompileOptions &opts, Process &pr)
	{
		if (!pr.spawned())
			return;

		// Drain output before wait() when abandoning overlapping shaderc work.
		TempAllocator4096 ta;
		StringStream output(ta);
		opts.read_output(output, pr);
		pr.wait();
	}

	static void wait_shaderc_processes(CompileOptions &opts, Process *pr_vert, Process *pr_frag, u32 count)
	{
		for (u32 i = 0; i < count; ++i) {
			wait_shaderc_process(opts, pr_vert[i]);
			wait_shaderc_process(opts, pr_frag[i]);
		}
	}

	struct RenderState
	{
		ALLOCATOR_AWARE;

		struct State
		{
			Option<bool> _rgb_write_enable;
			Option<bool> _alpha_write_enable;
			Option<bool> _depth_write_enable;
			Option<bool> _depth_enable;
			Option<bool> _blend_enable;
			Option<DepthFunc::Enum> _depth_func;
			Option<BlendFunc::Enum> _blend_src;
			Option<BlendFunc::Enum> _blend_dst;
			Option<BlendEquation::Enum> _blend_equation;
			Option<CullMode::Enum> _cull_mode;
			Option<PrimitiveType::Enum> _primitive_type;
			Option<bool> _stencil_enable;
			// Stencil front.
			Option<StencilFunc::Enum> _stencil_func;
			Option<u8> _stencil_ref;
			Option<u8> _stencil_mask;
			Option<StencilOp::Enum> _stencil_fail;
			Option<StencilOp::Enum> _stencil_depth_fail;
			Option<StencilOp::Enum> _stencil_depth_pass;
			// Stencil back.
			Option<StencilFunc::Enum> _stencil_func_back;
			Option<u8> _stencil_ref_back;
			Option<u8> _stencil_mask_back;
			Option<StencilOp::Enum> _stencil_fail_back;
			Option<StencilOp::Enum> _stencil_depth_fail_back;
			Option<StencilOp::Enum> _stencil_depth_pass_back;

			void dump()
			{
				logi(SHADER_RESOURCE, "rgb_write_enable %d", _rgb_write_enable.value());
				logi(SHADER_RESOURCE, "alpha_write_enable %d", _alpha_write_enable.value());
				logi(SHADER_RESOURCE, "depth_write_enable %d", _depth_write_enable.value());
				logi(SHADER_RESOURCE, "depth_enable %d", _depth_enable.value());
				logi(SHADER_RESOURCE, "blend_enable %d", _blend_enable.value());
				logi(SHADER_RESOURCE, "depth_func %d", _depth_func.value());
				logi(SHADER_RESOURCE, "blend_src %d", _blend_src.value());
				logi(SHADER_RESOURCE, "blend_dst %d", _blend_dst.value());
				logi(SHADER_RESOURCE, "blend_equation %d", _blend_equation.value());
				logi(SHADER_RESOURCE, "cull_mode %d", _cull_mode.value());
				logi(SHADER_RESOURCE, "primitive_type %d", _primitive_type.value());
				logi(SHADER_RESOURCE, "stencil_enable %d", _stencil_enable.value());
				logi(SHADER_RESOURCE, "stencil_func %d", _stencil_func.value());
				logi(SHADER_RESOURCE, "stencil_ref 0x%.2x", _stencil_ref.value());
				logi(SHADER_RESOURCE, "stencil_mask 0x%.2x", _stencil_mask.value());
				logi(SHADER_RESOURCE, "stencil_fail %d", _stencil_fail.value());
				logi(SHADER_RESOURCE, "stencil_depth_fail %d", _stencil_depth_fail.value());
				logi(SHADER_RESOURCE, "stencil_depth_pass %d", _stencil_depth_pass.value());
				logi(SHADER_RESOURCE, "stencil_func_back %d", _stencil_func_back.value());
				logi(SHADER_RESOURCE, "stencil_ref_back 0x%.2x", _stencil_ref_back.value());
				logi(SHADER_RESOURCE, "stencil_mask_back 0x%.2x", _stencil_mask_back.value());
				logi(SHADER_RESOURCE, "stencil_fail_back %d", _stencil_fail_back.value());
				logi(SHADER_RESOURCE, "stencil_depth_fail_back %d", _stencil_depth_fail_back.value());
				logi(SHADER_RESOURCE, "stencil_depth_pass_back %d", _stencil_depth_pass_back.value());
			}

			State()
				: _rgb_write_enable(true)
				, _alpha_write_enable(true)
				, _depth_write_enable(true)
				, _depth_enable(true)
				, _blend_enable(false)
				, _depth_func(DepthFunc::LEQUAL)
				, _blend_src(BlendFunc::SRC_ALPHA)
				, _blend_dst(BlendFunc::INV_SRC_ALPHA)
				, _blend_equation(BlendEquation::ADD)
				, _cull_mode(CullMode::CW)
				, _primitive_type(PrimitiveType::PT_TRIANGLES)
				, _stencil_enable(false)
				, _stencil_func(StencilFunc::ALWAYS)
				, _stencil_ref(0)
				, _stencil_mask(0xff)
				, _stencil_fail(StencilOp::KEEP)
				, _stencil_depth_fail(StencilOp::KEEP)
				, _stencil_depth_pass(StencilOp::KEEP)
				, _stencil_func_back(StencilFunc::ALWAYS)
				, _stencil_ref_back(0)
				, _stencil_mask_back(0xff)
				, _stencil_fail_back(StencilOp::KEEP)
				, _stencil_depth_fail_back(StencilOp::KEEP)
				, _stencil_depth_pass_back(StencilOp::KEEP)
			{
			}

			State(const State &other) = delete;

			State &operator=(const State &other) = delete;

			void overwrite_changed_properties(const State &other)
			{
				if (other._rgb_write_enable.has_changed())
					_rgb_write_enable.set_value(other._rgb_write_enable.value());
				if (other._alpha_write_enable.has_changed())
					_alpha_write_enable.set_value(other._alpha_write_enable.value());
				if (other._depth_write_enable.has_changed())
					_depth_write_enable.set_value(other._depth_write_enable.value());
				if (other._depth_enable.has_changed())
					_depth_enable.set_value(other._depth_enable.value());
				if (other._blend_enable.has_changed())
					_blend_enable.set_value(other._blend_enable.value());
				if (other._depth_func.has_changed())
					_depth_func.set_value(other._depth_func.value());
				if (other._blend_src.has_changed())
					_blend_src.set_value(other._blend_src.value());
				if (other._blend_dst.has_changed())
					_blend_dst.set_value(other._blend_dst.value());
				if (other._blend_equation.has_changed())
					_blend_equation.set_value(other._blend_equation.value());
				if (other._cull_mode.has_changed())
					_cull_mode.set_value(other._cull_mode.value());
				if (other._primitive_type.has_changed())
					_primitive_type.set_value(other._primitive_type.value());
				if (other._stencil_enable.has_changed())
					_stencil_enable.set_value(other._stencil_enable.value());
				if (other._stencil_func.has_changed())
					_stencil_func.set_value(other._stencil_func.value());
				if (other._stencil_ref.has_changed())
					_stencil_ref.set_value(other._stencil_ref.value());
				if (other._stencil_mask.has_changed())
					_stencil_mask.set_value(other._stencil_mask.value());
				if (other._stencil_fail.has_changed())
					_stencil_fail.set_value(other._stencil_fail.value());
				if (other._stencil_depth_fail.has_changed())
					_stencil_depth_fail.set_value(other._stencil_depth_fail.value());
				if (other._stencil_depth_pass.has_changed())
					_stencil_depth_pass.set_value(other._stencil_depth_pass.value());
				if (other._stencil_func_back.has_changed())
					_stencil_func_back.set_value(other._stencil_func_back.value());
				if (other._stencil_ref_back.has_changed())
					_stencil_ref_back.set_value(other._stencil_ref_back.value());
				if (other._stencil_mask_back.has_changed())
					_stencil_mask_back.set_value(other._stencil_mask_back.value());
				if (other._stencil_fail_back.has_changed())
					_stencil_fail_back.set_value(other._stencil_fail_back.value());
				if (other._stencil_depth_fail_back.has_changed())
					_stencil_depth_fail_back.set_value(other._stencil_depth_fail_back.value());
				if (other._stencil_depth_pass_back.has_changed())
					_stencil_depth_pass_back.set_value(other._stencil_depth_pass_back.value());
			}

			u64 encode() const
			{
				const u64 depth_func = _depth_enable.value()
					? _bgfx_depth_func_map[_depth_func.value()]
					: 0
					;
				const u64 blend_func = _blend_enable.value() && _blend_src.value() != BlendFunc::COUNT && _blend_dst.value() != BlendFunc::COUNT
					? BGFX_STATE_BLEND_FUNC(_bgfx_blend_func_map[_blend_src.value()], _bgfx_blend_func_map[_blend_dst.value()])
					: 0
					;
				const u64 blend_eq = _blend_enable.value() && _blend_equation.value() != BlendEquation::COUNT
					? BGFX_STATE_BLEND_EQUATION(_bgfx_blend_equation_map[_blend_equation.value()])
					: 0
					;
				const u64 cull_mode = _cull_mode.value() != CullMode::COUNT
					? _bgfx_cull_mode_map[_cull_mode.value()]
					: 0
					;
				const u64 primitive_type = _primitive_type.value() != PrimitiveType::COUNT
					? _bgfx_primitive_type_map[_primitive_type.value()]
					: 0
					;

				u64 state = 0;
				state |= _rgb_write_enable.value()   ? BGFX_STATE_WRITE_RGB : 0;
				state |= _alpha_write_enable.value() ? BGFX_STATE_WRITE_A   : 0;
				state |= _depth_write_enable.value() ? BGFX_STATE_WRITE_Z   : 0;
				state |= depth_func;
				state |= blend_func;
				state |= blend_eq;
				state |= cull_mode;
				state |= primitive_type;

				return state;
			}

			void encode_stencil(u32 &front, u32 &back) const
			{
				front = BGFX_STENCIL_NONE;
				back  = BGFX_STENCIL_NONE;

				if (!_stencil_enable.value())
					return;

				front |= _bgfx_stencil_func_map[_stencil_func.value()];
				front |= BGFX_STENCIL_FUNC_REF(_stencil_ref.value());
				front |= BGFX_STENCIL_FUNC_RMASK(_stencil_mask.value());
				front |= _bgfx_stencil_fail_op_map[_stencil_fail.value()];
				front |= _bgfx_stencil_depth_fail_op_map[_stencil_depth_fail.value()];
				front |= _bgfx_stencil_depth_pass_op_map[_stencil_depth_pass.value()];

				back |= _bgfx_stencil_func_map[_stencil_func_back.value()];
				back |= BGFX_STENCIL_FUNC_REF(_stencil_ref_back.value());
				back |= BGFX_STENCIL_FUNC_RMASK(_stencil_mask_back.value());
				back |= _bgfx_stencil_fail_op_map[_stencil_fail_back.value()];
				back |= _bgfx_stencil_depth_fail_op_map[_stencil_depth_fail_back.value()];
				back |= _bgfx_stencil_depth_pass_op_map[_stencil_depth_pass_back.value()];
			}
		};

		struct StateIndex
		{
			uintptr_t sort_key;
			u32 index;
		};

		DynamicString _inherit;
		Vector<DynamicString> _expressions;
		Array<State> _states;
		Array<StateIndex> _states_indices;

		explicit RenderState(Allocator &a)
			: _inherit(a)
			, _expressions(a)
			, _states(a)
			, _states_indices(a)
		{
		}

		void push_back_states(const DynamicString &expr, const RenderState::State &state, uintptr_t sort_key)
		{
			vector::push_back(_expressions, expr);
			u32 state_index = array::size(_states);
			array::push_back(_states, state);
			array::push_back(_states_indices, { sort_key, state_index });
			std::sort(array::begin(_states_indices)
				, array::end(_states_indices)
				, [](const StateIndex &a, const StateIndex &b) {
					return a.sort_key < b.sort_key;
				});
		}

		void push_back_states(const char *expr, const RenderState::State &state, uintptr_t sort_key)
		{
			DynamicString expr_str(default_allocator());
			expr_str = expr;
			push_back_states(expr_str, state, sort_key);
		}
	};

	struct SamplerState
	{
		SamplerFilter::Enum _filter_min;
		SamplerFilter::Enum _filter_mag;
		SamplerWrap::Enum _wrap_u;
		SamplerWrap::Enum _wrap_v;
		SamplerWrap::Enum _wrap_w;

		SamplerState()
		{
			reset();
		}

		void reset()
		{
			_filter_min = SamplerFilter::COUNT;
			_filter_mag = SamplerFilter::COUNT;
			_wrap_u = SamplerWrap::COUNT;
			_wrap_v = SamplerWrap::COUNT;
			_wrap_w = SamplerWrap::COUNT;
		}

		u32 encode() const
		{
			u32 state = 0;
			state |= _filter_min != SamplerFilter::COUNT ? _bgfx_sampler_filter_min_map[_filter_min] : 0;
			state |= _filter_mag != SamplerFilter::COUNT ? _bgfx_sampler_filter_mag_map[_filter_mag] : 0;
			state |= _wrap_u != SamplerWrap::COUNT ? _bgfx_sampler_wrap_u_map[_wrap_u] : 0;
			state |= _wrap_v != SamplerWrap::COUNT ? _bgfx_sampler_wrap_v_map[_wrap_v] : 0;
			state |= _wrap_w != SamplerWrap::COUNT ? _bgfx_sampler_wrap_w_map[_wrap_w] : 0;
			return state;
		}
	};

	static const char *CROWN_SAMPLER_STAGE_MARKER = "CROWN_SAMPLER_STAGE";

	static const char *_sampler_macros[] =
	{
		"SAMPLER2D",
		"ISAMPLER2D",
		"USAMPLER2D",
		"SAMPLER2DARRAY",
		"SAMPLER2DMS",
		"SAMPLER2DMSARRAY",
		"SAMPLER2DSHADOW",
		"SAMPLER2DARRAYSHADOW",
		"SAMPLER3D",
		"ISAMPLER3D",
		"USAMPLER3D",
		"SAMPLERCUBE",
		"SAMPLERCUBEARRAY",
		"SAMPLERCUBESHADOW"
	};

	static s32 parse_descriptions(DynamicString &label, DynamicString &tooltip, const JsonObject &object)
	{
		if (json_object::has(object, "label")) {
			RETURN_IF_ERROR(sjson::parse_string(label, object["label"]));
		}
		if (json_object::has(object, "tooltip")) {
			RETURN_IF_ERROR(sjson::parse_string(tooltip, object["tooltip"]));
		}
		return 0;
	}

	static s32 merge_description(DynamicString &value, const DynamicString &incoming, const char *field, const char *name, CompileOptions &opts)
	{
		RETURN_IF_FALSE(SHADER_RESOURCE, value.empty() || incoming.empty() || value == incoming
			, opts, "Conflicting %s for '%s'", field, name);
		if (value.empty())
			value = incoming;
		return 0;
	}

	static s32 inject_sampler_stage_comments(StringStream &ss, const char *src, CompileOptions &opts)
	{
		bool line_start = true;
		const char *p = src;

		while (*p != '\0') {
			// Skip preprocessor directives.
			if (line_start) {
				const char *directive = p;
				while (*directive == ' ' || *directive == '\t' || *directive == '\r')
					++directive;

				if (*directive == '#') {
					const char *line_begin = p;
					const char *end = NULL;

					for (;;) {
						const char *nl = strchr(line_begin, '\n');
						if (nl == NULL) {
							end = p + strlen32(p);
							break;
						}

						const char *last_non_space = NULL;
						for (const char *ch = line_begin; ch != nl; ++ch) {
							if (*ch != ' ' && *ch != '\t' && *ch != '\r')
								last_non_space = ch;
						}

						if (last_non_space != NULL && *last_non_space == '\\') {
							line_begin = nl + 1;
							continue;
						}

						end = nl + 1;
						break;
					}

					array::push(ss, p, u32(end - p));
					p = end;
					line_start = true;
					continue;
				}
			}

			// Skip line comments.
			if (p[0] == '/' && p[1] == '/') {
				const char *end = strnl(p);
				array::push(ss, p, u32(end - p));
				p = end;
				line_start = true;
				continue;
			}

			// Skip block comments.
			if (p[0] == '/' && p[1] == '*') {
				for (;;) {
					const char c = *p;
					array::push_back(ss, c);
					if (c == '\0')
						return 0;
					line_start = c == '\n'
						|| (line_start && (c == ' ' || c == '\t' || c == '\r'))
						;

					if (p[0] == '*' && p[1] == '/') {
						array::push_back(ss, '/');
						p += 2;
						break;
					}

					++p;
				}
				continue;
			}

			// Skip string and character literals.
			if (*p == '"' || *p == '\'') {
				const char quote = *p;
				array::push_back(ss, *p++);
				line_start = false;

				while (*p != '\0') {
					const char c = *p;
					array::push_back(ss, c);
					++p;

					if (c == '\\' && *p != '\0') {
						array::push_back(ss, *p++);
						continue;
					}

					if (c == quote)
						break;
				}
				continue;
			}

			// Annotate sampler declarations with texture stage markers.
			if (isalpha((unsigned char)*p) || *p == '_') {
				const char *identifier = p;
				do {
					++p;
				} while (isalnum((unsigned char)*p) || *p == '_');

				const u32 identifier_len = u32(p - identifier);
				bool sampler_macro = false;
				for (u32 i = 0; i < countof(_sampler_macros); ++i) {
					const u32 macro_len = strlen32(_sampler_macros[i]);
					if (macro_len == identifier_len && strncmp(identifier, _sampler_macros[i], macro_len) == 0) {
						sampler_macro = true;
						break;
					}
				}

				if (sampler_macro) {
					const char *q = skip_spaces(p);
					if (*q == '(') {
						q = skip_spaces(q + 1);
						RETURN_IF_FALSE(SHADER_RESOURCE, isalpha((unsigned char)*q) || *q == '_', opts, "Malformed sampler declaration");

						const char *name = q;
						do {
							++q;
						} while (isalnum((unsigned char)*q) || *q == '_');

						const u32 name_len = u32(q - name);
						q = skip_spaces(q);
						RETURN_IF_FALSE(SHADER_RESOURCE, *q == ',', opts, "Malformed sampler declaration");
						q = skip_spaces(q + 1);

						const char *stage_begin = q;
						RETURN_IF_FALSE(SHADER_RESOURCE, isdigit((unsigned char)*stage_begin), opts, "Expected integer sampler stage");
						char *stage_end = NULL;
						const u64 stage64 = strtoull(stage_begin, &stage_end, 10);
						RETURN_IF_FALSE(SHADER_RESOURCE, stage64 <= UINT32_MAX, opts, "Sampler stage out of range");
						const u32 stage = u32(stage64);
						q = skip_spaces(stage_end);
						RETURN_IF_FALSE(SHADER_RESOURCE, *q == ')', opts, "Malformed sampler declaration");

						array::push(ss, identifier, u32(q + 1 - identifier));
						ss << " /* " << CROWN_SAMPLER_STAGE_MARKER << " ";
						array::push(ss, name, name_len);
						ss << " " << stage;
						const char *comment = q + 1;
						while (*comment == ' ' || *comment == '\t') ++comment;
						if (*comment == ';') ++comment;
						while (*comment == ' ' || *comment == '\t') ++comment;
						if (comment[0] == '/' && comment[1] == '/') {
							const char *annotation = comment + 2;
							while (*annotation == ' ' || *annotation == '\t') ++annotation;
							if (*annotation == '{') {
								ss << ' ';
								const char *end = annotation;
								while (*end && *end != '\n' && *end != '\r') ++end;
								array::push(ss, annotation, u32(end - annotation));
							}
						}
						ss << " */";
						p = q + 1;
						line_start = false;
						continue;
					}
				}

				array::push(ss, identifier, u32(p - identifier));
				line_start = false;
				continue;
			}

			// Copy everything else verbatim.
			const char c = *p++;
			array::push_back(ss, c);
			line_start = c == '\n'
				|| (line_start && (c == ' ' || c == '\t' || c == '\r'))
				;
		}

		return 0;
	}

	static s32 parse_sampler_stage_markers(HashMap<DynamicString, SamplerMetadata> &stages, const Buffer &pp, CompileOptions &opts)
	{
		const char *p = array::begin(pp);
		const u32 prefix_len = strlen32(CROWN_SAMPLER_STAGE_MARKER);

		while ((p = strstr(p, CROWN_SAMPLER_STAGE_MARKER)) != NULL) {
			const char *name_begin = skip_spaces(p + prefix_len);
			RETURN_IF_FALSE(SHADER_RESOURCE, isalpha((unsigned char)*name_begin) || *name_begin == '_', opts, "Malformed sampler stage marker");

			const char *name_end = name_begin + 1;
			while (isalnum((unsigned char)*name_end) || *name_end == '_')
				++name_end;

			const char *stage_begin = skip_spaces(name_end);
			RETURN_IF_FALSE(SHADER_RESOURCE, isdigit((unsigned char)*stage_begin), opts, "Expected integer sampler stage");
			char *stage_end = NULL;
			const u64 stage64 = strtoull(stage_begin, &stage_end, 10);
			RETURN_IF_FALSE(SHADER_RESOURCE, stage64 <= UINT32_MAX, opts, "Sampler stage out of range");
			const u32 stage = u32(stage64);

			TempAllocator1024 ta;
			DynamicString key(ta);
			key.set(name_begin, u32(name_end - name_begin));
			SamplerMetadata metadata(default_allocator());
			metadata.stage = stage;
			const char *marker_end = strstr(stage_end, "*/");
			RETURN_IF_FALSE(SHADER_RESOURCE, marker_end != NULL, opts, "Malformed sampler stage marker");
			const char *annotation = skip_spaces(stage_end);
			if (annotation != marker_end) {
				metadata.has_metadata = true;
				JsonObject object(ta);
				RETURN_IF_ERROR(sjson::parse_object(object, annotation));
				RETURN_IF_FALSE(SHADER_RESOURCE, skip_spaces(object._end) == marker_end, opts, "Malformed sampler annotation marker");
				RETURN_IF_ERROR(parse_descriptions(metadata.label, metadata.tooltip, object));
			}

			if (hash_map::has(stages, key)) {
				const SamplerMetadata deffault(default_allocator());
				SamplerMetadata existing = hash_map::get(stages, key, deffault);
				metadata.has_metadata = metadata.has_metadata || existing.has_metadata;
				RETURN_IF_FALSE(SHADER_RESOURCE, existing.stage == stage
					, opts
					, "Sampler '%s' declared with conflicting texture stages: %u and %u"
					, key.c_str()
					, existing.stage
					, stage
					);
				s32 err = merge_description(metadata.label, existing.label, "label", key.c_str(), opts);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
				err = merge_description(metadata.tooltip, existing.tooltip, "tooltip", key.c_str(), opts);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
			}
			hash_map::set(stages, key, metadata);

			p = marker_end + 2;
		}

		return 0;
	}

	struct MetadataCacheEntry
	{
		ALLOCATOR_AWARE;

		DynamicString shader_library;
		Vector<DynamicString> dependencies;
		Vector<UniformMetadata> uniform_meta;
		Vector<SamplerMetadata> sampler_meta;

		explicit MetadataCacheEntry(Allocator &a)
			: shader_library(a)
			, dependencies(a)
			, uniform_meta(a)
			, sampler_meta(a)
		{
		}
	};

	typedef HashMap<DynamicString, MetadataCacheEntry> MetadataCache;
	typedef HashMap<DynamicString, DynamicString> ShaderLibraryCache;

	static MetadataCache *s_metadata_cache = NULL;
	static ShaderLibraryCache *s_shader_library_cache = NULL;
	static Mutex s_metadata_cache_mutex;

	static MetadataCache &metadata_cache()
	{
		if (s_metadata_cache == NULL)
			s_metadata_cache = CE_NEW(default_allocator(), MetadataCache)(default_allocator());

		return *s_metadata_cache;
	}

	static ShaderLibraryCache &shader_library_cache()
	{
		if (s_shader_library_cache == NULL)
			s_shader_library_cache = CE_NEW(default_allocator(), ShaderLibraryCache)(default_allocator());

		return *s_shader_library_cache;
	}

	static void metadata_cache_key(DynamicString &key
		, Platform::Enum platform
		, const DynamicString &shader_library
		, const DynamicString &shader
		, const Vector<DynamicString> &defines
		)
	{
		StringStream ss(default_allocator());
		ss << u32(platform) << "|";
		ss << shader_library.string_view() << "|";
		ss << shader.string_view();

		for (u32 i = 0; i < vector::size(defines); ++i)
			ss << "+" << defines[i].string_view();

		key = string_stream::c_str(ss);
	}

	static bool load_metadata_cache(const DynamicString &cache_key
		, CompileOptions &opts
		, DynamicString &shader_library
		, Vector<UniformMetadata> *uniform_meta
		, Vector<SamplerMetadata> *sampler_meta
		)
	{
		MetadataCacheEntry entry(default_allocator());
		{
			ScopedMutex sm(s_metadata_cache_mutex);
			if (!hash_map::has(metadata_cache(), cache_key))
				return false;

			const MetadataCacheEntry cached(default_allocator());
			entry = hash_map::get(metadata_cache(), cache_key, cached);
		}

		// Cache hits skip opts.read(), so replay source dependencies for invalidation.
		for (u32 i = 0; i < vector::size(entry.dependencies); ++i)
			opts.fake_read(entry.dependencies[i].c_str());

		shader_library = entry.shader_library;

		if (uniform_meta != NULL)
			*uniform_meta = entry.uniform_meta;

		if (sampler_meta != NULL)
			*sampler_meta = entry.sampler_meta;

		return true;
	}

	static void store_metadata_cache(const DynamicString &cache_key
		, const DynamicString &shader_library
		, const HashSet<DynamicString> &dependencies
		, const Vector<UniformMetadata> *uniform_meta
		, const Vector<SamplerMetadata> *sampler_meta
		)
	{
		MetadataCacheEntry entry(default_allocator());
		entry.shader_library = shader_library;

		auto cur = hash_set::begin(dependencies);
		auto end = hash_set::end(dependencies);
		for (; cur != end; ++cur) {
			HASH_SET_SKIP_HOLE(dependencies, cur);
			vector::push_back(entry.dependencies, *cur);
		}

		if (uniform_meta != NULL)
			entry.uniform_meta = *uniform_meta;

		if (sampler_meta != NULL)
			entry.sampler_meta = *sampler_meta;

		ScopedMutex sm(s_metadata_cache_mutex);
		if (hash_map::has(metadata_cache(), cache_key))
			return;

		hash_map::set(metadata_cache(), cache_key, entry);
	}

	static void cache_shader_library(const DynamicString &shader, const DynamicString &shader_library)
	{
		ScopedMutex sm(s_metadata_cache_mutex);
		if (!hash_map::has(shader_library_cache(), shader))
			hash_map::set(shader_library_cache(), shader, shader_library);
	}

	static bool load_shader_library_cache(DynamicString &shader_library, const DynamicString &shader)
	{
		ScopedMutex sm(s_metadata_cache_mutex);
		if (s_shader_library_cache == NULL || !hash_map::has(*s_shader_library_cache, shader))
			return false;

		const DynamicString empty(default_allocator());
		shader_library = hash_map::get(*s_shader_library_cache, shader, empty);
		return true;
	}

	struct BgfxShader
	{
		ALLOCATOR_AWARE;

		Vector<DynamicString> _includes;
		DynamicString _code;
		DynamicString _vs_code;
		DynamicString _fs_code;
		DynamicString _varying;
		DynamicString _vs_input_output;
		DynamicString _fs_input_output;
		HashMap<DynamicString, DynamicString> _samplers;

		explicit BgfxShader(Allocator &a)
			: _includes(a)
			, _code(a)
			, _vs_code(a)
			, _fs_code(a)
			, _varying(a)
			, _vs_input_output(a)
			, _fs_input_output(a)
			, _samplers(a)
		{
		}
	};

	struct ShaderPermutation
	{
		ALLOCATOR_AWARE;

		DynamicString _bgfx_shader;
		DynamicString _render_state;
		Vector<ShaderDefineMetadata> _defines;

		explicit ShaderPermutation(Allocator &a)
			: _bgfx_shader(a)
			, _render_state(a)
			, _defines(a)
		{
		}
	};

	struct StaticCompile
	{
		ALLOCATOR_AWARE;

		DynamicString _shader;
		Vector<DynamicString> _defines;

		explicit StaticCompile(Allocator &a)
			: _shader(a)
			, _defines(a)
		{
		}
	};

	struct ShaderTempFiles
	{
		CompileOptions &_opts;
		DynamicString _vs_path;
		DynamicString _fs_path;
		DynamicString _varying_path;
		DynamicString _vs_pp_path;
		DynamicString _fs_pp_path;
		DynamicString _vs_bin_path;
		DynamicString _fs_bin_path;

		explicit ShaderTempFiles(CompileOptions &opts)
			: _opts(opts)
			, _vs_path(default_allocator())
			, _fs_path(default_allocator())
			, _varying_path(default_allocator())
			, _vs_pp_path(default_allocator())
			, _fs_pp_path(default_allocator())
			, _vs_bin_path(default_allocator())
			, _fs_bin_path(default_allocator())
		{
			_opts.temporary_path(_vs_path, "vs.sc");
			_opts.temporary_path(_fs_path, "fs.sc");
			_opts.temporary_path(_varying_path, "varying.sc");
			_opts.temporary_path(_vs_pp_path, "vs_pp.sc");
			_opts.temporary_path(_fs_pp_path, "fs_pp.sc");
			_opts.temporary_path(_vs_bin_path, "vs.bin");
			_opts.temporary_path(_fs_bin_path, "fs.bin");
		}

		void delete_temp_files()
		{
			_opts.delete_file(_vs_path.c_str());
			_opts.delete_file(_fs_path.c_str());
			_opts.delete_file(_varying_path.c_str());
			_opts.delete_file(_vs_pp_path.c_str());
			_opts.delete_file(_fs_pp_path.c_str());
			_opts.delete_file(_vs_bin_path.c_str());
			_opts.delete_file(_fs_bin_path.c_str());
		}

		void delete_temp_files(DynamicString * const *vs_bin_paths, DynamicString * const *fs_bin_paths, u32 count)
		{
			for (u32 i = 1; i < count; ++i) {
				_opts.delete_file(vs_bin_paths[i]->c_str());
				_opts.delete_file(fs_bin_paths[i]->c_str());
			}

			delete_temp_files();
		}
	};

	struct ShaderCompiler;

	struct StaticCompileContext
	{
		ShaderCompiler *compiler;
		Buffer *variants;
		ShaderVariantMetadata *metadata;
		s32 *errors;
	};

	static void static_compile_sjson_error(const char *msg, void *user_data)
	{
		((CompileOptions *)user_data)->error(SHADER_RESOURCE, "%s", msg);
	}

	static void static_compile_items(void *items, u32 count, void *data);

	struct ShaderCompiler
	{
		CompileOptions &_opts;
		HashSet<DynamicString> _parsed_includes;
		HashMap<DynamicString, RenderState> _render_states;
		HashMap<DynamicString, SamplerState> _sampler_states;
		HashMap<DynamicString, BgfxShader> _bgfx_shaders;
		HashMap<DynamicString, ShaderPermutation> _shaders;
		Vector<StaticCompile> _static_compile;

		DynamicString _shader_library;

		bool has_shader(const StringView &shader_name)
		{
			TempAllocator256 ta;
			DynamicString str(ta);
			str = shader_name;
			return hash_map::has(_shaders, str);
		}

		explicit ShaderCompiler(CompileOptions &opts)
			: _opts(opts)
			, _parsed_includes(default_allocator())
			, _render_states(default_allocator())
			, _sampler_states(default_allocator())
			, _bgfx_shaders(default_allocator())
			, _shaders(default_allocator())
			, _static_compile(default_allocator())
			, _shader_library(default_allocator())
		{
		}

		void reset()
		{
			hash_set::clear(_parsed_includes);
			hash_map::clear(_render_states);
			hash_map::clear(_sampler_states);
			hash_map::clear(_bgfx_shaders);
			hash_map::clear(_shaders);
			vector::clear(_static_compile);
			_shader_library = "";
		}

		s32 parse(const char *path, bool is_include)
		{
			TempAllocator256 ta;
			DynamicString path_str(ta);
			path_str = path;

			if (!is_include) {
				const char *type = resource_type(path);
				if (type != NULL)
					_shader_library.set(path, u32(type - path - 1));
				else
					_shader_library = path;
			}

			if (hash_set::has(_parsed_includes, path_str))
				return 0;

			s32 err = parse(_opts.read(path), is_include);
			ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			hash_set::insert(_parsed_includes, path_str);
			return err;
		}

		s32 parse(Buffer buf, bool is_include)
		{
			TempAllocator4096 ta;
			JsonObject obj(ta);
			RETURN_IF_ERROR(sjson::parse(obj, buf));

			if (json_object::has(obj, "include")) {
				JsonArray arr(ta);
				RETURN_IF_ERROR(sjson::parse_array(arr, obj["include"]));

				for (u32 i = 0; i < array::size(arr); ++i) {
					DynamicString path(ta);
					RETURN_IF_ERROR(sjson::parse_string(path, arr[i]));
					s32 err = parse(path.c_str(), true);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				}
			}

			if (json_object::has(obj, "render_states")) {
				s32 err = parse_render_states(obj["render_states"]);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			}

			if (json_object::has(obj, "sampler_states")) {
				s32 err = parse_sampler_states(obj["sampler_states"]);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			}

			if (json_object::has(obj, "bgfx_shaders")) {
				s32 err = parse_bgfx_shaders(obj["bgfx_shaders"]);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			}

			if (!is_include) { // Do not merge shaders and static_compile entries.
				if (json_object::has(obj, "shaders")) {
					s32 err = parse_shaders(obj["shaders"]);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				}

				if (json_object::has(obj, "static_compile")) {
					s32 err = parse_static_compile(obj["static_compile"]);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				}
			}

			return 0;
		}

		s32 parse_states_compat(RenderState::State &state, JsonObject &obj)
		{
			// gui = {
			//   ...
			//   states = { <-- You are here.
			//   }
			// }
			// This function is for backwards compatibility only.
			// See: parse_states() and parse_conditional_states().

			TempAllocator4096 ta;
			const char *warn_msg = "RenderState properties are deprecated. Use 'states' object instead.";

			if (json_object::has(obj, "rgb_write_enable")) {
				logw(SHADER_RESOURCE, warn_msg);
				bool enable = RETURN_IF_ERROR(sjson::parse_bool(obj["rgb_write_enable"]));
				state._rgb_write_enable.set_value(enable);
			}

			if (json_object::has(obj, "alpha_write_enable")) {
				logw(SHADER_RESOURCE, warn_msg);
				bool enable = RETURN_IF_ERROR(sjson::parse_bool(obj["alpha_write_enable"]));
				state._alpha_write_enable.set_value(enable);
			}

			if (json_object::has(obj, "depth_write_enable")) {
				logw(SHADER_RESOURCE, warn_msg);
				bool enable = RETURN_IF_ERROR(sjson::parse_bool(obj["depth_write_enable"]));
				state._depth_write_enable.set_value(enable);
			}

			if (json_object::has(obj, "depth_enable")) {
				logw(SHADER_RESOURCE, warn_msg);
				bool enable = RETURN_IF_ERROR(sjson::parse_bool(obj["depth_enable"]));
				state._depth_enable.set_value(enable);
			}

			if (json_object::has(obj, "blend_enable")) {
				logw(SHADER_RESOURCE, warn_msg);
				bool enable = RETURN_IF_ERROR(sjson::parse_bool(obj["blend_enable"]));
				state._blend_enable.set_value(enable);
			}

			if (json_object::has(obj, "depth_func")) {
				logw(SHADER_RESOURCE, warn_msg);
				DynamicString depth_func(ta);
				RETURN_IF_ERROR(sjson::parse_string(depth_func, obj["depth_func"]));
				state._depth_func.set_value(name_to_depth_func(depth_func.c_str()));
				RETURN_IF_FALSE(SHADER_RESOURCE, state._depth_func.value() != DepthFunc::COUNT
					, _opts
					, "Unknown depth test: '%s'"
					, depth_func.c_str()
					);
			}

			if (json_object::has(obj, "blend_src")) {
				logw(SHADER_RESOURCE, warn_msg);
				DynamicString blend_src(ta);
				RETURN_IF_ERROR(sjson::parse_string(blend_src, obj["blend_src"]));
				state._blend_src.set_value(name_to_blend_func(blend_src.c_str()));
				RETURN_IF_FALSE(SHADER_RESOURCE, state._blend_src.value() != BlendFunc::COUNT
					, _opts
					, "Unknown blend function: '%s'"
					, blend_src.c_str()
					);
			}

			if (json_object::has(obj, "blend_dst")) {
				logw(SHADER_RESOURCE, warn_msg);
				DynamicString blend_dst(ta);
				RETURN_IF_ERROR(sjson::parse_string(blend_dst, obj["blend_dst"]));
				state._blend_dst.set_value(name_to_blend_func(blend_dst.c_str()));
				RETURN_IF_FALSE(SHADER_RESOURCE, state._blend_dst.value() != BlendFunc::COUNT
					, _opts
					, "Unknown blend function: '%s'"
					, blend_dst.c_str()
					);
			}

			if (json_object::has(obj, "blend_equation")) {
				logw(SHADER_RESOURCE, warn_msg);
				DynamicString blend_equation(ta);
				RETURN_IF_ERROR(sjson::parse_string(blend_equation, obj["blend_equation"]));
				state._blend_equation.set_value(name_to_blend_equation(blend_equation.c_str()));
				RETURN_IF_FALSE(SHADER_RESOURCE, state._blend_equation.value() != BlendEquation::COUNT
					, _opts
					, "Unknown blend equation: '%s'"
					, blend_equation.c_str()
					);
			}

			if (json_object::has(obj, "cull_mode")) {
				logw(SHADER_RESOURCE, warn_msg);
				DynamicString cull_mode(ta);
				RETURN_IF_ERROR(sjson::parse_string(cull_mode, obj["cull_mode"]));
				state._cull_mode.set_value(name_to_cull_mode(cull_mode.c_str()));
				RETURN_IF_FALSE(SHADER_RESOURCE, state._cull_mode.value() != CullMode::COUNT
					, _opts
					, "Unknown cull mode: '%s'"
					, cull_mode.c_str()
					);
			}

			if (json_object::has(obj, "primitive_type")) {
				logw(SHADER_RESOURCE, warn_msg);
				DynamicString primitive_type(ta);
				RETURN_IF_ERROR(sjson::parse_string(primitive_type, obj["primitive_type"]));
				state._primitive_type.set_value(name_to_primitive_type(primitive_type.c_str()));
				RETURN_IF_FALSE(SHADER_RESOURCE, state._primitive_type.value() != PrimitiveType::COUNT
					, _opts
					, "Unknown primitive type: '%s'"
					, primitive_type.c_str()
					);
			}

			return 0;
		}

		s32 parse_states(RenderState::State &state, const char *json)
		{
			// gui = {
			//   states = { <-- You are here.
			//   }
			//   ...
			// }
			//
			// Possible cases:
			// a) "some_expr" = { state_a = b, state_b = c, ... }
			//   Ignore, this is handled by parse_conditional_states().
			// b) state_x = y

			TempAllocator4096 ta;
			JsonObject states(ta);
			RETURN_IF_ERROR(sjson::parse_object(states, json));

			auto cur = json_object::begin(states);
			auto end = json_object::end(states);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(states, cur);

				// It must be a regular key/value state.
				if (cur->first == "rgb_write_enable") {
					bool enable = RETURN_IF_ERROR(sjson::parse_bool(states["rgb_write_enable"]));
					state._rgb_write_enable.set_value(enable);
				} else if (cur->first == "alpha_write_enable") {
					bool enable = RETURN_IF_ERROR(sjson::parse_bool(states["alpha_write_enable"]));
					state._alpha_write_enable.set_value(enable);
				} else if (cur->first == "depth_write_enable") {
					bool enable = RETURN_IF_ERROR(sjson::parse_bool(states["depth_write_enable"]));
					state._depth_write_enable.set_value(enable);
				} else if (cur->first == "depth_enable") {
					bool enable = RETURN_IF_ERROR(sjson::parse_bool(states["depth_enable"]));
					state._depth_enable.set_value(enable);
				} else if (cur->first == "blend_enable") {
					bool enable = RETURN_IF_ERROR(sjson::parse_bool(states["blend_enable"]));
					state._blend_enable.set_value(enable);
				} else if (cur->first == "depth_func") {
					DynamicString depth_func(ta);
					RETURN_IF_ERROR(sjson::parse_string(depth_func, states["depth_func"]));
					state._depth_func.set_value(name_to_depth_func(depth_func.c_str()));
					RETURN_IF_FALSE(SHADER_RESOURCE, state._depth_func.value() != DepthFunc::COUNT
						, _opts
						, "Unknown depth test: '%s'"
						, depth_func.c_str()
						);
				} else if (cur->first == "blend_src") {
					DynamicString blend_src(ta);
					RETURN_IF_ERROR(sjson::parse_string(blend_src, states["blend_src"]));
					state._blend_src.set_value(name_to_blend_func(blend_src.c_str()));
					RETURN_IF_FALSE(SHADER_RESOURCE, state._blend_src.value() != BlendFunc::COUNT
						, _opts
						, "Unknown blend function: '%s'"
						, blend_src.c_str()
						);
				} else if (cur->first == "blend_dst") {
					DynamicString blend_dst(ta);
					RETURN_IF_ERROR(sjson::parse_string(blend_dst, states["blend_dst"]));
					state._blend_dst.set_value(name_to_blend_func(blend_dst.c_str()));
					RETURN_IF_FALSE(SHADER_RESOURCE, state._blend_dst.value() != BlendFunc::COUNT
						, _opts
						, "Unknown blend function: '%s'"
						, blend_dst.c_str()
						);
				} else if (cur->first == "blend_equation") {
					DynamicString blend_equation(ta);
					RETURN_IF_ERROR(sjson::parse_string(blend_equation, states["blend_equation"]));
					state._blend_equation.set_value(name_to_blend_equation(blend_equation.c_str()));
					RETURN_IF_FALSE(SHADER_RESOURCE, state._blend_equation.value() != BlendEquation::COUNT
						, _opts
						, "Unknown blend equation: '%s'"
						, blend_equation.c_str()
						);
				} else if (cur->first == "cull_mode") {
					DynamicString cull_mode(ta);
					RETURN_IF_ERROR(sjson::parse_string(cull_mode, states["cull_mode"]));
					state._cull_mode.set_value(name_to_cull_mode(cull_mode.c_str()));
					RETURN_IF_FALSE(SHADER_RESOURCE, state._cull_mode.value() != CullMode::COUNT
						, _opts
						, "Unknown cull mode: '%s'"
						, cull_mode.c_str()
						);
				} else if (cur->first == "primitive_type") {
					DynamicString primitive_type(ta);
					RETURN_IF_ERROR(sjson::parse_string(primitive_type, states["primitive_type"]));
					state._primitive_type.set_value(name_to_primitive_type(primitive_type.c_str()));
					RETURN_IF_FALSE(SHADER_RESOURCE, state._primitive_type.value() != PrimitiveType::COUNT
						, _opts
						, "Unknown primitive type: '%s'"
						, primitive_type.c_str()
						);
				} else if (cur->first == "stencil_enable") {
					bool enable = RETURN_IF_ERROR(sjson::parse_bool(states["stencil_enable"]));
					state._stencil_enable.set_value(enable);
				} else if (cur->first == "stencil_func" || cur->first == "stencil_func_back") {
					DynamicString func(ta);
					RETURN_IF_ERROR(sjson::parse_string(func, states[cur->first]));
					StencilFunc::Enum sf = name_to_stencil_func(func.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, sf != StencilFunc::COUNT
						, _opts
						, "Unknown stencil test: '%s'"
						, func.c_str()
						);
					if (cur->first == "stencil_func")
						state._stencil_func.set_value(sf);
					else
						state._stencil_func_back.set_value(sf);
				} else if (cur->first == "stencil_ref"
					|| cur->first == "stencil_ref_back"
					|| cur->first == "stencil_mask"
					|| cur->first == "stencil_mask_back") {
					s64 value;
					DynamicString hexstr(ta);
					RETURN_IF_ERROR(sjson::parse_string(hexstr, states[cur->first]));
					int err = from_hex(value, hexstr.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, err == 0
						, _opts
						, "Failed to parse '%.*s'"
						, cur->first.length()
						, cur->first.data()
						);
					RETURN_IF_FALSE(SHADER_RESOURCE, value >= 0x00 && value <= 0xff
						, _opts
						, "'%.*s' must be in [0x00; 0xff] range"
						, cur->first.length()
						, cur->first.data()
						);
					if (cur->first == "stencil_ref")
						state._stencil_ref.set_value(u8(value));
					else if (cur->first == "stencil_ref_back")
						state._stencil_ref_back.set_value(u8(value));
					else if (cur->first == "stencil_mask")
						state._stencil_mask.set_value(u8(value));
					else
						state._stencil_mask_back.set_value(u8(value));
				} else if (cur->first == "stencil_fail"
					|| cur->first == "stencil_fail_back"
					|| cur->first == "stencil_depth_fail"
					|| cur->first == "stencil_depth_fail_back"
					|| cur->first == "stencil_depth_pass"
					|| cur->first == "stencil_depth_pass_back") {
					DynamicString op(ta);
					RETURN_IF_ERROR(sjson::parse_string(op, states[cur->first]));
					StencilOp::Enum so = name_to_stencil_op(op.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, so != StencilOp::COUNT
						, _opts
						, "Unknown stencil op: '%s'"
						, op.c_str()
						);
					if (cur->first == "stencil_fail")
						state._stencil_fail.set_value(so);
					else if (cur->first == "stencil_fail_back")
						state._stencil_fail_back.set_value(so);
					else if (cur->first == "stencil_depth_fail")
						state._stencil_depth_fail.set_value(so);
					else if (cur->first == "stencil_depth_fail_back")
						state._stencil_depth_fail_back.set_value(so);
					else if (cur->first == "stencil_depth_pass")
						state._stencil_depth_pass.set_value(so);
					else
						state._stencil_depth_pass_back.set_value(so);
				} else {
					// Skip conditionals state objects, error out on anything else.
					if (sjson::type(cur->second) != JsonValueType::OBJECT) {
						RETURN_IF_FALSE(SHADER_RESOURCE, false
							, _opts
							, "Unknown state property: '%.*s'"
							, cur->first.length()
							, cur->first.data()
							);
					}
				}
			}

			return 0;
		}

		s32 parse_conditional_states(RenderState &rs, const char *json)
		{
			// gui = {
			//   states = { <-- You are here.
			//   }
			//   ...
			// }
			//
			// Possible cases:
			// a) "some_expr" = { state_a = b, state_b = c, ... }
			// b) state_x = y
			//   Ignore, this is handled by parse_states().

			TempAllocator4096 ta;
			JsonObject obj(ta);
			RETURN_IF_ERROR(sjson::parse_object(obj, json));

			// Read conditional states.
			auto cur = json_object::begin(obj);
			auto end = json_object::end(obj);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(obj, cur);

				if (sjson::type(cur->second) == JsonValueType::OBJECT) {
					// It must be a conditional expression: "expr()" = { ... }
					RenderState::State states;
					s32 err = parse_states(states, cur->second);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);

					DynamicString expr(default_allocator());
					expr = cur->first;
					// Use cur->first.data() as sort key so we can sort states
					// by the order they appear in the source file.
					rs.push_back_states(expr
						, states
						, (uintptr_t)(void *)cur->first.data()
						);
				}
			}

			return 0;
		}

		s32 parse_render_state(RenderState &rs, const char *json)
		{
			// gui = { <-- You are here.
			//   states = {
			//   }
			//   ...
			// }

			TempAllocator4096 ta;
			JsonObject obj(ta);
			RETURN_IF_ERROR(sjson::parse_object(obj, json));
			s32 err = 0;

			// Read inherit render state if any.
			if (json_object::has(obj, "inherit")) {
				RETURN_IF_ERROR(sjson::parse_string(rs._inherit, obj["inherit"]));
			}

			// Read states from render state object itself; for backwards compatibility.
			RenderState::State states_compat;
			err = parse_states_compat(states_compat, obj);
			ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			rs.push_back_states("1", states_compat, 0u); // Always applied.

			// Read states from new, dedicated "states" object.
			if (json_object::has(obj, "states")) {
				RenderState::State states;
				err = parse_states(states, obj["states"]);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				rs.push_back_states("1", states, 1u); // Always applied.

				err = parse_conditional_states(rs, obj["states"]);
			}

			return 0;
		}

		s32 parse_render_states(const char *json)
		{
			TempAllocator4096 ta;
			JsonObject render_states(ta);
			RETURN_IF_ERROR(sjson::parse_object(render_states, json));

			auto cur = json_object::begin(render_states);
			auto end = json_object::end(render_states);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(render_states, cur);

				JsonObject obj(ta);
				RETURN_IF_ERROR(sjson::parse_object(obj, cur->second));

				RenderState rs(default_allocator());
				s32 err = parse_render_state(rs, cur->second);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);

				DynamicString key(ta);
				key = cur->first;

				RETURN_IF_FALSE(SHADER_RESOURCE, !hash_map::has(_render_states, key)
					, _opts
					, "Render state redefined: '%s'"
					, key.c_str()
					);
				hash_map::set(_render_states, key, rs);
			}

			return 0;
		}

		s32 parse_sampler_states(const char *json)
		{
			TempAllocator4096 ta;
			JsonObject sampler_states(ta);
			RETURN_IF_ERROR(sjson::parse_object(sampler_states, json));

			auto cur = json_object::begin(sampler_states);
			auto end = json_object::end(sampler_states);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(sampler_states, cur);

				JsonObject obj(ta);
				RETURN_IF_ERROR(sjson::parse_object(obj, cur->second));

				const bool has_filter_min = json_object::has(obj, "filter_min");
				const bool has_filter_mag = json_object::has(obj, "filter_mag");
				const bool has_wrap_u = json_object::has(obj, "wrap_u");
				const bool has_wrap_v = json_object::has(obj, "wrap_v");
				const bool has_wrap_w = json_object::has(obj, "wrap_w");

				SamplerState ss;
				ss.reset();

				DynamicString filter_min(ta);
				DynamicString filter_mag(ta);
				DynamicString wrap_u(ta);
				DynamicString wrap_v(ta);
				DynamicString wrap_w(ta);

				if (has_filter_min) {
					RETURN_IF_ERROR(sjson::parse_string(filter_min, obj["filter_min"]));
					ss._filter_min = name_to_sampler_filter(filter_min.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, ss._filter_min != SamplerFilter::COUNT
						, _opts
						, "Unknown sampler filter: '%s'"
						, filter_min.c_str()
						);
				}

				if (has_filter_mag) {
					RETURN_IF_ERROR(sjson::parse_string(filter_mag, obj["filter_mag"]));
					ss._filter_mag = name_to_sampler_filter(filter_mag.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, ss._filter_mag != SamplerFilter::COUNT
						, _opts
						, "Unknown sampler filter: '%s'"
						, filter_mag.c_str()
						);
				}

				if (has_wrap_u) {
					RETURN_IF_ERROR(sjson::parse_string(wrap_u, obj["wrap_u"]));
					ss._wrap_u = name_to_sampler_wrap(wrap_u.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, ss._wrap_u != SamplerWrap::COUNT
						, _opts
						, "Unknown wrap mode: '%s'"
						, wrap_u.c_str()
						);
				}

				if (has_wrap_v) {
					RETURN_IF_ERROR(sjson::parse_string(wrap_v, obj["wrap_v"]));
					ss._wrap_v = name_to_sampler_wrap(wrap_v.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, ss._wrap_v != SamplerWrap::COUNT
						, _opts
						, "Unknown wrap mode: '%s'"
						, wrap_v.c_str()
						);
				}

				if (has_wrap_w) {
					RETURN_IF_ERROR(sjson::parse_string(wrap_w, obj["wrap_w"]));
					ss._wrap_w = name_to_sampler_wrap(wrap_w.c_str());
					RETURN_IF_FALSE(SHADER_RESOURCE, ss._wrap_w != SamplerWrap::COUNT
						, _opts
						, "Unknown wrap mode: '%s'"
						, wrap_w.c_str()
						);
				}

				DynamicString key(ta);
				key = cur->first;

				RETURN_IF_FALSE(SHADER_RESOURCE, !hash_map::has(_sampler_states, key)
					, _opts
					, "Sampler state redefined: '%s'"
					, key.c_str()
					);
				hash_map::set(_sampler_states, key, ss);
			}

			return 0;
		}

		s32 parse_bgfx_shaders(const char *json)
		{
			TempAllocator4096 ta;
			JsonObject bgfx_shaders(ta);
			RETURN_IF_ERROR(sjson::parse_object(bgfx_shaders, json));

			auto cur = json_object::begin(bgfx_shaders);
			auto end = json_object::end(bgfx_shaders);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(bgfx_shaders, cur);

				JsonObject shader(ta);
				RETURN_IF_ERROR(sjson::parse_object(shader, cur->second));

				BgfxShader bgfxshader(default_allocator());
				if (json_object::has(shader, "includes")) {
					s32 err = parse_bgfx_includes(bgfxshader, shader["includes"]);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				}
				if (json_object::has(shader, "code")) {
					RETURN_IF_ERROR(sjson::parse_verbatim(bgfxshader._code, shader["code"]));
				}
				if (json_object::has(shader, "vs_code")) {
					RETURN_IF_ERROR(sjson::parse_verbatim(bgfxshader._vs_code, shader["vs_code"]));
				}
				if (json_object::has(shader, "fs_code")) {
					RETURN_IF_ERROR(sjson::parse_verbatim(bgfxshader._fs_code, shader["fs_code"]));
				}
				if (json_object::has(shader, "varying")) {
					RETURN_IF_ERROR(sjson::parse_verbatim(bgfxshader._varying, shader["varying"]));
				}
				if (json_object::has(shader, "vs_input_output")) {
					RETURN_IF_ERROR(sjson::parse_verbatim(bgfxshader._vs_input_output, shader["vs_input_output"]));
				}
				if (json_object::has(shader, "fs_input_output")) {
					RETURN_IF_ERROR(sjson::parse_verbatim(bgfxshader._fs_input_output, shader["fs_input_output"]));
				}
				if (json_object::has(shader, "samplers")) {
					s32 err = parse_bgfx_samplers(bgfxshader, shader["samplers"]);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				}

				DynamicString key(ta);
				key = cur->first;

				RETURN_IF_FALSE(SHADER_RESOURCE, !hash_map::has(_bgfx_shaders, key)
					, _opts
					, "Bgfx shader redefined: '%s'"
					, key.c_str()
					);
				hash_map::set(_bgfx_shaders, key, bgfxshader);
			}

			return 0;
		}

		s32 parse_bgfx_samplers(BgfxShader &bgfxshader, const char *json)
		{
			TempAllocator4096 ta;
			JsonObject bgfx_samplers(ta);
			RETURN_IF_ERROR(sjson::parse_object(bgfx_samplers, json));

			auto cur = json_object::begin(bgfx_samplers);
			auto end = json_object::end(bgfx_samplers);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(bgfx_samplers, cur);

				JsonObject sampler(ta);
				RETURN_IF_ERROR(sjson::parse_object(sampler, cur->second));

				DynamicString sampler_state(ta);
				RETURN_IF_ERROR(sjson::parse_string(sampler_state, sampler["sampler_state"]));

				RETURN_IF_FALSE(SHADER_RESOURCE, hash_map::has(_sampler_states, sampler_state)
					, _opts
					, "Unknown sampler state: '%s'"
					, sampler_state.c_str()
					);

				DynamicString key(ta);
				key = cur->first;

				RETURN_IF_FALSE(SHADER_RESOURCE, !hash_map::has(bgfxshader._samplers, key)
					, _opts
					, "Bgfx sampler redefined: '%s'"
					, key.c_str()
					);
				hash_map::set(bgfxshader._samplers, key, sampler_state);
			}

			return 0;
		}

		s32 parse_bgfx_includes(BgfxShader &bgfxshader, const char *json)
		{
			if (json::type(json) == JsonValueType::STRING) {
				TempAllocator256 ta;
				DynamicString inc(ta);
				RETURN_IF_ERROR(sjson::parse_string(inc, json));
				vector::push_back(bgfxshader._includes, inc);
				logw(SHADER_RESOURCE, "'includes' string format is deprecated. Use array-of-strings format instead.");
				return 0;
			} else if (json::type(json) == JsonValueType::ARRAY) {
				TempAllocator1024 ta;
				JsonArray includes(ta);

				RETURN_IF_ERROR(sjson::parse_array(includes, json));

				for (u32 i = 0; i < array::size(includes); ++i) {
					DynamicString inc(ta);
					RETURN_IF_ERROR(sjson::parse_string(inc, includes[i]));
					vector::push_back(bgfxshader._includes, inc);
				}
				return 0;
			}

			RETURN_IF_FALSE(SHADER_RESOURCE, false, _opts, "'includes' must be either an array-of-strings or a string");
		}

		s32 parse_shaders(const char *json)
		{
			TempAllocator4096 ta;
			JsonObject shaders(ta);
			RETURN_IF_ERROR(sjson::parse_object(shaders, json));

			auto cur = json_object::begin(shaders);
			auto end = json_object::end(shaders);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(shaders, cur);

				JsonObject obj(ta);
				RETURN_IF_ERROR(sjson::parse_object(obj, cur->second));

				ShaderPermutation shader(default_allocator());
				RETURN_IF_ERROR(sjson::parse_string(shader._bgfx_shader, obj["bgfx_shader"]));
				RETURN_IF_ERROR(sjson::parse_string(shader._render_state, obj["render_state"]));
				if (json_object::has(obj, "defines")) {
					RETURN_IF_FALSE(SHADER_RESOURCE, sjson::type(obj["defines"]) == JsonValueType::OBJECT
						, _opts, "Shader defines must be objects keyed by macro name; replace the declaration array with defines = { NAME = { label = ... tooltip = ... } }");
					JsonObject defines(ta);
					RETURN_IF_ERROR(sjson::parse_object(defines, obj["defines"]));
					auto define_cur = json_object::begin(defines);
					const auto define_end = json_object::end(defines);
					for (; define_cur != define_end; ++define_cur) {
						JSON_OBJECT_SKIP_HOLE(defines, define_cur);
						ShaderDefineMetadata define(default_allocator());
						define.name = define_cur->first;
						JsonObject description(ta);
						RETURN_IF_ERROR(sjson::parse_object(description, define_cur->second));
						RETURN_IF_ERROR(parse_descriptions(define.label, define.tooltip, description));
						vector::push_back(shader._defines, define);
					}
				}

				DynamicString key(ta);
				key = cur->first;

				RETURN_IF_FALSE(SHADER_RESOURCE, !hash_map::has(_shaders, key)
					, _opts
					, "Shader redefined: '%s'"
					, key.c_str()
					);
				hash_map::set(_shaders, key, shader);
			}

			return 0;
		}

		static void shader_variant(DynamicString &variant, const char *shader, const Vector<DynamicString> &defines)
		{
			variant = shader;

			for (u32 jj = 0; jj < vector::size(defines); ++jj) {
				variant += "+";
				variant += defines[jj];
			}
		}

		s32 parse_static_compile(const char *json)
		{
			TempAllocator4096 ta;
			JsonArray static_compile(ta);
			RETURN_IF_ERROR(sjson::parse_array(static_compile, json));
			HashSet<DynamicString> static_compile_variants(default_allocator());

			for (u32 ii = 0; ii < array::size(static_compile); ++ii) {
				JsonObject obj(ta);
				RETURN_IF_ERROR(sjson::parse_object(obj, static_compile[ii]));

				StaticCompile sc(default_allocator());
				RETURN_IF_ERROR(sjson::parse_string(sc._shader, obj["shader"]));

				JsonArray defines(ta);
				RETURN_IF_ERROR(sjson::parse_array(defines, obj["defines"]));
				for (u32 jj = 0; jj < array::size(defines); ++jj) {
					DynamicString def(ta);
					RETURN_IF_ERROR(sjson::parse_string(def, defines[jj]));
					vector::push_back(sc._defines, def);
				}
				std::sort(vector::begin(sc._defines), vector::end(sc._defines));

				DynamicString variant(ta);
				shader_variant(variant, sc._shader.c_str(), sc._defines);
				if (hash_set::has(static_compile_variants, variant))
					continue;
				hash_set::insert(static_compile_variants, variant);

				vector::push_back(_static_compile, sc);
			}

			return 0;
		}

		static StringId32 shader_variant_id(const char *shader, const Vector<DynamicString> &defines)
		{
			TempAllocator1024 ta;
			DynamicString variant(ta);
			shader_variant(variant, shader, defines);
			return StringId32(variant.c_str());
		}

		void write_variant(BinaryWriter &bw, const Buffer &variant)
		{
			// Alignment in each variant buffer starts at zero; serialize against the combined buffer position.
			FileMemory fm(array::begin(variant), array::size(variant));
			BinaryReader br(fm);
			u32 value;
			u64 state;

			br.read(value);
			bw.write(value); // Name.
			br.read(state);
			bw.write(state);
			br.read(value);
			bw.write(value); // Stencil front.
			br.read(value);
			bw.write(value); // Stencil back.
			br.read(value);
			bw.write(value); // Sampler count.
			const u32 num_samplers = value;
			for (u32 i = 0; i < num_samplers; ++i) {
				br.read(value);
				bw.write(value); // Name.
				br.read(value);
				bw.write(value); // State.
				br.read(value);
				bw.write(value); // Stage.
			}

			br.read(value);
			bw.write(value); // Backend count.
			const u32 num_backends = value;
			for (u32 i = 0; i < num_backends; ++i) {
				br.read(value);
				bw.write(value); // Backend.
				br.read(value);
				bw.write(value); // Vertex size.
				bw.write(array::begin(variant) + fm.position(), value);
				br.skip(value);
				br.read(value);
				bw.write(value); // Fragment size.
				bw.write(array::begin(variant) + fm.position(), value);
				br.skip(value);
			}
		}

		s32 compile_variant(FileBuffer &fb
			, Vector<UniformMetadata> *meta
			, Vector<SamplerMetadata> *sampler_meta
			, const DynamicString &shader
			, const Vector<DynamicString> &defines
			, bool metadata_only
			)
		{
			BinaryWriter bw(fb);

			const StringId32 shader_name = shader_variant_id(shader.c_str(), defines);
			const ShaderPermutation sp_default(default_allocator());
			const ShaderPermutation &sp       = hash_map::get(_shaders, shader, sp_default);
			const DynamicString &bgfx_shader  = sp._bgfx_shader;
			const DynamicString &render_state = sp._render_state;
			const StringView bgfx_shader_view = bgfx_shader.string_view();
			const StringView render_state_view = render_state.string_view();

			RETURN_IF_FALSE(SHADER_RESOURCE, hash_map::has(_bgfx_shaders, sp._bgfx_shader)
				, _opts
				, "Unknown bgfx shader: '%.*s'"
				, s32(bgfx_shader_view.length())
				, bgfx_shader_view.data()
				);
			RETURN_IF_FALSE(SHADER_RESOURCE, hash_map::has(_render_states, sp._render_state)
				, _opts
				, "Unknown render state: '%.*s'"
				, s32(render_state_view.length())
				, render_state_view.data()
				);

			RenderState::State state;
			s32 err = compile_render_state(state, render_state, defines);
			ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);

			u32 stencil_front;
			u32 stencil_back;
			state.encode_stencil(stencil_front, stencil_back);

			bw.write(shader_name._id);                               // Shader name
			bw.write(state.encode());                                // Render state
			bw.write(stencil_front);                                 // Stencil
			bw.write(stencil_back);                                  //
			return compile_bgfx_shader(fb, meta, sampler_meta, shader, bgfx_shader, defines, metadata_only); // Sampler states and shader code
		}

		s32 compile()
		{
			ScopedProfileScope scope("ShaderCompiler::compile");
			Vector<Buffer> variants(default_allocator());
			Vector<ShaderVariantMetadata> metadata(default_allocator());
			Array<s32> errors(default_allocator());
			const u32 count = vector::size(_static_compile);
			array::resize(errors, count);

			// Write header.
			_opts.write(RESOURCE_HEADER(RESOURCE_VERSION_SHADER));

			// Write variants.
			_opts.write(count);

			for (u32 ii = 0; ii < count; ++ii) {
				const StaticCompile &sc              = _static_compile[ii];
				const DynamicString &shader          = sc._shader;

				cache_shader_library(shader, _shader_library);

				RETURN_IF_FALSE(SHADER_RESOURCE, hash_map::has(_shaders, shader)
					, _opts
					, "Unknown shader: '%s'"
					, shader.c_str()
					);

				Buffer variant(default_allocator());
				vector::push_back(variants, variant);
				ShaderVariantMetadata vm(default_allocator());
				vm.shader = sc._shader;
				vm.defines = sc._defines;
				vector::push_back(metadata, vm);
			}

			StaticCompileContext context = { this, vector::begin(variants), vector::begin(metadata), array::begin(errors) };
			TaskData16 task = {};
			*(StaticCompileContext **)task.data = &context;

			// Leave slots for the resource task and parallel_for root.
			for (u32 first = 0; first < count; first += 30u) {
				const u32 batch = min(30u, count - first);
				const u32 root = parallel_for(vector::begin(_static_compile) + first
					, sizeof(_static_compile[0])
					, batch
					, batch
					, static_compile_items
					, task
					);
				task_manager().wait(root);
			}

			Buffer serialized_variants(default_allocator());
			FileBuffer fb(serialized_variants);
			BinaryWriter bw(fb);
			for (u32 ii = 0; ii < count; ++ii) {
				ENSURE_OR_RETURN(SHADER_RESOURCE, errors[ii] == 0, _opts);
				write_variant(bw, variants[ii]);
			}
			_opts.write(serialized_variants);

			Vector<ShaderDefinitionMetadata> shaders(default_allocator());
			auto shader_cur = hash_map::begin(_shaders);
			const auto shader_end = hash_map::end(_shaders);
			for (; shader_cur != shader_end; ++shader_cur) {
				HASH_MAP_SKIP_HOLE(_shaders, shader_cur);
				ShaderDefinitionMetadata definition(default_allocator());
				definition.name = shader_cur->first;
				definition.defines = shader_cur->second._defines;
				vector::push_back(shaders, definition);
			}
			shader_compiler::metadata_json(_opts._metadata, RESOURCE_VERSION_SHADER, _opts.source_path(), _opts._new_dependencies, _shader_library, shaders, metadata);

			return 0;
		}

		// Collects code from @a shader and its includes recursively.
		s32 bgfx_shader_collect_code(StringStream &code, const BgfxShader &shader)
		{
			for (u32 i = 0; i < vector::size(shader._includes); ++i) {
				const BgfxShader included_default(default_allocator());
				const BgfxShader &included = hash_map::get(_bgfx_shaders, shader._includes[i], included_default);
				RETURN_IF_FALSE(SHADER_RESOURCE, &included != &included_default
					, _opts, "Unknown bgfx shader include: '%s'", shader._includes[i].c_str()
					);
				s32 err = bgfx_shader_collect_code(code, included);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			}

			code << shader._code.string_view();
			return 0;
		}

		s32 parse_uniform_range(Vector4 &range, const char *json, u32 num_components, const char *key, CompileOptions &opts)
		{
			if (json::type(json) == JsonValueType::ARRAY) {
				TempAllocator256 ta;
				JsonArray arr(ta);
				RETURN_IF_ERROR(sjson::parse_array(arr, json));
				RETURN_IF_FALSE(SHADER_RESOURCE, array::size(arr) == num_components
					, opts, "Invalid '%s' array size", key);
				for (u32 i = 0; i < num_components; ++i) {
					*(&range.x + i) = RETURN_IF_ERROR(sjson::parse_float(arr[i]));
				}
			} else if (json::type(json) == JsonValueType::NUMBER) {
				const f32 value = RETURN_IF_ERROR(sjson::parse_float(json));
				for (u32 i = 0; i < num_components; ++i)
					*(&range.x + i) = value;
			} else {
				RETURN_IF_FALSE(SHADER_RESOURCE, false, opts, "'%s' must be either an array of numbers or a number", key);
			}
			return 0;
		}

		// Parse uniform/sampler declaration comment.
		s32 parse_decl_comment(UniformMetadata &um, const char *comment, CompileOptions &opts)
		{
			TempAllocator1024 ta;
			DynamicString meta_str(ta);
			JsonObject meta(ta);

			um.val = VECTOR4_ZERO;

			meta_str.set(comment + 2, strlen32(comment + 2));
			meta_str.trim();

			if (!meta_str.has_prefix("{")) {
				um.type = UniformType::COUNT; // Do not add to metadata.
				return 0;
			}

			RETURN_IF_ERROR(sjson::parse(meta, meta_str.c_str()));
			RETURN_IF_ERROR(parse_descriptions(um.label, um.tooltip, meta));
			if (json_object::has(meta, "editor")) {
				DynamicString editor(ta);
				RETURN_IF_ERROR(sjson::parse_string(editor, meta["editor"]));
				if (editor == "default") {
					um.editor = UniformEditor::DEFAULT;
				} else if (editor == "color") {
					um.editor = UniformEditor::COLOR;
				} else if (editor == "bool") {
					um.editor = UniformEditor::BOOL;
				} else {
					RETURN_IF_FALSE(SHADER_RESOURCE, false, opts, "Unknown uniform editor '%s' for '%s'", editor.c_str(), um.name);
				}
			}

			auto cur = json_object::begin(meta);
			auto end = json_object::end(meta);
			for (; cur != end; ++cur) {
				JSON_OBJECT_SKIP_HOLE(meta, cur);

				if (cur->first == "val") {
					if (json::type(cur->second) == JsonValueType::ARRAY) {
						JsonArray arr(ta);

						RETURN_IF_ERROR(sjson::parse_array(arr, cur->second));

						const u32 val_size = array::size(arr);
						RETURN_IF_FALSE(SHADER_RESOURCE, val_size <= 4 || val_size == 0
							, opts
							, "Invalid 'val' array size"
							);

						for (u32 i = 0; i < array::size(arr); ++i) {
							*(&um.val.x + i) = RETURN_IF_ERROR(sjson::parse_float(arr[i]));
						}
						const UniformType::Enum map[] = { UniformType::COUNT, UniformType::FLOAT, UniformType::VECTOR2, UniformType::VECTOR3, UniformType::VECTOR4 };
						um.type = map[val_size];
					} else if (json::type(cur->second) == JsonValueType::NUMBER) {
						um.val.x = RETURN_IF_ERROR(sjson::parse_float(cur->second));
						um.type = UniformType::FLOAT;
					} else {
						RETURN_IF_FALSE(SHADER_RESOURCE, false, opts, "'val' must be either an array of numbers or a number");
					}
				}
			}

			if (um.type < UniformType::MATRIX4X4) {
				const u32 num_components = um.type + 1;
				if (json_object::has(meta, "min")) {
					s32 err = parse_uniform_range(um.min, meta["min"], num_components, "min", opts);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
				}
				if (json_object::has(meta, "max")) {
					s32 err = parse_uniform_range(um.max, meta["max"], num_components, "max", opts);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
				}
				for (u32 i = 0; i < num_components; ++i) {
					RETURN_IF_FALSE(SHADER_RESOURCE, *(&um.min.x + i) <= *(&um.max.x + i)
						, opts, "Invalid range for uniform '%s'", um.name);
				}
			}

			RETURN_IF_FALSE(SHADER_RESOURCE, um.editor != UniformEditor::COLOR || um.type == UniformType::VECTOR3 || um.type == UniformType::VECTOR4
				, opts, "Color editor requires a vector3 or vector4 default for '%s'", um.name);
			RETURN_IF_FALSE(SHADER_RESOURCE, um.editor != UniformEditor::BOOL || um.type == UniformType::FLOAT
				, opts, "Bool editor requires a scalar default for '%s'", um.name);
			return 0;
		}

		s32 parse_uniform_decl(UniformMetadata &um, const char *decl, CompileOptions &opts)
		{
			const char *comment;

			um.type = UniformType::COUNT;

			if (str_has_prefix(decl, "uniform")) {
				const char *type = skip_spaces(decl + 7);
				const char *name = type;

				while (!isspace(*name)) ++name;
				name = skip_spaces(name);

				const char *semicol = strchr(name, ';');
				if (!semicol)
					RETURN_IF_FALSE(SHADER_RESOURCE, false, opts, "Malformed uniform declaration");

				const char *name_end = name;
				while (name_end != semicol && !isspace(*name_end)) ++name_end;
				RETURN_IF_FALSE(SHADER_RESOURCE, u32(name_end - name) < sizeof(um.name), opts, "Uniform name too long");
				strncpy(um.name, name, name_end - name);
				um.name[name_end - name] = '\0';
			}

			if ((comment = strstr(decl, "//")) != NULL) {
				s32 err = parse_decl_comment(um, comment, opts);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
			} else {
				um.type = UniformType::COUNT; // Do not add to metadata.
			}

			return 0;
		}

		s32 parse_metadata(Vector<UniformMetadata> &meta, const Buffer &pp_code, CompileOptions &opts)
		{
			LineReader lr(array::begin(pp_code));

			while (!lr.eof()) {
				TempAllocator1024 ta;
				DynamicString str(ta);
				UniformMetadata um(default_allocator());

				lr.read_line(str);
				str.ltrim();

				if (!str.has_prefix("uniform"))
					continue;

				// This is a uniform declaration of the form:
				// "uniform <type> <name>; // { val=... min=... }"
				s32 err = parse_uniform_decl(um, str.c_str(), opts);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
				if (um.type == UniformType::COUNT)
					continue;
				u32 i = 0;
				for (; i < vector::size(meta); ++i) {
					if (strcmp(meta[i].name, um.name) == 0)
						break;
				}
				if (i == vector::size(meta)) {
					vector::push_back(meta, um);
				} else {
					RETURN_IF_FALSE(SHADER_RESOURCE
						, meta[i].type == um.type && memcmp(&meta[i].val, &um.val, sizeof(um.val)) == 0
						&& memcmp(&meta[i].min, &um.min, sizeof(um.min)) == 0
						&& memcmp(&meta[i].max, &um.max, sizeof(um.max)) == 0
						, opts
						, "Conflicting metadata for uniform '%s'"
						, um.name
						);
					err = merge_description(meta[i].label, um.label, "label", um.name, opts);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
					err = merge_description(meta[i].tooltip, um.tooltip, "tooltip", um.name, opts);
					ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
					RETURN_IF_FALSE(SHADER_RESOURCE, meta[i].editor == UniformEditor::COUNT || um.editor == UniformEditor::COUNT || meta[i].editor == um.editor
						, opts, "Conflicting editor for uniform '%s'", um.name);
					if (meta[i].editor == UniformEditor::COUNT)
						meta[i].editor = um.editor;
				}
			}

			return 0;
		}

		s32 compile_bgfx_shader(FileBuffer &fb
			, Vector<UniformMetadata> *meta
			, Vector<SamplerMetadata> *sampler_meta
			, const DynamicString &shader_name
			, const DynamicString &bgfx_shader
			, const Vector<DynamicString> &defines
			, bool metadata_only
			)
		{
			ScopedProfileScope scope("ShaderCompiler::compile_bgfx_shader");
			BinaryWriter bw(fb);
			ShaderTempFiles files(_opts);
			const StringView bgfx_shader_view = bgfx_shader.string_view();
			const BgfxShader shader_default(default_allocator());
			const BgfxShader &shader = hash_map::get(_bgfx_shaders, bgfx_shader, shader_default);
			const bool has_sampler_metadata = hash_map::size(shader._samplers) > 0;
			// Full static compiles can seed metadata for later material-only compiles.
			const bool cache_static_metadata = !metadata_only
				&& !_shader_library.empty()
				;

			StringStream code(default_allocator());
			s32 err = bgfx_shader_collect_code(code, shader);
			ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);

			// Generate final shader code.
			StringStream varying_code(default_allocator());
			StringStream vs_code(default_allocator());
			StringStream fs_code(default_allocator());
			// Generate varying.
			varying_code << shader._varying.string_view();
			// Generate vertex shader.
			vs_code << shader._vs_input_output.string_view();
			vs_code << string_stream::c_str(code);
			vs_code << shader._vs_code.string_view();
			// Generate fragment shader.
			fs_code << shader._fs_input_output.string_view();
			fs_code << string_stream::c_str(code);
			fs_code << shader._fs_code.string_view();
			const bool need_preprocess = meta != NULL || has_sampler_metadata || cache_static_metadata;

			if (need_preprocess) {
				StringStream vs_source(default_allocator());
				StringStream fs_source(default_allocator());
				err = inject_sampler_stage_comments(vs_source, string_stream::c_str(vs_code), _opts);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
				err = inject_sampler_stage_comments(fs_source, string_stream::c_str(fs_code), _opts);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);

				_opts.write_temporary(files._vs_path.c_str(), vs_source);
				_opts.write_temporary(files._fs_path.c_str(), fs_source);
			} else {
				_opts.write_temporary(files._vs_path.c_str(), vs_code);
				_opts.write_temporary(files._fs_path.c_str(), fs_code);
			}
			_opts.write_temporary(files._varying_path.c_str(), varying_code);

			const ShadercTargetList targets = shaderc_targets(_opts._platform);
			Process binary_pr_vert[ShaderBackend::COUNT];
			Process binary_pr_frag[ShaderBackend::COUNT];
			// Each target needs a unique output path because all binary compiles are spawned before
			// their outputs are read back.
			DynamicString vs_bin_path_0(default_allocator());
			DynamicString vs_bin_path_1(default_allocator());
			DynamicString vs_bin_path_2(default_allocator());
			DynamicString vs_bin_path_3(default_allocator());
			DynamicString fs_bin_path_0(default_allocator());
			DynamicString fs_bin_path_1(default_allocator());
			DynamicString fs_bin_path_2(default_allocator());
			DynamicString fs_bin_path_3(default_allocator());
			DynamicString *vs_bin_paths[ShaderBackend::COUNT] =
			{
				&vs_bin_path_0,
				&vs_bin_path_1,
				&vs_bin_path_2,
				&vs_bin_path_3
			};
			DynamicString *fs_bin_paths[ShaderBackend::COUNT] =
			{
				&fs_bin_path_0,
				&fs_bin_path_1,
				&fs_bin_path_2,
				&fs_bin_path_3
			};

			for (u32 ti = 0; ti < targets.count; ++ti) {
				const ShadercTarget &target = targets.targets[ti];
				*vs_bin_paths[ti] = files._vs_bin_path.c_str();
				*fs_bin_paths[ti] = files._fs_bin_path.c_str();

				if (ti > 0) {
					*vs_bin_paths[ti] += ".";
					*vs_bin_paths[ti] += target.profile;
					*fs_bin_paths[ti] += ".";
					*fs_bin_paths[ti] += target.profile;
				}
			}

			if (!metadata_only) {
				// Start binary shaderc work up front so it overlaps with the preprocess pass below.
				for (u32 ti = 0; ti < targets.count; ++ti) {
					const ShadercTarget &target = targets.targets[ti];

					s32 sc = run_shaderc(binary_pr_vert[ti]
						, _opts
						, target
						, files._vs_path.c_str()
						, vs_bin_paths[ti]->c_str()
						, files._varying_path.c_str()
						, "vertex"
						, defines
						);
					if (sc != 0) {
						wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
						files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
						RETURN_IF_FALSE(SHADER_RESOURCE, sc == 0
							, _opts
							, "Failed to spawn shaderc"
							);
					}

					sc = run_shaderc(binary_pr_frag[ti]
						, _opts
						, target
						, files._fs_path.c_str()
						, fs_bin_paths[ti]->c_str()
						, files._varying_path.c_str()
						, "fragment"
						, defines
						);
					if (sc != 0) {
						wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
						files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
						RETURN_IF_FALSE(SHADER_RESOURCE, sc == 0
							, _opts
							, "Failed to spawn shaderc"
							);
					}
				}
			}

			const ShadercTarget &metadata_target = default_shaderc_target[_opts._platform];
			HashMap<DynamicString, SamplerMetadata> sampler_stages(default_allocator());
			Vector<UniformMetadata> cached_uniform_meta(default_allocator());
			const bool collect_uniform_metadata = meta != NULL || cache_static_metadata;

			// Run preprocess pass on shaders.
			if (need_preprocess) {
				ScopedProfileScope preprocess_scope("shaderc preprocess");
				s32 sc;
				Process pr_vert;
				Process pr_frag;

				sc = run_shaderc(pr_vert
					, _opts
					, metadata_target
					, files._vs_path.c_str()
					, files._vs_pp_path.c_str()
					, files._varying_path.c_str()
					, "vertex"
					, defines
					, ShadercFlags::PREPROCESS | ShadercFlags::KEEPCOMMENTS
					);
				if (sc != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					RETURN_IF_FALSE(SHADER_RESOURCE, sc == 0
						, _opts
						, "Failed to spawn shaderc"
						);
				}

				sc = run_shaderc(pr_frag
					, _opts
					, metadata_target
					, files._fs_path.c_str()
					, files._fs_pp_path.c_str()
					, files._varying_path.c_str()
					, "fragment"
					, defines
					, ShadercFlags::PREPROCESS | ShadercFlags::KEEPCOMMENTS
					);
				if (sc != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					RETURN_IF_FALSE(SHADER_RESOURCE, sc == 0
						, _opts
						, "Failed to spawn shaderc"
						);
				}

				// Check exit code.
				s32 ec;
				TempAllocator4096 ta;
				StringStream output_vert(ta);
				StringStream output_frag(ta);

				_opts.read_output(output_vert, pr_vert);
				ec = pr_vert.wait();
				if (ec != 0) {
					wait_shaderc_process(_opts, pr_frag);
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					RETURN_IF_FALSE(SHADER_RESOURCE, false
						, _opts
						, "Failed to preprocess vertex shader `%.*s`:\n%s"
						, s32(bgfx_shader_view.length())
						, bgfx_shader_view.data()
						, string_stream::c_str(output_vert)
						);
				}

				_opts.read_output(output_frag, pr_frag);
				ec = pr_frag.wait();
				if (ec != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					RETURN_IF_FALSE(SHADER_RESOURCE, false
						, _opts
						, "Failed to preprocess fragment shader `%.*s`:\n%s"
						, s32(bgfx_shader_view.length())
						, bgfx_shader_view.data()
						, string_stream::c_str(output_frag)
						);
				}

				// Parse sampler stages and metadata from preprocessed shaders.
				Buffer vs_pp_data = _opts.read_temporary(files._vs_pp_path.c_str());
				array::push_back(vs_pp_data, '\0');
				Buffer fs_pp_data = _opts.read_temporary(files._fs_pp_path.c_str());
				array::push_back(fs_pp_data, '\0');

				err = parse_sampler_stage_markers(sampler_stages, vs_pp_data, _opts);
				if (err != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					return err;
				}
				err = parse_sampler_stage_markers(sampler_stages, fs_pp_data, _opts);
				if (err != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					return err;
				}

				if (collect_uniform_metadata) {
					// Static compiles do not request material metadata, so collect it locally for caching.
					Vector<UniformMetadata> &metadata = meta != NULL ? *meta : cached_uniform_meta;
					err = parse_metadata(metadata, vs_pp_data, _opts);
					if (err != 0) {
						wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
						files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
						return err;
					}
					err = parse_metadata(metadata, fs_pp_data, _opts);
					if (err != 0) {
						wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
						files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
						return err;
					}
				}
			}

			Vector<SamplerMetadata> local_samplers(default_allocator());
			Vector<SamplerMetadata> &samplers = sampler_meta != NULL ? *sampler_meta : local_samplers;
			vector::clear(samplers);

			auto cur = hash_map::begin(shader._samplers);
			auto end = hash_map::end(shader._samplers);
			for (; cur != end; ++cur) {
				HASH_MAP_SKIP_HOLE(shader._samplers, cur);

				const DynamicString &name = cur->first;
				if (!hash_map::has(sampler_stages, name))
					continue;

				const DynamicString &sampler_state = cur->second;
				const SamplerState ss_default;
				const SamplerState &ss = hash_map::get(_sampler_states, sampler_state, ss_default);

				const SamplerMetadata sampler_default(default_allocator());
				SamplerMetadata sampler = hash_map::get(sampler_stages, name, sampler_default);
				RETURN_IF_FALSE(SHADER_RESOURCE, name.length() < sizeof(sampler.uniform_name), _opts, "Sampler name too long");
				strcpy(sampler.uniform_name, name.c_str());
				sampler.name = name.to_string_id()._id;
				sampler.state = ss.encode();
				vector::push_back(samplers, sampler);
			}

			if (vector::size(samplers) > ShaderResource::MAX_SAMPLERS) {
				wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
				files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
				RETURN_IF_FALSE(SHADER_RESOURCE, false
					, _opts
					, "Too many active samplers in shader '%.*s': %u"
					, s32(bgfx_shader_view.length())
					, bgfx_shader_view.data()
					, vector::size(samplers)
					);
			}

			if (metadata_only) {
				// Metadata-only compiles do not spawn the binary jobs or per-target output paths.
				files.delete_temp_files();
				return 0;
			}

			bw.write(vector::size(samplers));
			for (u32 si = 0; si < vector::size(samplers); ++si) {
				bw.write(samplers[si].name);
				bw.write(samplers[si].state);
				bw.write(samplers[si].stage);
			}

			// The binary jobs were spawned above; wait and serialize them in target order.
			bw.write(targets.count);

			for (u32 ti = 0; ti < targets.count; ++ti) {
				ScopedProfileScope binary_scope("shaderc binary output");
				const ShadercTarget &target = targets.targets[ti];

				// Check exit code.
				s32 ec;
				TempAllocator4096 ta;
				StringStream output_vert(ta);
				StringStream output_frag(ta);

				_opts.read_output(output_vert, binary_pr_vert[ti]);
				ec = binary_pr_vert[ti].wait();
				if (ec != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					RETURN_IF_FALSE(SHADER_RESOURCE, false
						, _opts
						, "Failed to compile vertex shader `%.*s` for %s/%s:\n%s"
						, s32(bgfx_shader_view.length())
						, bgfx_shader_view.data()
						, target.platform
						, target.profile
						, string_stream::c_str(output_vert)
						);
				}

				_opts.read_output(output_frag, binary_pr_frag[ti]);
				ec = binary_pr_frag[ti].wait();
				if (ec != 0) {
					wait_shaderc_processes(_opts, binary_pr_vert, binary_pr_frag, targets.count);
					files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);
					RETURN_IF_FALSE(SHADER_RESOURCE, false
						, _opts
						, "Failed to compile fragment shader `%.*s` for %s/%s:\n%s"
						, s32(bgfx_shader_view.length())
						, bgfx_shader_view.data()
						, target.platform
						, target.profile
						, string_stream::c_str(output_frag)
						);
				}

				Buffer vs_data = _opts.read_temporary(vs_bin_paths[ti]->c_str());
				Buffer fs_data = _opts.read_temporary(fs_bin_paths[ti]->c_str());

				bw.write(u32(target.backend));
				bw.write(array::size(vs_data));
				bw.write(vs_data);
				bw.write(array::size(fs_data));
				bw.write(fs_data);
			}

			if (cache_static_metadata) {
				// Reuse metadata parsed during static compiles when compiling matching materials.
				DynamicString cache_key(default_allocator());
				metadata_cache_key(cache_key, _opts._platform, _shader_library, shader_name, defines);
				store_metadata_cache(cache_key, _shader_library, _parsed_includes, meta != NULL ? meta : &cached_uniform_meta, &samplers);
			}

			files.delete_temp_files(vs_bin_paths, fs_bin_paths, targets.count);

			return 0;
		}

		static void compute_function(int op_code, expression_language::Stack &stack)
		{
#define POP() expression_language::pop(stack)
#define PUSH(f) expression_language::push(stack, f)

			float a, b;

			switch (op_code) {
			case FunctionOp::OP_LOGIC_AND: b = POP(); a = POP(); PUSH(f32(a && b)); break;
			case FunctionOp::OP_LOGIC_OR: b = POP(); a = POP(); PUSH(f32(a || b)); break;
			case FunctionOp::OP_LOGIC_NOT: a = POP(); PUSH(f32(!a)); break;
			case FunctionOp::OP_DEFINED: a = POP(); PUSH(f32(a == 1.0)); break;
			default:
				CE_FATAL("Unknown opcode %d", op_code);
			}

#undef POP
#undef PUSH
		}

		static s32 eval(const char *expr, u32 num_constants, const char **constant_names, const f32 *constant_values, CompileOptions &opts)
		{
			namespace el = expression_language;

			el::CompileEnvironment env;
			env.num_variables = 0;
			env.variable_names = NULL;
			env.num_constants = num_constants;
			env.constant_names = constant_names;
			env.constant_values = constant_values;
			env.num_functions = countof(function_names);
			env.function_names = function_names;
			env.function_values = function_values;
			env.compute_function = compute_function;

			f32 stack_data[32];
			f32 variables[32];
			expression_language::Stack stack(stack_data, countof(stack_data));

			unsigned byte_code[1024];
			u32 num = expression_language::compile(expr
				, env
				, byte_code
				, countof(byte_code)
				);
			ENSURE_OR_RETURN(SHADER_RESOURCE, num <= countof(byte_code), opts);

			bool ok = expression_language::run(byte_code, variables, stack);
			RETURN_IF_FALSE(SHADER_RESOURCE, ok && stack.size > 0
				, opts
				, "Failed to evaluate expression: '%s'"
				, expr
				);
			return (bool)stack_data[stack.size - 1];
		}

		s32 compile_render_state(RenderState::State &state, const DynamicString &render_state, const Vector<DynamicString> &defines)
		{
			const RenderState rs_default(default_allocator());
			const RenderState &rs = hash_map::get(_render_states, render_state, rs_default);

			// Compile inherited state if any.
			if (!(rs._inherit == "")) {
				RETURN_IF_FALSE(SHADER_RESOURCE, hash_map::has(_render_states, rs._inherit)
					, _opts
					, "Unknown inherit render state: '%.*s'"
					, s32(rs._inherit.length())
					, rs._inherit.string_view().data()
					);

				s32 err = compile_render_state(state, rs._inherit, defines);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, _opts);
			}

			// Evaluate expressions and apply states.
			if (vector::size(rs._expressions) > 0) {
				// Convert defines to plain array.
				u32 num_constants = vector::size(defines);
				const char **constants = (const char **)default_allocator().allocate(num_constants * sizeof(char *));
				f32 *constant_values = (f32 *)default_allocator().allocate(num_constants * sizeof(f32 *));
				for (u32 i = 0; i < num_constants; ++i) {
					constants[i] = defines[i].c_str();
					constant_values[i] = 1.0f;
				}

				// Evaluate expressions in the same order they occur
				// in the source file.
				for (u32 i = 0; i < vector::size(rs._expressions); ++i) {
					const u32 state_index = rs._states_indices[i].index;
					DynamicString expression(default_allocator());
					expression = rs._expressions[state_index];
					const char *expr = expression.c_str();
					const RenderState::State &cond_state = rs._states[state_index];

					bool eval_result = eval(expr
						, num_constants
						, constants
						, constant_values
						, _opts
						);
					if (eval_result)
						state.overwrite_changed_properties(cond_state);
				}

				default_allocator().deallocate(constant_values);
				default_allocator().deallocate(constants);
			}

			return 0;
		}
	};

	static void static_compile_items(void *items, u32 count, void *data)
	{
		const StaticCompile *jobs = (const StaticCompile *)items;
		StaticCompileContext *context = *(StaticCompileContext **)data;
		ShaderCompiler &compiler = *context->compiler;
		const u32 first = u32(jobs - vector::begin(compiler._static_compile));
		SJsonError previous_error_callback;
		void *previous_error_user_data;
		sjson::get_error_callback(previous_error_callback, previous_error_user_data);
		sjson::set_error_callback(static_compile_sjson_error, &compiler._opts);
		for (u32 i = 0; i < count; ++i) {
			const u32 index = first + i;
			const StaticCompile &sc = jobs[i];
			FileBuffer fb(context->variants[index]);
			context->errors[index] = compiler.compile_variant(fb, &context->metadata[index].uniforms, &context->metadata[index].samplers, sc._shader, sc._defines, false);
		}
		sjson::set_error_callback(previous_error_callback, previous_error_user_data);
	}

	s32 compile(CompileOptions &opts)
	{
		ScopedProfileScope scope("shader_resource_internal::compile");
		ShaderCompiler sc(opts);
		s32 err = sc.parse(opts.source_path(), false);
		ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);

		return sc.compile();
	}

} // namespace shader_resource_internal

namespace shader_compiler
{
	using namespace shader_resource_internal;

	void parse_variant(StringView &name, Vector<StringView> &defines, const char *shader)
	{
		const char *sep = strchr(shader, '+');
		name = StringView(shader, sep ? u32(sep - shader) : strlen32(shader));
		while (sep) {
			const char *start = sep + 1;
			sep = strchr(start, '+');
			vector::push_back(defines, StringView(start, sep ? u32(sep - start) : strlen32(start)));
		}
	}

	static void metadata_string(StringStream &ss, const char *str)
	{
		ss << '"';
		for (const char *c = str; *c; ++c) {
			switch (*c) {
			case '"': case '\\': ss << '\\' << *c; break;
			case '\b': ss << "\\b"; break;
			case '\f': ss << "\\f"; break;
			case '\n': ss << "\\n"; break;
			case '\r': ss << "\\r"; break;
			case '\t': ss << "\\t"; break;
			default:
				if ((u8)*c < 32u) {
					const char hex[] = "0123456789abcdef";
					ss << "\\u00" << hex[(u8)*c >> 4] << hex[(u8)*c & 15];
				} else {
					ss << *c;
				}
				break;
			}
		}
		ss << '"';
	}

	void metadata_json(Buffer &output
		, u32 resource_version
		, const char *source_path
		, const HashMap<DynamicString, u32> &dependencies
		, const DynamicString &library
		, const Vector<ShaderDefinitionMetadata> &shaders
		, const Vector<ShaderVariantMetadata> &variants
		)
	{
		StringStream ss(default_allocator());
		ss << "{\"version\":" << resource_version << ",\"resource\":";
		metadata_string(ss, source_path);
		ss << ",\"library\":";
		metadata_string(ss, library.c_str());
		Vector<DynamicString> dependency_paths(default_allocator());
		auto dependency_cur = hash_map::begin(dependencies);
		const auto dependency_end = hash_map::end(dependencies);
		for (; dependency_cur != dependency_end; ++dependency_cur) {
			HASH_MAP_SKIP_HOLE(dependencies, dependency_cur);
			vector::push_back(dependency_paths, dependency_cur->first);
		}
		ss << ",\"dependencies\":[";
		for (u32 i = 0; i < vector::size(dependency_paths); ++i) {
			if (i != 0) ss << ',';
			metadata_string(ss, dependency_paths[i].c_str());
		}
		ss << "]";
		ss << ",\"shaders\":[";
		for (u32 i = 0; i < vector::size(shaders); ++i) {
			if (i != 0) ss << ',';
			ss << "{\"name\":";
			metadata_string(ss, shaders[i].name.c_str());
			ss << ",\"defines\":[";
			for (u32 di = 0; di < vector::size(shaders[i].defines); ++di) {
				if (di != 0) ss << ',';
				const ShaderDefineMetadata &define = shaders[i].defines[di];
				ss << "{\"name\":";
				metadata_string(ss, define.name.c_str());
				ss << ",\"label\":";
				metadata_string(ss, define.label.empty() ? define.name.c_str() : define.label.c_str());
				ss << ",\"tooltip\":";
				metadata_string(ss, define.tooltip.c_str());
				ss << '}';
			}
			ss << "]}";
		}
		ss << "],\"variants\":[";
		for (u32 i = 0; i < vector::size(variants); ++i) {
			const ShaderVariantMetadata &vm = variants[i];
			if (i != 0) ss << ',';
			ss << "{\"shader\":";
			metadata_string(ss, vm.shader.c_str());
			const Vector<DynamicString> &defines = vm.defines;
			ss << ",\"defines\":[";
			for (u32 di = 0; di < vector::size(defines); ++di) {
				if (di != 0) ss << ',';
				metadata_string(ss, defines[di].c_str());
			}
			ss << "],\"uniforms\":[";
			const char *types[] = { "float", "vector2", "vector3", "vector4" };
			bool first = true;
			for (u32 ui = 0; ui < vector::size(vm.uniforms); ++ui) {
				const UniformMetadata &um = vm.uniforms[ui];
				if (um.type >= UniformType::MATRIX4X4)
					continue;
				if (!first) ss << ',';
				first = false;
				ss << "{\"name\":";
				metadata_string(ss, um.name);
				ss << ",\"label\":";
				metadata_string(ss, um.label.empty() ? um.name : um.label.c_str());
				ss << ",\"tooltip\":";
				metadata_string(ss, um.tooltip.c_str());
				ss << ",\"editor\":";
				const char *editors[] = { "default", "color", "bool" };
				metadata_string(ss, editors[um.editor == UniformEditor::COUNT ? UniformEditor::DEFAULT : um.editor]);
				ss << ",\"type\":";
				metadata_string(ss, types[um.type]);
				ss << ",\"default\":[" << um.val.x << ',' << um.val.y << ',' << um.val.z << ',' << um.val.w << ']';
				ss << ",\"min\":[" << um.min.x << ',' << um.min.y << ',' << um.min.z << ',' << um.min.w << ']';
				ss << ",\"max\":[" << um.max.x << ',' << um.max.y << ',' << um.max.z << ',' << um.max.w << "]}";
			}
			ss << "],\"samplers\":[";
			first = true;
			for (u32 si = 0; si < vector::size(vm.samplers); ++si) {
				const SamplerMetadata &sampler = vm.samplers[si];
				if (!sampler.has_metadata)
					continue;
				if (!first) ss << ',';
				first = false;
				ss << "{\"name\":";
				metadata_string(ss, sampler.uniform_name);
				ss << ",\"label\":";
				metadata_string(ss, sampler.label.empty() ? sampler.uniform_name : sampler.label.c_str());
				ss << ",\"tooltip\":";
				metadata_string(ss, sampler.tooltip.c_str());
				ss << '}';
			}
			ss << "]}";
		}
		ss << "]}\n";
		array::clear(output);
		array::push(output, string_stream::c_str(ss), strlen32(string_stream::c_str(ss)));
	}

	void clear_metadata_cache()
	{
		ScopedMutex sm(s_metadata_cache_mutex);
		if (s_metadata_cache != NULL) {
			CE_DELETE(default_allocator(), s_metadata_cache);
			s_metadata_cache = NULL;
		}

		if (s_shader_library_cache != NULL) {
			CE_DELETE(default_allocator(), s_shader_library_cache);
			s_shader_library_cache = NULL;
		}
	}

	s32 compile_variant(bool &has_code
		, FileBuffer &fb
		, Vector<UniformMetadata> *uniform_meta
		, DynamicString &shader_library
		, StringId32 &shader_id
		, StringView &shader
		, Vector<StringView> &defines
		, CompileOptions &opts
		, Vector<SamplerMetadata> *sampler_meta
		)
	{
		ScopedProfileScope scope("shader_compiler::compile_variant");
		ShaderCompiler sc(opts);
		Vector<DynamicString> defines_dyn(default_allocator());
		DynamicString shader_library_path(default_allocator());
		DynamicString shader_name(default_allocator());
		DynamicString cache_key(default_allocator());

		for (u32 i = 0; i < vector::size(defines); ++i) {
			TempAllocator64 ta;
			DynamicString tmp(ta);
			tmp = defines[i];
			vector::push_back(defines_dyn, tmp);
		}
		std::sort(vector::begin(defines_dyn), vector::end(defines_dyn));

		shader_name = shader;
		shader_id = ShaderCompiler::shader_variant_id(shader_name.c_str(), defines_dyn);

		// Find a shader library that contains the specified shader if none provided. This is slow
		// and ugly and it only exists for backwards compatibility with older material formats.
		if (shader_library.empty()) {
			Vector<DynamicString> all_shader_paths(default_allocator());
			opts._data_compiler.all_paths_of_type(all_shader_paths, "shader");

			u32 i = 0;
			u32 n = vector::size(all_shader_paths);
			for (; i < n; ++i) {
				shader_library_path = all_shader_paths[i];

				sc.reset();
				s32 err = sc.parse(shader_library_path.c_str(), false);
				ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);

				if (sc.has_shader(shader)) {
					const char *sp = shader_library_path.c_str();
					shader_library.set(sp, (u32)(resource_type(sp) - sp - 1));
					cache_shader_library(shader_name, shader_library);
					break;
				}
			}

			RETURN_IF_FALSE(SHADER_RESOURCE, i < n, opts, "Shader not found");
		} else {
			shader_library_path = shader_library;
			shader_library_path += ".shader";
			s32 err = sc.parse(shader_library_path.c_str(), false);
			ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);
		}

		// Check whether the shader library contains the variant in static_compile.
		has_code = true;
		for (u32 i = 0; i < vector::size(sc._static_compile); ++i) {
			const StaticCompile &sta = sc._static_compile[i];

			if (shader_id == ShaderCompiler::shader_variant_id(sta._shader.c_str(), sta._defines)) {
				has_code = false; // Code is compiled into the shader resource itself.
				break;
			}
		}

		if (!has_code) {
			metadata_cache_key(cache_key, opts._platform, shader_library, shader_name, defines_dyn);

			if (load_metadata_cache(cache_key, opts, shader_library, uniform_meta, sampler_meta))
				return 0;

			if (shader_library.empty() && load_shader_library_cache(shader_library, shader_name)) {
				metadata_cache_key(cache_key, opts._platform, shader_library, shader_name, defines_dyn);
				if (load_metadata_cache(cache_key, opts, shader_library, uniform_meta, sampler_meta))
					return 0;
				shader_library = "";
			}
		}

		s32 err = sc.compile_variant(fb, uniform_meta, sampler_meta, shader_name, defines_dyn, !has_code);
		ENSURE_OR_RETURN(SHADER_RESOURCE, err == 0, opts);

		if (!has_code) {
			store_metadata_cache(cache_key
				, shader_library
				, sc._parsed_includes
				, uniform_meta
				, sampler_meta
				);
		}

		return 0;
	}

} // namespace shader_compiler
#endif // if CROWN_CAN_COMPILE

} // namespace crown
