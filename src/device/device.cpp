/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"
#include "core/containers/array.inl"
#include "core/debug/debug.h"
#include "core/filesystem/file.h"
#include "core/filesystem/filesystem.h"
#include "core/filesystem/filesystem_apk.h"
#include "core/filesystem/filesystem_disk.h"
#include "core/filesystem/filesystem_http.h"
#include "core/filesystem/path.h"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/list.inl"
#include "core/math/constants.h"
#include "core/math/matrix4x4.inl"
#include "core/math/vector3.inl"
#include "core/memory/globals.h"
#include "core/memory/proxy_allocator.h"
#include "core/memory/temp_allocator.inl"
#include "core/network/ip_address.h"
#include "core/network/socket.h"
#include "core/option.inl"
#include "core/os.h"
#include "core/profiler.h"
#include "core/profiler.inl"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string.inl"
#include "core/strings/string_id.inl"
#include "core/strings/string_stream.inl"
#include "core/time.h"
#include "core/types.h"
#include "device/console_server.h"
#include "device/device.h"
#include "device/graph.h"
#include "core/network/http.h"
#include "device/input_device.h"
#include "device/input_manager.h"
#include "device/log.h"
#include "device/pipeline.h"
#include "device/save_game.h"
#include "device/stat.h"
#include "lua/lua_environment.h"
#include "lua/lua_stack.inl"
#include "resource/resource_id.inl"
#include "resource/resource_loader.h"
#include "resource/resource_manager.h"
#include "resource/resource_package.h"
#include "world/animation_state_machine.h"
#include "world/material_manager.h"
#include "world/physics.h"
#include "world/physics_world.h"
#include "world/render_world.h"
#include "world/shader_manager.h"
#include "world/sound_world.h"
#include "world/unit_manager.h"
#include "world/world.h"
#include <bgfx/bgfx.h>
#include <bimg/bimg.h>
#include <bx/allocator.h>
#include <bx/error.h>
#include <bx/error.h>
#include <bx/file.h>
#include <bx/math.h>
#if CROWN_PLATFORM_EMSCRIPTEN
	#include <emscripten/emscripten.h>
	#include <emscripten/html5.h>
#endif

#define CROWN_MAX_SUBSYSTEMS_HEAP (8*1024*1024)

LOG_SYSTEM(DEVICE, "device")

namespace crown
{
PlatformData g_platform_data;

extern bool next_event(OsEvent &ev);
extern void open_uri(const char *uri);
#if CROWN_PLATFORM_EMSCRIPTEN || CROWN_PLATFORM_LINUX || CROWN_PLATFORM_WINDOWS
extern void splash_progress(u32 completed, u32 total);
#else
static void splash_progress(u32 completed, u32 total)
{
	CE_UNUSED_2(completed, total);
}
#endif

static bgfx::RendererType::Enum default_renderer_type()
{
#if CROWN_PLATFORM_ANDROID || CROWN_PLATFORM_EMSCRIPTEN
	return bgfx::RendererType::OpenGLES;
#elif CROWN_PLATFORM_LINUX
	return bgfx::RendererType::Count;
#elif CROWN_PLATFORM_WINDOWS
	return bgfx::RendererType::Direct3D11;
#else
	#error "Unknown platform"
#endif
}

static bgfx::RendererType::Enum renderer_type_to_bgfx(RendererType::Enum renderer_type)
{
	switch (renderer_type) {
	case RendererType::AUTO:       return default_renderer_type();
	case RendererType::DIRECT3D11: return bgfx::RendererType::Direct3D11;
	case RendererType::OPENGL:     return bgfx::RendererType::OpenGL;
	case RendererType::OPENGLES:   return bgfx::RendererType::OpenGLES;
	case RendererType::VULKAN:     return bgfx::RendererType::Vulkan;
	default:                       return default_renderer_type();
	}
}

#define RESOURCE_TYPE(type_name)                            \
	namespace type_name##_resource_internal                 \
	{                                                       \
		extern void *load(File &, Allocator &);             \
		extern void online(StringId64, ResourceManager &);  \
		extern void offline(StringId64, ResourceManager &); \
		extern void unload(Allocator &, void *);            \
	}

RESOURCE_TYPE(config)
RESOURCE_TYPE(font)
RESOURCE_TYPE(level)
RESOURCE_TYPE(material)
RESOURCE_TYPE(mesh)
RESOURCE_TYPE(mesh_skeleton)
RESOURCE_TYPE(mesh_animation)
RESOURCE_TYPE(package)
RESOURCE_TYPE(physics_config)
RESOURCE_TYPE(render_config)
RESOURCE_TYPE(lua)
RESOURCE_TYPE(shader)
RESOURCE_TYPE(sound)
RESOURCE_TYPE(sprite)
RESOURCE_TYPE(sprite_animation)
RESOURCE_TYPE(state_machine)
RESOURCE_TYPE(texture)
RESOURCE_TYPE(unit)

#undef RESOURCE_TYPE

struct BgfxCallback : public bgfx::CallbackI
{
	DynamicString _screenshot_path;
	std::atomic_int _screenshot_ready;
	DynamicString _readback_path;
	Array<u8> _readback_pixels;

	explicit BgfxCallback(Allocator &a)
		: _screenshot_path(a)
		, _screenshot_ready(0)
		, _readback_path(a)
		, _readback_pixels(a)
	{
	}

	bool submit_screenshot(u32 &ready_frame, Pipeline &pipeline, u16 width, u16 height)
	{
		if (_readback_path.empty())
			return false;

		const u64 size = u64(width) * height * 4;
		if (size > UINT32_MAX) {
			loge(DEVICE, "Screenshot readback size overflow");
			_readback_path = "";
			return false;
		}
		array::resize(_readback_pixels, (u32)size);
		if (!pipeline.readback(ready_frame, array::begin(_readback_pixels), width, height)) {
			_readback_path = "";
			return false;
		}
		return true;
	}

	void finish_screenshot(u16 width, u16 height)
	{
		u8 *pixels = array::begin(_readback_pixels);
		const u32 pitch = u32(width) * 4;
		bimg::imageSwizzleBgra8(pixels, pitch, width, height, pixels, pitch);
		screenShot(_readback_path.c_str(), width, height, pitch, pixels, array::size(_readback_pixels), bgfx::getCaps()->originBottomLeft);
		_readback_path = "";
	}

	virtual void fatal(const char *_filePath, uint16_t _line, bgfx::Fatal::Enum _code, const char *_str) override
	{
		CE_UNUSED_4(_filePath, _line, _code, _str);
		error::abort("%s (code 0x%08x).\n", _str, _code);
	}

	virtual void traceVargs(const char *_filePath, u16 _line, const char *_format, va_list _argList) override
	{
		CE_UNUSED_2(_filePath, _line);
		char buf[2048];
		strncpy(buf, _format, sizeof(buf) - 1);
		buf[strlen32(buf) - 1] = '\0'; // Remove trailing newline
		vlogd(DEVICE, buf, _argList);
	}

	virtual void profilerBegin(const char *_name, uint32_t _abgr, const char *_filePath, uint16_t _line) override
	{
		CE_UNUSED_4(_name, _abgr, _filePath, _line);
	}

	virtual void profilerBeginLiteral(const char *_name, uint32_t _abgr, const char *_filePath, uint16_t _line) override
	{
		CE_UNUSED_4(_name, _abgr, _filePath, _line);
	}

	virtual void profilerEnd() override
	{
	}

	virtual u32 cacheReadSize(u64 _id) override
	{
		CE_UNUSED(_id);
		return 0;
	}

	virtual bool cacheRead(u64 _id, void *_data, u32 _size) override
	{
		CE_UNUSED_3(_id, _data, _size);
		return false;
	}

	virtual void cacheWrite(u64 _id, const void *_data, u32 _size) override
	{
		CE_UNUSED_3(_id, _data, _size);
	}

	virtual void screenShot(const char *_filePath, u32 _width, u32 _height, u32 _pitch, const void *_data, u32 _size, bool _yflip) override
	{
		CE_UNUSED(_size);

		bx::Error err;
		bx::FileWriter writer;
		if (bx::open(&writer, _filePath, false, &err)) {
			bimg::imageWritePng(&writer
				, _width
				, _height
				, _pitch
				, _data
				, bimg::TextureFormat::BGRA8
				, _yflip
				, &err
				);
			bx::close(&writer);
		}

		_screenshot_path = _filePath;
		_screenshot_ready = 1;
		++device()->_needs_draw; // 1 frame for _screenshot_ready to be evaluated.
	}

	virtual void captureBegin(u32 _width, u32 _height, u32 _pitch, bgfx::TextureFormat::Enum _format, bool _yflip) override
	{
		CE_UNUSED_5(_width, _height, _pitch, _format, _yflip);
	}

	virtual void captureEnd() override
	{
	}

	virtual void captureFrame(const void *_data, u32 _size) override
	{
		CE_UNUSED_2(_data, _size);
	}
};

struct BgfxAllocator : public bx::AllocatorI
{
	ProxyAllocator _allocator;

	explicit BgfxAllocator(Allocator &a)
		: _allocator(a, "bgfx")
	{
	}

	~BgfxAllocator()
	{
	}

	virtual void *realloc(void *_ptr, size_t _size, size_t _align, const char * /*_file*/, u32 /*_line*/)
	{
		CE_ASSERT(_size <= UINT32_MAX, "bgfx realloc size overflow: %zu", _size);
		CE_ASSERT(_align <= UINT32_MAX, "bgfx realloc alignment overflow: %zu", _align);
		return _allocator.reallocate(_ptr, (u32)_size, (u32)_align);
	}
};

static void device_command_pause(ConsoleServer & /*cs*/, u32 /*client_id*/, const JsonArray & /*args*/, void * /*user_data*/)
{
	device()->pause();
}

static void device_command_unpause(ConsoleServer & /*cs*/, u32 /*client_id*/, const JsonArray & /*args*/, void * /*user_data*/)
{
	device()->unpause();
}

static void device_command_game(ConsoleServer &cs, u32 client_id, const JsonArray &args, void *user_data)
{
	CE_UNUSED(user_data);
	TempAllocator1024 ta;

	if (array::size(args) < 2) {
		cs.error(client_id, "Usage: game <pause|resume>");
		return;
	}

	DynamicString subcmd(ta);
	sjson::parse_string(subcmd, args[1]);
	if (subcmd == "pause") {
		device()->pause();
	} else if (subcmd == "resume") {
		device()->unpause();
	} else {
		loge(DEVICE, "Unknown game parameter");
	}
}

static void device_command_crash(ConsoleServer &cs, u32 client_id, const JsonArray &args, void *user_data)
{
	CE_UNUSED(user_data);
	TempAllocator1024 ta;

	struct
	{
		const char *type_name;
		const char *desc;
		CrashType::Enum type;
	}
	crash_info[] =
	{
		{ "div_by_zero", "Divide a number by zero.",       CrashType::DIVISION_BY_ZERO   },
		{ "unaligned",   "Do an unaligned memory access.", CrashType::UNALIGNED_ACCESS   },
		{ "segfault",    "Trigger a segmentation fault.",  CrashType::SEGMENTATION_FAULT },
		{ "oom",         "Allocate too much memory.",      CrashType::OUT_OF_MEMORY      },
		{ "assert",      "Call CE_ASSERT(false).",         CrashType::ASSERT             }
	};
	CE_STATIC_ASSERT(countof(crash_info) == CrashType::COUNT);

	if (array::size(args) < 2) {
		cs.error(client_id, "Usage: crash <type>");
		return;
	}

	DynamicString subcmd(ta);
	sjson::parse_string(subcmd, args[1]);

	if (subcmd == "help") {
		for (u32 i = 0; i < countof(crash_info); ++i) {
			logi(DEVICE, "%s %s", crash_info[i].type_name, crash_info[i].desc);
		}
	} else {
		// Decode crash type.
		CrashType::Enum crash_type = CrashType::COUNT;
		for (u32 i = 0; i < countof(crash_info); ++i) {
			if (subcmd == crash_info[i].type_name) {
				crash_type = crash_info[i].type;
				break;
			}
		}

		if (crash_type == CrashType::COUNT)
			loge(DEVICE, "Unknown crash parameter");
		else
			debug::crash(crash_type);
	}
}

static void device_message_resize(ConsoleServer & /*cs*/, u32 /*client_id*/, const char *json, void *user_data)
{
	TempAllocator256 ta;
	JsonObject obj(ta);
	s32 width;
	s32 height;

	sjson::parse(obj, json);
	width = sjson::parse_int(obj["width"]);
	height = sjson::parse_int(obj["height"]);

	if (width < 1 || height < 1 || width > UINT16_MAX || height > UINT16_MAX)
		return;
	Device *dev = (Device *)user_data;
	if (dev->_options._headless) {
		dev->_width = (u16)width;
		dev->_height = (u16)height;
	} else {
		dev->_window->resize((u16)width, (u16)height);
	}
	++dev->_needs_draw;
}

static void device_message_frame(ConsoleServer & /*cs*/, u32 /*client_id*/, const char * /*json*/, void *user_data)
{
	++((Device *)user_data)->_needs_draw;
}

static void device_message_quit(ConsoleServer &cs, u32 client_id, const char *json, void *user_data)
{
	CE_UNUSED_3(cs, client_id, json);
	((Device *)user_data)->quit();
}

static void device_message_refresh(ConsoleServer &cs, u32 client_id, const char *json, void *user_data)
{
	CE_UNUSED_2(cs, client_id);
	((Device *)user_data)->refresh(json);

	TempAllocator512 ta;
	StringStream ss(ta);
	ss << "{";
	ss << "\"type\":\"refresh\",";
	ss << "\"success\":" << (true ? "true" : "false");
	ss << "}";

	cs.send(client_id, string_stream::c_str(ss));
}

RenderSettings merged_render_settings(const Device *device)
{
	RenderSettings rs = device->_render_config_resource->render_settings;
	render_settings::write(rs, device->_boot_config.render_settings);
	render_settings::write(rs, device->_user_config.render_settings);
	if (device->_render_scale_override > 0.0f)
		rs.render_scale = device->_render_scale_override;
	return rs;
}

static void device_message_release_export_buffer(ConsoleServer &cs, u32 client_id, const char *json, void *user_data)
{
	CE_UNUSED_2(cs, client_id);
	TempAllocator256 ta;
	JsonObject obj(ta);
	sjson::parse(obj, json);
	const u32 generation = sjson::parse_int(obj["generation"]);
	const u32 id = sjson::parse_int(obj["buffer_id"]);
	Device *dev = (Device *)user_data;
	const bool redraw = dev->_pipeline->release_export_buffer(generation, id);
	if (dev->_options._pumped && redraw)
		++dev->_needs_draw;
}

Device::Device(const DeviceOptions &opts, ConsoleServer &cs)
	: _allocator(default_allocator(), CROWN_MAX_SUBSYSTEMS_HEAP)
	, _options(opts)
	, _boot_config(default_allocator())
	, _user_config(default_allocator())
	, _renderer_type(RendererType::AUTO)
	, _console_server(&cs)
	, _data_filesystem(NULL)
	, _resource_loader(NULL)
	, _resource_manager(NULL)
	, _bgfx_allocator(NULL)
	, _bgfx_callback(NULL)
	, _shader_manager(NULL)
	, _material_manager(NULL)
	, _input_manager(NULL)
	, _unit_manager(NULL)
	, _lua_environment(NULL)
	, _pipeline(NULL)
	, _display(NULL)
	, _window(NULL)
	, _timestep_policy(TimestepPolicy::VARIABLE)
	, _render_config_resource(NULL)
	, _boot_package(NULL)
	, _render_config_package(NULL)
	, _stat_config_package(NULL)
	, _width(CROWN_DEFAULT_WINDOW_WIDTH)
	, _height(CROWN_DEFAULT_WINDOW_HEIGHT)
	, _frame_delta_time(-1.0f)
	, _render_scale_override(0.0f)
	, _exit_code(EXIT_SUCCESS)
	, _quit(0)
	, _paused(0)
	, _last_paused(0)
	, _needs_draw(1)
{
	list::init_head(_worlds);
}

bool Device::process_events()
{
	bool exit = false;

	OsEvent event;
	while (next_event(event)) {
		switch (event.type) {
		case OsEventType::BUTTON:
		case OsEventType::AXIS:
		case OsEventType::STATUS:
			if (_input_manager != NULL)
				_input_manager->read(event);
			break;

		case OsEventType::RESOLUTION:
			_width  = event.resolution.width;
			_height = event.resolution.height;
			break;

		case OsEventType::EXIT:
			exit = true;
			break;

		case OsEventType::PAUSE:
			pause();
			break;

		case OsEventType::RESUME:
			unpause();
			break;

		case OsEventType::TEXT:
			break;

		default:
			CE_FATAL("Unknown OS event");
			break;
		}
	}

	return exit;
}

void Device::set_timestep_policy(TimestepPolicy::Enum tp)
{
	if (_timestep_policy == tp)
		return;

	_timestep_policy = tp;
}

void Device::set_timestep_smoothing(u32 num_samples, u32 num_outliers, f32 average_cap)
{
	_delta_time_filter.set_smoothing(num_samples, num_outliers, average_cap);
}

bool FramePacer::begin_frame(s64 now)
{
	if (now < _deadline)
		return false;

	// Drop missed frames after falling a full interval behind.
	if (_deadline == 0 || now - _deadline >= _interval)
		_deadline = now;

	_deadline += _interval;
	return true;
}

void FramePacer::wait()
{
#if !CROWN_PLATFORM_EMSCRIPTEN
	const s64 frequency = time::frequency();
	const s64 min_margin = frequency / 2000;
	const s64 max_margin = frequency*16 / 1000;
	_sleep_margin = max(min_margin, _sleep_margin - frequency / 10000);

	s64 now = time::now();
	for (;;) {
		const s64 sleep_ms = (_deadline - now - _sleep_margin)*1000 / frequency;
		if (sleep_ms <= 0)
			break;

		os::sleep(u32(sleep_ms));
		const s64 woke = time::now();
		const s64 overshoot = woke - now - sleep_ms*frequency / 1000;
		// Limit how much a scheduler stall can increase the spin time.
		_sleep_margin = clamp(overshoot + min_margin, _sleep_margin, max_margin);
		now = woke;
	}

	while (now < _deadline)
		now = time::now();
#endif // if !CROWN_PLATFORM_EMSCRIPTEN
}

bool Device::frame()
{
	if (!CROWN_PLATFORM_EMSCRIPTEN && _frame_pacer._interval > 0)
		_frame_pacer.begin_frame(time::now());

	if (CE_UNLIKELY(process_events() || _quit != 0))
		return true;

	if (CE_UNLIKELY(_paused == 0 && _last_paused == 1)) {
		_last_paused = 0;
		logi(DEVICE, "Resumed");
	} else if (CE_UNLIKELY(_paused == 1 && _last_paused == 0)) {
		_last_paused = 1;
		logi(DEVICE, "Paused");

		// Having the cursor hidden while the game is paused
		// is confusing and should be avoided.
		if (_window)
			_window->set_cursor_mode(CursorMode::NORMAL);
	}

	const bool resized = _width != _prev_width || _height != _prev_height;
	const bool render_scale_changed = _render_scale_override > 0.0f
		&& _render_scale_override != _pipeline->_render_settings.render_scale
		;
	if (CE_UNLIKELY(resized || render_scale_changed)) {
		if (resized) {
			_prev_width = _width;
			_prev_height = _height;
			if (!_options._headless)
				bgfx::reset(_width, _height, (_boot_config.vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE));
		}
		if (render_scale_changed)
			_pipeline->_render_settings.render_scale = _render_scale_override;
		_pipeline->reset(_width, _height);

		if (resized) {
			// Force pipeline reset in one cycle.
			bgfx::frame();
			bgfx::frame();
		}

		// Force redraw.
		++_needs_draw;
	}

	// Only block if redraw is not needed.
	const bool sync = !_needs_draw;
#if !CROWN_PLATFORM_EMSCRIPTEN
	_console_server->execute_message_handlers(sync);
#endif

	if (CE_UNLIKELY(!_needs_draw))
		return false;
	_pipeline->begin_frame();

	const s64 time = time::now();
	const s64 raw_dt_ticks = time - _last_time;
	const f32 raw_dt = f32(time::seconds(raw_dt_ticks));
	s64 sample_dt_ticks = raw_dt_ticks;
	if (CE_UNLIKELY(_frame_delta_time == -1.0f)) {
		// Exclude the startup interval from frame smoothing.
		const s64 interval = _frame_pacer._interval;
		sample_dt_ticks = interval > 0 ? interval : max(s64(1), (time::frequency() + 30) / 60);
	}
	const f32 smoothed_dt = _delta_time_filter.filter(sample_dt_ticks);
	_last_time = time;
	_frame_delta_time = raw_dt;

	profiler_globals::clear();
	ENTER_PROFILE_SCOPE("Device::frame");
	RECORD_FLOAT("device.dt", raw_dt);
	RECORD_FLOAT("device.fps", 1.0f/raw_dt);
	RECORD_FLOAT("device.smoothed_dt", smoothed_dt);
	RECORD_FLOAT("device.smoothed_fps", 1.0f/smoothed_dt);

	f32 dt;
	if (_timestep_policy == TimestepPolicy::SMOOTHED) {
		dt = smoothed_dt;
	} else {
		dt = raw_dt;
	}

	if (CE_LIKELY(_paused == 0)) {
		_pipeline->_elapsed_time += dt;
		_resource_manager->complete_requests();

		{
			const s64 t0 = time::now();
			ArgType::Enum arg_types = ArgType::FLOAT;
			Arg args; args.float_value = dt;
			ENTER_PROFILE_SCOPE("update");
			_lua_environment->call_global("update", &arg_types, &args, 1);
			LEAVE_PROFILE_SCOPE();
			RECORD_FLOAT("lua.update", f32(time::seconds(time::now() - t0)));
		}
		{
			const s64 t0 = time::now();
			ArgType::Enum arg_types = ArgType::FLOAT;
			Arg args; args.float_value = dt;
			ENTER_PROFILE_SCOPE("render");
			_lua_environment->call_global("render", &arg_types, &args, 1);
			LEAVE_PROFILE_SCOPE();
			RECORD_FLOAT("lua.render", f32(time::seconds(time::now() - t0)));
		}

		if (_bgfx_callback->_screenshot_ready) {
			_bgfx_callback->_screenshot_ready = 0;
			ArgType::Enum arg_types = ArgType::STRING;
			Arg args; args.string_value = _bgfx_callback->_screenshot_path.c_str();
			_lua_environment->call_global("screenshot", &arg_types, &args, 1);
		}
	}

	_lua_environment->reset_temporaries();
	if (_input_manager != NULL)
		_input_manager->update();

	const bgfx::Stats *stats = bgfx::getStats();
	RECORD_FLOAT("render.cpu_submit", f32(1000.0*f64(stats->cpuTimeEnd - stats->cpuTimeBegin)/stats->cpuTimerFreq));
	RECORD_FLOAT("render.gpu", f32(1000.0*f64(stats->gpuTimeEnd - stats->gpuTimeBegin)/stats->gpuTimerFreq));
	RECORD_FLOAT("render.wait_submit", f32(1000.0*f64(stats->waitSubmit)/stats->cpuTimerFreq));
	RECORD_FLOAT("render.wait_render", f32(1000.0*f64(stats->waitRender)/stats->cpuTimerFreq));
	RECORD_FLOAT("render.draw_calls", f32(stats->numDraw));
	RECORD_FLOAT("render.compute_calls", f32(stats->numCompute));
	RECORD_FLOAT("render.blit_calls", f32(stats->numBlit));
	RECORD_FLOAT("render.primitives_tri_list", f32(stats->numPrims[bgfx::Topology::TriList]));
	RECORD_FLOAT("render.primitives_tri_strip", f32(stats->numPrims[bgfx::Topology::TriStrip]));
	RECORD_FLOAT("render.primitives_line_list", f32(stats->numPrims[bgfx::Topology::LineList]));
	RECORD_FLOAT("render.primitives_line_strip", f32(stats->numPrims[bgfx::Topology::LineStrip]));
	RECORD_FLOAT("render.primitives_point_list", f32(stats->numPrims[bgfx::Topology::PointList]));
	RECORD_FLOAT("render.texture_memory_mb", f32(f64(stats->textureMemoryUsed)/(1024.0*1024.0)));
	RECORD_FLOAT("render.rt_memory_mb", f32(f64(stats->rtMemoryUsed)/(1024.0*1024.0)));
	RECORD_FLOAT("render.transient_vb_used", f32(stats->transientVbUsed));
	RECORD_FLOAT("render.transient_ib_used", f32(stats->transientIbUsed));
	if (stats->gpuMemoryUsed >= 0)
		RECORD_FLOAT("render.gpu_memory_used_mb", f32(f64(stats->gpuMemoryUsed)/(1024.0*1024.0)));
	if (stats->gpuMemoryMax >= 0)
		RECORD_FLOAT("render.gpu_memory_max_mb", f32(f64(stats->gpuMemoryMax)/(1024.0*1024.0)));
	RECORD_FLOAT("render.textures", f32(stats->numTextures));
	RECORD_FLOAT("render.frame_buffers", f32(stats->numFrameBuffers));
	RECORD_FLOAT("render.programs", f32(stats->numPrograms));
	RECORD_FLOAT("render.shaders", f32(stats->numShaders));
	RECORD_FLOAT("render.uniforms", f32(stats->numUniforms));
	RECORD_FLOAT("render.vertex_buffers", f32(stats->numVertexBuffers));
	RECORD_FLOAT("render.index_buffers", f32(stats->numIndexBuffers));
	RECORD_FLOAT("render.dynamic_vertex_buffers", f32(stats->numDynamicVertexBuffers));
	RECORD_FLOAT("render.dynamic_index_buffers", f32(stats->numDynamicIndexBuffers));
	RECORD_FLOAT("render.vertex_layouts", f32(stats->numVertexLayouts));
	RECORD_FLOAT("render.occlusion_queries", f32(stats->numOcclusionQueries));

	RECORD_FLOAT("memory.default_allocator", f32(default_allocator().total_allocated()));

	LEAVE_PROFILE_SCOPE();
	profiler_globals::flush();

	graph_globals::draw_all(_width, _height);
	stat_globals::draw(_width, _height);

	_pipeline->end_frame();
	u32 screenshot_frame;
	const bool screenshot_pending = _bgfx_callback->submit_screenshot(screenshot_frame, *_pipeline, _prev_width, _prev_height);
	u32 frame = bgfx::frame();
#if CROWN_PLATFORM_EMSCRIPTEN || CROWN_PLATFORM_LINUX || CROWN_PLATFORM_WINDOWS
	static u32 num_frames = 0;
	if (++num_frames == 2)
		splash_progress(1, 1);
#endif
	if (_pipeline->export_pending()) {
		// The queued export runs after the blit on bgfx's render thread.
		// Advance twice so the exported frame is ready even in pumped mode.
		frame = bgfx::frame();
		frame = bgfx::frame();
		_pipeline->finish_export();
	}
	if (screenshot_pending) {
		// ReadTexture runs after rendering. Wait without advancing the Lua world.
		while (s32(frame - screenshot_frame) < 0)
			frame = bgfx::frame();
		_bgfx_callback->finish_screenshot(_prev_width, _prev_height);
	}

	if (_needs_draw-- == 1)
		_needs_draw = (int)!_options._pumped;

	if (!_options._pumped && _window != NULL && !_window->has_focus()) {
		const f64 frame_ms = 1000.0*time::seconds(time::now() - time);
		if (frame_ms < 250.0)
			os::sleep(u32(250.0 - frame_ms));
		if (!CROWN_PLATFORM_EMSCRIPTEN)
			_frame_pacer._deadline = 0;
	} else if (_frame_pacer._interval > 0) {
		_frame_pacer.wait();
	}

	return false;
}

#if CROWN_PLATFORM_EMSCRIPTEN
static void device_frame(void *user_data)
{
	Device *dev = (Device *)user_data;
	if (dev->frame()) {
		emscripten_cancel_main_loop();
		dev->shutdown();
		default_allocator().deallocate(g_platform_data._user_agent);
		g_platform_data._user_agent = NULL;
		emscripten_force_exit(dev->_exit_code);
	}
}

static bool animation_device_frame(f64 timestamp_ms, void *user_data)
{
	Device &dev = *(Device *)user_data;
	const s64 now = s64(timestamp_ms*f64(time::frequency()) / 1000.0);
	if (dev._frame_pacer.begin_frame(now))
		device_frame(user_data);
	return true;
}

static void timed_device_frame(void *user_data)
{
	Device &dev = *(Device *)user_data;
	if (dev._frame_pacer.begin_frame(time::now()))
		device_frame(user_data);

	const s64 frequency = time::frequency();
	const s64 remaining = max(s64(0), dev._frame_pacer._deadline - time::now());
	const s64 delay_ms = (remaining*1000 + frequency - 1) / frequency;
	emscripten_set_timeout(timed_device_frame, f64(delay_ms), user_data);
}
#endif // if CROWN_PLATFORM_EMSCRIPTEN

int Device::main_loop()
{
	s64 run_t0 = time::now();
	u32 init_step = 0;
	const u32 num_init_steps = 9; // Includes the first displayed frame.

	_console_server->register_command_name("pause",   "Pause the engine.",  device_command_pause,   this);
	_console_server->register_command_name("unpause", "Resume the engine.", device_command_unpause, this);
	_console_server->register_command_name("game",    "Pause/resume the engine.", device_command_game, this);
	_console_server->register_command_name("crash",   "Crash the engine.", device_command_crash, this);

	_console_server->register_message_type("resize",                device_message_resize,                this);
	_console_server->register_message_type("frame",                 device_message_frame,                 this);
	_console_server->register_message_type("quit",                  device_message_quit,                  this);
	_console_server->register_message_type("refresh",               device_message_refresh,               this);
	_console_server->register_message_type("release_export_buffer", device_message_release_export_buffer, this);

#if !CROWN_PLATFORM_EMSCRIPTEN
	_console_server->listen(_options._console_port
		, _options._wait_console
		, _options._port_file.empty() ? NULL : _options._port_file.c_str()
		, CROWN_DEFAULT_CONSOLE_PORT
		);
#endif

	http_globals::init(default_allocator());
	bool is_bundle = true;
	if (_options._bundle_url != NULL) {
		_data_filesystem = CE_NEW(_allocator, FilesystemHttp)(default_allocator(), _options._bundle_url);
	} else {
#if CROWN_PLATFORM_ANDROID
		_data_filesystem = CE_NEW(_allocator, FilesystemApk)(default_allocator(), (AAssetManager *)g_platform_data._android_asset_manager);
#else
		_data_filesystem = CE_NEW(_allocator, FilesystemDisk)(default_allocator());
		char cwd[1024];
		const char *data_dir = NULL;

		if (_options._bundle_dir.empty() && _options._data_dir.empty()) {
			data_dir = os::getcwd(cwd, sizeof(cwd));
		} else {
			if (!_options._bundle_dir.empty()) {
				data_dir = _options._bundle_dir.c_str();
			} else {
				is_bundle = false;
				if (!_options._data_dir.empty())
					data_dir = _options._data_dir.c_str();
				else
					data_dir = os::getcwd(cwd, sizeof(cwd));
			}
		}

		((FilesystemDisk *)_data_filesystem)->set_prefix(data_dir);
#endif // if CROWN_PLATFORM_ANDROID
	}

	logi(DEVICE, "Crown %s %s %s", CROWN_VERSION, CROWN_PLATFORM_NAME, CROWN_ARCH_NAME);

	_shader_manager   = CE_NEW(_allocator, ShaderManager)(default_allocator());

	_resource_loader  = CE_NEW(_allocator, ResourceLoader)(*_data_filesystem, is_bundle);
	_resource_loader->register_fallback(RESOURCE_TYPE_FONT,             STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_MESH,             STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_TEXTURE,          STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_MATERIAL,         STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_MESH_SKELETON,    STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_MESH_ANIMATION,   STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_SHADER,           STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_SOUND,            STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_SPRITE,           STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_SPRITE_ANIMATION, STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_STATE_MACHINE,    STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));
	_resource_loader->register_fallback(RESOURCE_TYPE_UNIT,             STRING_ID_64("core/fallback/fallback", 0xd09058ae71962248));

	_resource_manager = CE_NEW(_allocator, ResourceManager)(*_resource_loader);
	_resource_manager->register_type(RESOURCE_TYPE_CONFIG,           RESOURCE_VERSION_CONFIG,           config_resource_internal::load,  config_resource_internal::unload,  NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_FONT,             RESOURCE_VERSION_FONT,             NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_LEVEL,            RESOURCE_VERSION_LEVEL,            NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_MATERIAL,         RESOURCE_VERSION_MATERIAL,         NULL,                            NULL,                              material_resource_internal::online, material_resource_internal::offline);
	_resource_manager->register_type(RESOURCE_TYPE_MESH,             RESOURCE_VERSION_MESH,             mesh_resource_internal::load,    mesh_resource_internal::unload,    mesh_resource_internal::online,     mesh_resource_internal::offline);
	_resource_manager->register_type(RESOURCE_TYPE_MESH_SKELETON,    RESOURCE_VERSION_MESH_SKELETON,    NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_MESH_ANIMATION,   RESOURCE_VERSION_MESH_ANIMATION,   NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_PACKAGE,          RESOURCE_VERSION_PACKAGE,          package_resource_internal::load, NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_PHYSICS_CONFIG,   RESOURCE_VERSION_PHYSICS_CONFIG,   NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_RENDER_CONFIG,    RESOURCE_VERSION_RENDER_CONFIG,    NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_STAT_CONFIG,      RESOURCE_VERSION_STAT_CONFIG,      NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_SCRIPT,           RESOURCE_VERSION_SCRIPT,           NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_SHADER,           RESOURCE_VERSION_SHADER,           NULL,                            NULL,                              shader_resource_internal::online,   shader_resource_internal::offline);
	_resource_manager->register_type(RESOURCE_TYPE_SOUND,            RESOURCE_VERSION_SOUND,            NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_SPRITE,           RESOURCE_VERSION_SPRITE,           NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_SPRITE_ANIMATION, RESOURCE_VERSION_SPRITE_ANIMATION, NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_STATE_MACHINE,    RESOURCE_VERSION_STATE_MACHINE,    NULL,                            NULL,                              NULL,                               NULL);
	_resource_manager->register_type(RESOURCE_TYPE_TEXTURE,          RESOURCE_VERSION_TEXTURE,          texture_resource_internal::load, texture_resource_internal::unload, texture_resource_internal::online,  texture_resource_internal::offline);
	_resource_manager->register_type(RESOURCE_TYPE_UNIT,             RESOURCE_VERSION_UNIT,             NULL,                            NULL,                              NULL,                               NULL);

	_material_manager = CE_NEW(_allocator, MaterialManager)(default_allocator(), *_resource_manager, *_shader_manager);

	// Read config
	{
		TempAllocator512 ta;
		DynamicString boot_dir(ta);
		if (_options._boot_dir != NULL) {
			boot_dir += _options._boot_dir;
			boot_dir += '/';
		}
		boot_dir += CROWN_BOOT_CONFIG;

		const StringId64 config_name(boot_dir.c_str());

		_resource_manager->load(NULL, RESOURCE_TYPE_CONFIG, config_name, 0);
		while (!_resource_manager->can_get(RESOURCE_TYPE_CONFIG, config_name)) {
			_resource_manager->complete_requests();
		}

		_boot_config.parse((char *)_resource_manager->get(RESOURCE_TYPE_CONFIG, config_name));
		_resource_manager->unload(RESOURCE_TYPE_CONFIG, config_name);
	}

	if (_options._no_splash)
		_boot_config.splash = false;

	_renderer_type = _options._renderer_type.has_changed()
		? _options._renderer_type.value()
		: _boot_config.renderer_type
		;

	// Read user config if any.
	if (!_boot_config.user_config.empty()) {
		TempAllocator256 ta;
		DynamicString user_config_expanded(ta);

		if (!path::expand(user_config_expanded, _boot_config.user_config.c_str())) {
			loge(DEVICE, "Unable to expand user_config: '%s'", _boot_config.user_config.c_str());
		} else {
			FilesystemDisk fs(default_allocator());
			fs.set_prefix(path::parent_dir(_boot_config.user_config.c_str()));

			File *file = fs.open(user_config_expanded.c_str(), FileOpenMode::READ);
			if (!file->is_open()) {
				loge(DEVICE, "Unable to open user_config: '%s'", user_config_expanded.c_str());
			} else {
				_user_config.load(file);
			}
			fs.close(*file);
		}
	}

	splash_progress(++init_step, num_init_steps);

	// Init all remaining subsystems
	if (!_options._headless)
		_display = display::create(_allocator);

	if (_options._window_width.has_changed() || _options._window_height.has_changed()) {
		_width  = _options._window_width.value();
		_height = _options._window_height.value();
	} else {
		_width  = _boot_config.window_w;
		_height = _boot_config.window_h;
	}

	if (!_options._headless) {
		_window = window::create(_allocator);
		_window->open(_options._window_x
			, _options._window_y
			, _width
			, _height
			, _options._parent_window
			);
		_window->set_title(_boot_config.window_title.c_str());
#if CROWN_PLATFORM_LINUX
		splash_progress(init_step, num_init_steps);
#endif
		if (!_options._hidden)
			_window->show();
		_window->set_fullscreen(_boot_config.fullscreen);
	}

	_bgfx_allocator = CE_NEW(_allocator, BgfxAllocator)(default_allocator());
	_bgfx_callback  = CE_NEW(_allocator, BgfxCallback)(default_allocator());

	bgfx::Init init;
	init.resolution.width  = _options._headless ? 0 : _width;
	init.resolution.height = _options._headless ? 0 : _height;
	init.resolution.reset  = _boot_config.vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;
#if CROWN_PLATFORM_EMSCRIPTEN || CROWN_PLATFORM_LINUX
	// Avoids gray text fringe on HTML5 and translucent window on OpenGL + Wayland.
	// But it makes the d3d11 renderer on Windows fail at initialization.
	init.resolution.formatColor = bgfx::TextureFormat::RGB8;
#endif
	init.callback  = _bgfx_callback;
	init.allocator = _bgfx_allocator;
	if (_window != NULL) {
		init.platformData.ndt = _window->native_display();
		init.platformData.nwh = _window->native_handle();
		init.platformData.type = (bgfx::NativeWindowHandleType::Enum)(uintptr_t)_window->native_handle_type();
	}
	init.vendorId = BGFX_PCI_ID_NONE;
	init.deviceId = _boot_config.device_id;
	init.type = renderer_type_to_bgfx(_renderer_type);

	bool bgfx_success = bgfx::init(init);

	if (!bgfx_success
		|| (init.type != bgfx::RendererType::Count && bgfx::getCaps()->rendererType != init.type)
		) {
		loge(DEVICE, "Failed to init rendering subsystem");

		CE_DELETE(_allocator, _resource_manager);
		CE_DELETE(_allocator, _resource_loader);
		CE_DELETE(_allocator, _material_manager);
		CE_DELETE(_allocator, _shader_manager);

		if (bgfx_success)
			bgfx::shutdown();

		CE_DELETE(_allocator, _bgfx_callback);
		CE_DELETE(_allocator, _bgfx_allocator);

		if (_window != NULL) {
			_window->close();
			window::destroy(_allocator, *_window);
		}
		if (_display != NULL)
			display::destroy(_allocator, *_display);

		CE_DELETE(_allocator, _data_filesystem);
		http_globals::shutdown();

		_allocator.clear();
		return EXIT_FAILURE;
	}

	splash_progress(++init_step, num_init_steps);

	{
		DynamicString save_dir(default_allocator());
		if (!_boot_config.save_dir.empty()
			&& !path::expand(save_dir, _boot_config.save_dir.c_str())
			)
			loge(DEVICE, "Unable to expand save_dir: '%s'", _boot_config.save_dir.c_str());
		save_game_globals::init(default_allocator(), save_dir.c_str());
	}

	if (!_options._headless)
		_input_manager = CE_NEW(_allocator, InputManager)(default_allocator());
	_unit_manager     = CE_NEW(_allocator, UnitManager)(default_allocator());
	_lua_environment  = CE_NEW(_allocator, LuaEnvironment)();
	_lua_environment->register_console_commands(*_console_server);

	sound_world::init();
	splash_progress(++init_step, num_init_steps);

	// Load boot package.
	_boot_package = create_resource_package(_boot_config.boot_package_name);
	_boot_package->load();
	_boot_package->flush();
	splash_progress(++init_step, num_init_steps);

	// Load render config package.
	if (_options._render_config != NULL)
		_boot_config.render_config_name = StringId64(_options._render_config);

	_render_config_package = create_resource_package(_boot_config.render_config_name);
	_render_config_package->load();
	_render_config_package->flush();

	_render_config_resource = (RenderConfigResource *)_resource_manager->get(RESOURCE_TYPE_RENDER_CONFIG, _boot_config.render_config_name);

	_stat_config_package = create_resource_package(_boot_config.stat_config_name);
	_stat_config_package->load();
	_stat_config_package->flush();

	const StatConfigResource *stat_config_resource = (const StatConfigResource *)_resource_manager->get(RESOURCE_TYPE_STAT_CONFIG, _boot_config.stat_config_name);
	splash_progress(++init_step, num_init_steps);

	physics_globals::init(_allocator, default_allocator(), *_console_server, &_boot_config.physics_settings);

	_lua_environment->load_libs();
	_lua_environment->require(_boot_config.boot_script_name.c_str());
	_lua_environment->execute_string(_options._lua_string.c_str());
	splash_progress(++init_step, num_init_steps);

	_pipeline = CE_NEW(_allocator, Pipeline)(*_shader_manager);
	_pipeline->create(_width
		, _height
		, merged_render_settings(this)
		, _options._export_path.empty() ? NULL : _options._export_path.c_str()
		, _options._headless ? PipelineOutput::OFFSCREEN : PipelineOutput::WINDOW
		);

	stat_globals::init(_allocator
		, *_resource_manager
		, *_shader_manager
		, *_material_manager
		, *_pipeline
		, *_console_server
		, stat_config_resource
		);

	graph_globals::init(_allocator, *_pipeline, *_console_server);
	splash_progress(++init_step, num_init_steps);

	logi(DEVICE, "Initialized in " TIME_FMT, time::seconds(time::now() - run_t0));

	_lua_environment->call_global("init");
	splash_progress(++init_step, num_init_steps);

	_prev_width = _width;
	_prev_height = _height;
	_last_time = time::now();

	const s64 fps = target_frame_rate();
	if (fps > 0)
		_frame_pacer._interval = max(s64(1), (time::frequency() + fps / 2) / fps);

#if CROWN_PLATFORM_EMSCRIPTEN
	if (_frame_pacer._interval > 0) {
		if (g_platform_data._has_animation_frame)
			emscripten_request_animation_frame_loop(animation_device_frame, this);
		else
			emscripten_set_timeout(timed_device_frame, 0.0, this);
		emscripten_exit_with_live_runtime();
	}
	emscripten_set_main_loop_arg(device_frame, this, 0, true);
#else
	while (!frame()) { }
#endif

	shutdown();
	return _exit_code;
}

void Device::shutdown()
{
	_lua_environment->call_global("shutdown");

	u32 screenshot_frame;
	if (_bgfx_callback->submit_screenshot(screenshot_frame, *_pipeline, _prev_width, _prev_height)) {
		while (s32(bgfx::frame() - screenshot_frame) < 0) { }
		_bgfx_callback->finish_screenshot(_prev_width, _prev_height);
	}

	stat_globals::shutdown();

	_stat_config_package->unload();
	destroy_resource_package(*_stat_config_package);

	_render_config_package->unload();
	destroy_resource_package(*_render_config_package);

	_boot_package->unload();
	destroy_resource_package(*_boot_package);

	physics_globals::shutdown(_allocator, default_allocator());
	sound_world::shutdown();
	graph_globals::shutdown();

	_pipeline->destroy();
	_pipeline->destroy_exports();
	bgfx::frame(); // Wait for pending uploads to finish.
	CE_DELETE(_allocator, _pipeline);
	CE_DELETE(_allocator, _lua_environment);
	save_game_globals::shutdown();
	CE_DELETE(_allocator, _unit_manager);
	CE_DELETE(_allocator, _input_manager);
	CE_DELETE(_allocator, _resource_manager);
	CE_DELETE(_allocator, _resource_loader);
	CE_DELETE(_allocator, _material_manager);
	CE_DELETE(_allocator, _shader_manager);

	bgfx::shutdown();
	CE_DELETE(_allocator, _bgfx_callback);
	CE_DELETE(_allocator, _bgfx_allocator);

	if (_window != NULL) {
		_window->close();
		window::destroy(_allocator, *_window);
	}
	if (_display != NULL)
		display::destroy(_allocator, *_display);

	CE_DELETE(_allocator, _data_filesystem);
	http_globals::shutdown();

	_allocator.clear();
}

void Device::quit(int exit_code)
{
	_exit_code = exit_code & 0xff;
	_quit = 1;
}

void Device::open_uri(const char *uri)
{
	crown::open_uri(uri);
}

int Device::argc() const
{
	return _options._argc;
}

const char **Device::argv() const
{
	return (const char **)_options._argv;
}

const char *Device::user_agent() const
{
	return g_platform_data._user_agent;
}

void Device::pause()
{
	_paused = 1;
}

void Device::unpause()
{
	_paused = 0;
}

void Device::resolution(u16 &width, u16 &height)
{
	width = _width;
	height = _height;
}

s32 Device::target_frame_rate() const
{
	return _options._pumped || _boot_config.target_frame_rate <= 0
		? -1
		: _boot_config.target_frame_rate
		;
}

f32 Device::frame_delta_time() const
{
	return _frame_delta_time == -1.0f ? 0.0f : _frame_delta_time;
}

void Device::set_render_scale(f32 scale)
{
	_render_scale_override = scale;
}

void Device::render(World &world, UnitId camera_unit)
{
	ScopedProfileScope scope("Device::render");

	CameraId camera = world.camera_instance(camera_unit);

	const f32 aspect_ratio = (_boot_config.aspect_ratio == -1.0f
		? (f32)_width/(f32)_height
		: _boot_config.aspect_ratio
		);
	const Matrix4x4 view = world.camera_view_matrix(camera);
	const Matrix4x4 proj = world.camera_projection_matrix(camera, aspect_ratio);
	const Matrix4x4 cull_proj = world.camera_projection_matrix(camera, aspect_ratio, ProjectionType::COUNT, true);
	const Matrix4x4 persp = world.camera_projection_matrix(camera, aspect_ratio, ProjectionType::PERSPECTIVE);
	const Vector4 viewport = { 0.0f, 0.0f, (f32)_width, (f32)_height };

	world.render(view, cull_proj, persp, viewport);
	_pipeline->render(_width, _height, view, proj);
}

World *Device::create_world()
{
	World *world = CE_NEW(default_allocator(), World)(default_allocator()
		, *_resource_manager
		, *_shader_manager
		, *_material_manager
		, *_unit_manager
		, *_lua_environment
		, *_pipeline
		);

	list::add(world->_node, _worlds);
	return world;
}

void Device::destroy_world(World &world)
{
	list::remove(world._node);
	CE_DELETE(default_allocator(), &world);
}

ResourcePackage *Device::create_resource_package(StringId64 id)
{
	return CE_NEW(default_allocator(), ResourcePackage)(id, *_resource_manager);
}

void Device::destroy_resource_package(ResourcePackage &rp)
{
	CE_DELETE(default_allocator(), &rp);
}

void Device::refresh(const char *json)
{
#if CROWN_CAN_RELOAD
	TempAllocator4096 ta;
	JsonObject obj(ta);
	JsonArray list(ta);
	DynamicString type(ta);
	sjson::parse(obj, json);

	bool refresh_lua = false;
	sjson::parse_array(list, obj["list"]);
	for (u32 i = 0; i < array::size(list); ++i) {
		DynamicString resource(ta);
		sjson::parse_string(resource, list[i]);

		const char *type = resource_type(resource.c_str());
		const u32 len = resource_name_length(type, resource.c_str());

		StringId64 resource_type(type);
		StringId64 resource_name(resource.c_str(), len);
		bool is_type_reloadable = resource_type == RESOURCE_TYPE_SCRIPT
			|| resource_type == RESOURCE_TYPE_TEXTURE
			|| resource_type == RESOURCE_TYPE_SHADER
			|| resource_type == RESOURCE_TYPE_FONT
			|| resource_type == RESOURCE_TYPE_MATERIAL
			|| resource_type == RESOURCE_TYPE_MESH
			|| resource_type == RESOURCE_TYPE_MESH_ANIMATION
			|| resource_type == RESOURCE_TYPE_RENDER_CONFIG
			|| resource_type == RESOURCE_TYPE_SOUND
			|| resource_type == RESOURCE_TYPE_SPRITE
			|| resource_type == RESOURCE_TYPE_SPRITE_ANIMATION
			|| resource_type == RESOURCE_TYPE_UNIT
			|| resource_type == RESOURCE_TYPE_STATE_MACHINE
			|| resource_type == RESOURCE_TYPE_STAT_CONFIG
			;

		if (is_type_reloadable
			&& _resource_manager->can_get(resource_type, resource_name, ResourceManager::CanGetFlags::STRICT)
			) {
			const void *old_resource = _resource_manager->get(resource_type, resource_name);
			const void *new_resource = _resource_manager->reload(resource_type, resource_name);

			if (resource_type == RESOURCE_TYPE_SCRIPT) {
				refresh_lua = true;
			} else if (resource_type == RESOURCE_TYPE_TEXTURE) {
				_material_manager->reload_textures((TextureResource *)old_resource, (TextureResource *)new_resource);

				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->_render_world->reload_light_cookies((TextureResource *)old_resource, (TextureResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_SHADER) {
				_pipeline->reload_shaders((ShaderResource *)old_resource, (ShaderResource *)new_resource);
				_material_manager->reload_shaders((ShaderResource *)old_resource, (ShaderResource *)new_resource);
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					RenderWorld::MeshManager &mesh = w->_render_world->_mesh_manager;
					for (u32 i = 0; i < mesh._data.size; ++i)
						mesh.update_draw_bindings(i);
				}
			} else if (resource_type == RESOURCE_TYPE_MATERIAL) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->reload_materials((MaterialResource *)old_resource, (MaterialResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_STAT_CONFIG) {
				stat_globals::reload((const StatConfigResource *)new_resource);
			} else if (resource_type == RESOURCE_TYPE_MESH) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->_render_world->reload_meshes((MeshResource *)old_resource, (MeshResource *)new_resource);
					w->_physics_world->reload_meshes((MeshResource *)old_resource, (MeshResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_MESH_ANIMATION) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					mesh_animation_player::reload(*w->_mesh_animation_player, (const MeshAnimationResource *)old_resource, (const MeshAnimationResource *)new_resource);
					w->_animation_state_machine->reload((const MeshAnimationResource *)old_resource, (const MeshAnimationResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_RENDER_CONFIG) {
				if (_render_config_resource == old_resource) {
					_render_config_resource = (RenderConfigResource *)new_resource;
					_pipeline->destroy();
					_pipeline->create(_width
						, _height
						, merged_render_settings(this)
						, _options._export_path.empty() ? NULL : _options._export_path.c_str()
						, _pipeline->_output
						);
				}
			} else if (resource_type == RESOURCE_TYPE_SPRITE) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->_render_world->reload_sprites((SpriteResource *)old_resource, (SpriteResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_SPRITE_ANIMATION) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->_animation_state_machine->reload((const SpriteAnimationResource *)old_resource, (const SpriteAnimationResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_SOUND) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->_sound_world->reload_sounds((const SoundResource *)old_resource, (const SoundResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_UNIT) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->reload_units((UnitResource *)old_resource, (UnitResource *)new_resource);
				}
			} else if (resource_type == RESOURCE_TYPE_STATE_MACHINE) {
				ListNode *cur;
				list_for_each(cur, &_worlds)
				{
					World *w = (World *)container_of(cur, World, _node);
					w->_animation_state_machine->reload((const StateMachineResource *)old_resource, (const StateMachineResource *)new_resource);
				}
			}
		}
	}

	if (array::size(list)) {
		if (refresh_lua)
			_lua_environment->reload();
	}

	if (_paused)
		unpause();
#else
	CE_UNUSED(json);
#endif // if CROWN_CAN_RELOAD
}

void Device::screenshot(const char *path)
{
	if (path[0] == '\0')
		return;

	if (_options._headless) {
		if (!_bgfx_callback->_readback_path.empty())
			return;
		_bgfx_callback->_readback_path = path;
	} else {
		bgfx::requestScreenShot(BGFX_INVALID_HANDLE, path);
	}
	++_needs_draw; // 1 frame for the request to be fulfilled.
}

Device *_device = NULL;

int main_runtime(const DeviceOptions &opts)
{
	CE_ASSERT(_device == NULL, "Crown already initialized");
	console_server_globals::init();
	_device = CE_NEW(default_allocator(), Device)(opts, *console_server());
	int ec = _device->main_loop();
	CE_DELETE(default_allocator(), _device);
	_device = NULL;
	console_server_globals::shutdown();
	return ec;
}

Device *device()
{
	return crown::_device;
}

} // namespace crown
