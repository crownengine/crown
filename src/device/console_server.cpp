/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: MIT
 */

#include "config.h"
#include "core/containers/array.inl"
#include "core/containers/hash_map.inl"
#include "core/containers/vector.inl"
#include "core/fifo.h"
#include "core/filesystem/file_buffer.inl"
#include "core/filesystem/filesystem_disk.h"
#include "core/filesystem/path.h"
#include "core/filesystem/reader_writer.inl"
#include "core/json/json_object.inl"
#include "core/json/sjson.h"
#include "core/math/random.inl"
#include "core/memory/temp_allocator.inl"
#include "core/network/ip_address.h"
#include "core/strings/dynamic_string.inl"
#include "core/strings/string_id.inl"
#include "core/strings/string_stream.inl"
#include "core/strings/string_view.inl"
#include "core/time.h"
#include "core/thread/scoped_mutex.inl"
#include "device/console_server.h"
#include "device/log.h"
#include <stb_sprintf.h>

LOG_SYSTEM(CONSOLE_SERVER, "console_server")

namespace crown
{
namespace console_server_internal
{
	struct AutoBindResult
	{
		u32 tries;
		u32 elapsed_ms;
		bool success;
	};

	static bool write_port_file(FilesystemDisk &fs, const char *file, u16 port)
	{
		CE_ASSERT(file != NULL, "Port file must be != NULL");

		TempAllocator1024 ta;
		DynamicString tmp_file(ta);
		tmp_file += file;
		tmp_file += ".tmp";

		StringStream ss(ta);
		ss << port << "\n";
		const char *port_str = string_stream::c_str(ss);
		const u32 port_str_len = strlen32(port_str);

		File *fp = fs.open(tmp_file.c_str(), FileOpenMode::WRITE);
		if (!fp->is_open()) {
			fs.close(*fp);
			loge(CONSOLE_SERVER, "Could not open port file `%s`", tmp_file.c_str());
			return false;
		}

		if (fp->write(port_str, port_str_len) != port_str_len) {
			fs.close(*fp);
			fs.delete_file(tmp_file.c_str());
			loge(CONSOLE_SERVER, "Could not write port file `%s`", tmp_file.c_str());
			return false;
		}

		fs.close(*fp);

		const RenameResult rr = fs.rename(tmp_file.c_str(), file);
		if (rr.error != RenameResult::SUCCESS) {
			fs.delete_file(tmp_file.c_str());
			loge(CONSOLE_SERVER, "Could not rename port file `%s` -> `%s`"
				, tmp_file.c_str()
				, file
				);
			return false;
		}

		return true;
	}

	static AutoBindResult bind_auto_port(u16 *port, ConsoleServer &cs)
	{
		CE_ENSURE(port != NULL);

		AutoBindResult abr = {};

		const s64 t0 = time::now();
		const u32 span = CROWN_CONSOLE_PORT_AUTO_MAX - CROWN_CONSOLE_PORT_AUTO_MIN + 1;
		const u32 max_tries = min((u32)CROWN_CONSOLE_PORT_AUTO_MAX_TRIES, span);

		Random random;
		const u32 start = (u32)random.integer((s32)span);
		for (u32 i = 0; abr.tries < max_tries; ++i) {
			if (abr.tries > 0) {
				abr.elapsed_ms = (u32)(time::seconds(time::now() - t0) * 1000.0);
				if (abr.elapsed_ms >= CROWN_CONSOLE_PORT_AUTO_MAX_MS)
					break;
			}

			++abr.tries;
			const u16 candidate = (u16)(CROWN_CONSOLE_PORT_AUTO_MIN + ((start + i) % span));
			const BindResult br = cs._server.bind(candidate);
			if (br.error == BindResult::SUCCESS) {
				*port = candidate;
				abr.success = true;
				break;
			}
		}

		abr.elapsed_ms = (u32)(time::seconds(time::now() - t0) * 1000.0);
		return abr;
	}

	static void message_command(ConsoleServer &cs, u32 client_id, char *json, void *user_data)
	{
		CE_UNUSED(user_data);
		TempAllocator4096 ta;
		JsonObject obj(ta);
		JsonArray args(ta);

		sjson::parse(obj, json);
		const char *values = obj["args"];
		if (values != NULL) {
			if (sjson::type(values) != JsonValueType::ARRAY) {
				cs.error(client_id, "Invalid command arguments");
				return;
			}
			sjson::parse_array(args, values);
		}

		// Overwrite each opening quote so we can reuse the pointers as argv.
		for (u32 i = 0; i < array::size(args); ++i) {
			char *arg = json + (args[i] - json);
			if (!sjson::parse_string_in_place(arg, obj._end)) {
				cs.error(client_id, "Invalid command argument");
				return;
			}
		}

		const char *err = cs.execute_command(array::size(args), array::begin(args));
		if (err != NULL)
			cs.error(client_id, err);
	}

	static const char *command_help(int argc, const char *const *argv, void *user_data)
	{
		CE_UNUSED(argv);
		const ConsoleServer &cs = *(const ConsoleServer *)user_data;

		if (argc != 1)
			return "Usage: help";

		u32 longest = 0;

		auto cur = hash_map::begin(cs._commands);
		auto end = hash_map::end(cs._commands);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(cs._commands, cur);

			if (longest < strlen32(cur->second.name))
				longest = strlen32(cur->second.name);
		}

		cur = hash_map::begin(cs._commands);
		end = hash_map::end(cs._commands);
		for (; cur != end; ++cur) {
			HASH_MAP_SKIP_HOLE(cs._commands, cur);

			logi(CONSOLE_SERVER, "%s%*s%s"
				, cur->second.name
				, longest - strlen32(cur->second.name) + 4
				, " "
				, cur->second.brief
				);
		}

		return NULL;
	}

	static u32 add_client(ConsoleServer &cs, const TCPSocket &socket)
	{
		ScopedMutex scoped_mutex(cs._clients_mutex);

		ConsoleServer::Client client;
		client.socket = socket;
		client.id = cs._next_client_id++;
		vector::push_back(cs._clients, client);

		return client.id;
	}

	static void remove_client_by_socket(ConsoleServer &cs, const TCPSocket &socket)
	{
		ScopedMutex scoped_mutex(cs._clients_mutex);

		const u32 last = vector::size(cs._clients) - 1;
		for (u32 cc = 0; cc < vector::size(cs._clients); ++cc) {
			if (cs._clients[cc].socket == socket) {
				cs._clients[cc] = cs._clients[last];
				vector::pop_back(cs._clients);
				return;
			}
		}
	}

	static u32 get_client_id(ConsoleServer &cs, const TCPSocket &socket)
	{
		ScopedMutex scoped_mutex(cs._clients_mutex);

		const u32 num_clients = vector::size(cs._clients);
		for (u32 cc = 0; cc < num_clients; ++cc) {
			if (cs._clients[cc].socket == socket)
				return cs._clients[cc].id;
		}

		return UINT32_MAX;
	}

	static bool get_socket_by_id(TCPSocket *socket, ConsoleServer &cs, u32 id)
	{
		ScopedMutex scoped_mutex(cs._clients_mutex);

		const u32 num_clients = vector::size(cs._clients);
		for (u32 cc = 0; cc < num_clients; ++cc) {
			if (cs._clients[cc].id == id) {
				*socket = cs._clients[cc].socket;
				return true;
			}
		}

		return false;
	}

} // namespace console_server_internal

ConsoleServer::ConsoleServer(Allocator &a)
	: _port(UINT16_MAX)
	, _next_client_id(0)
	, _clients(a)
	, _messages(a)
	, _commands(a)
	, _thread_exit(false)
	, _input_0(a)
	, _input_1(a)
	, _input_write(&_input_0)
	, _input_read(&_input_1)
	, _output_0(a)
	, _output_1(a)
	, _output_write(&_output_0)
	, _output_read(&_output_1)
{
	this->register_message_type("command", console_server_internal::message_command, NULL);
	this->register_command_name("help", "List all commands.", console_server_internal::command_help, this);
}

bool ConsoleServer::listen(u16 port, bool wait, const char *port_file, u16 default_port)
{
	_port = UINT16_MAX;

	TempAllocator1024 ta;
	FilesystemDisk fs(ta);
	const char *file = NULL;
	const bool is_pipe = port_file != NULL && Fifo::is_fifo(port_file);

	if (port_file != NULL && !is_pipe) {
		const StringView parent = path::parent_dir(port_file);
		CE_ASSERT(parent.length() > 0, "Port file path must include a parent directory");

		DynamicString prefix(ta);
		prefix = parent;
		fs.set_prefix(prefix.c_str());

		file = path::basename(port_file);
	}

	u16 chosen_port = UINT16_MAX;
	if (port != 0) {
		const BindResult br = _server.bind(port);
		if (br.error != BindResult::SUCCESS) {
			if (file != NULL)
				fs.delete_file(file);
			logw(CONSOLE_SERVER
				, "Could not bind console port %u: continuing without console"
				, port
				);
			return true;
		}
		chosen_port = port;
	} else {
		if (default_port != 0) {
			const BindResult br = _server.bind(default_port);
			if (br.error == BindResult::SUCCESS)
				chosen_port = default_port;
		}

		if (chosen_port == UINT16_MAX) {
			const console_server_internal::AutoBindResult abr = console_server_internal::bind_auto_port(&chosen_port, *this);
			if (!abr.success) {
				if (file != NULL)
					fs.delete_file(file);
				logw(CONSOLE_SERVER
					, "Could not find open console port in range [%u, %u] after %u tries in %u ms: continuing without console"
					, CROWN_CONSOLE_PORT_AUTO_MIN
					, CROWN_CONSOLE_PORT_AUTO_MAX
					, abr.tries
					, abr.elapsed_ms
					);
				return true;
			}
		}
	}

	_port = chosen_port;
	_server.listen(5);

	if (is_pipe) {
		Fifo fifo;
		char data[8];
		const int size = stbsp_snprintf(data, sizeof(data), "%u\n", unsigned(_port));
		if (fifo.open(port_file) != 0 || fifo.write(data, size) != size || fifo.flush() != 0) {
			loge(CONSOLE_SERVER, "Could not write console port to pipe `%s`", port_file);
			_server.close();
			_port = UINT16_MAX;
			return false;
		}
	}
	if (file != NULL && !console_server_internal::write_port_file(fs, file, _port)) {
		_server.close();
		_port = UINT16_MAX;
		return false;
	}

	_active_socket_set.set(&_server);

	_input_thread.start([](void *thiz) { return ((ConsoleServer *)thiz)->run_input_thread(); }, this);
	_output_thread.start([](void *thiz) { return ((ConsoleServer *)thiz)->run_output_thread(); }, this);

	// Wait for real clients to connect.
	if (wait)
		_client_connected.wait();

	return true;
}

void ConsoleServer::shutdown()
{
	if (!_server.is_open())
		return;

	_output_mutex.lock();
	_thread_exit.store(true);
	_output_condition.signal();
	_output_mutex.unlock();

	// Unlock input thread if it is stuck inside the select().
	_handlers_semaphore.post();
	if (_input_thread.is_running())
		_input_thread.stop();

	// Unlock execute_message_handlers in sync mode.
	_input_semaphore.post();

	if (_output_thread.is_running())
		_output_thread.stop();

	ScopedMutex scoped_mutex(_clients_mutex);
	for (u32 i = 0; i < vector::size(_clients); ++i)
		_clients[i].socket.close();

	_server.close();
}

void ConsoleServer::send(u32 client_id, const char *json)
{
	TCPSocket socket;
	if (!console_server_internal::get_socket_by_id(&socket, *this, client_id))
		return;

	const u32 msg_len = strlen32(json);

	_output_mutex.lock();
	FileBuffer fb(*_output_write);
	fb.seek_to_end();
	BinaryWriter bw(fb);
	bw.write(client_id);
	bw.write(msg_len);
	bw.write(json, msg_len);
	_output_condition.signal();
	_output_mutex.unlock();
}

void ConsoleServer::error(u32 client_id, const char *msg)
{
	TempAllocator4096 ta;
	StringStream ss(ta);
	ss << "{\"type\":\"error\",\"message\":\"" << msg << "\"}";
	send(client_id, string_stream::c_str(ss));
}

void ConsoleServer::broadcast(const char *json)
{
	TempAllocator4096 ta;
	Array<u32> clients(ta);

	{
		ScopedMutex scoped_mutex(_clients_mutex);

		const u32 num_clients = vector::size(_clients);
		array::reserve(clients, num_clients);
		for (u32 i = 0; i < num_clients; ++i)
			array::push_back(clients, _clients[i].id);
	}

	for (u32 i = 0; i < array::size(clients); ++i)
		send(clients[i], json);
}

const char *ConsoleServer::execute_command(int argc, const char *const *argv)
{
	if (argc == 0)
		return "Missing command name";

	const StringId32 name(argv[0]);
	CommandData missing;
	missing.command_function = NULL;
	const CommandData &cmd = hash_map::get(_commands, name, missing);
	if (cmd.command_function == NULL)
		return "Command not found";

	return cmd.command_function(argc, argv, cmd.user_data);
}

void ConsoleServer::execute_message_handlers(bool sync)
{
	bool locked = true;
	if (sync)
		_input_semaphore.wait();
	else
		locked = _input_semaphore.try_wait();

	if (!locked)
		return;

	Buffer *temp = _input_read;
	_input_read = _input_write;
	_input_write = temp;
	_handlers_semaphore.post();

	// Do not execute message handlers at exit, because when _thread_exit is
	// set by shutdown(), handlers may reference stale objects.
	if (_thread_exit)
		return;

	FileBuffer fb(*_input_read);
	BinaryReader br(fb);
	while (!fb.end_of_file()) {
		// Read client, message size and message.
		u32 client_id;
		u32 msg_len;
		br.read(client_id);
		br.read(msg_len);
		char *msg = array::begin(*_input_read) + fb.position();
		br.skip(msg_len);

		if (msg_len > 0) {
			// Process the message if any.
			JsonObject obj(default_allocator());
			sjson::parse(obj, msg);

			if (!json_object::has(obj, "type")) {
				error(client_id, "Missing command type");
				continue;
			}

			// Find handler for the message type.
			TempAllocator256 ta;
			DynamicString command_type(ta);
			sjson::parse_string(command_type, obj["type"]);

			CommandData cmd;
			cmd.message_function = NULL;
			cmd.user_data = NULL;
			cmd = hash_map::get(_messages
				, command_type.to_string_id()
				, cmd
				);
			if (!cmd.message_function) {
				TempAllocator256 err_ta;
				StringStream err_msg(err_ta);
				err_msg << "Unknown command type '" << command_type.c_str() << "'";
				error(client_id, string_stream::c_str(err_msg));
				continue;
			}

			// Call the handler.
			cmd.message_function(*this, client_id, msg, cmd.user_data);
		}
	}

	array::clear(*_input_read);
}

void ConsoleServer::register_command_name(const char *name, const char *brief, CommandTypeFunction function, void *user_data)
{
	CE_ENSURE(NULL != name);
	CE_ENSURE(NULL != brief);
	CE_ENSURE(NULL != function);

	CommandData cmd;
	cmd.command_function = function;
	cmd.user_data = user_data;
	strncpy(cmd.name,  name,  sizeof(cmd.name) - 1);
	strncpy(cmd.brief, brief, sizeof(cmd.brief) - 1);
	hash_map::set(_commands, StringId32(name), cmd);
}

void ConsoleServer::register_message_type(const char *type, MessageTypeFunction function, void *user_data)
{
	CE_ENSURE(NULL != type);
	CE_ENSURE(NULL != function);

	CommandData cmd;
	cmd.message_function = function;
	cmd.user_data = user_data;
	hash_map::set(_messages, StringId32(type), cmd);
}

s32 ConsoleServer::run_input_thread()
{
	while (!_thread_exit) {
		// Wait for input from one of the sockets in _active_socket_set.
		_read_socket_set = _active_socket_set;
		SelectResult ret = _read_socket_set.select(100);
		if (ret.error == SelectResult::GENERIC_ERROR) {
			return -1;
		} else if (ret.error == SelectResult::TIMEOUT) {
			continue;
		}

		FileBuffer fb(*_input_write);
		BinaryWriter bw(fb);
		// Read data from all clients that are ready.
		const u32 num_sockets = _read_socket_set.num();
		for (u32 ii = 0; ii < num_sockets; ++ii) {
			TCPSocket cur_socket = _read_socket_set.get(ii);

			// Skip if socket is not ready for reading.
			if (_read_socket_set.isset(&cur_socket) == false)
				continue;

			// If ready socket is the one listening for incoming connections.
			if (cur_socket == _server) {
				// Accept the incoming connection.
				TCPSocket client;
				AcceptResult ar = _server.accept_nonblock(client);
				if (ar.error == AcceptResult::SUCCESS) {
					console_server_internal::add_client(*this, client);
					_active_socket_set.set(&client);
					_client_connected.post();
				}

				if (_thread_exit)
					break;
			} else { // Check if any other socket is ready for reading.
				u32 msg_len = 0;
				ReadResult rr = cur_socket.read(&msg_len, 4);

				if (rr.error != ReadResult::SUCCESS) {
					console_server_internal::remove_client_by_socket(*this, cur_socket);
					_active_socket_set.clr(&cur_socket);
					cur_socket.close();
					continue;
				}

				const u32 client_id = console_server_internal::get_client_id(*this, cur_socket);

				// Add client header and message length.
				bw.write(client_id);
				bw.write(msg_len);

				// Read message.
				u32 num_read;
				for (num_read = 0; num_read < msg_len;) {
					char buf[4096];
					const u32 num_pending = min(u32(sizeof(buf)), msg_len - num_read);
					rr = cur_socket.read(buf, num_pending);
					if (rr.error != ReadResult::SUCCESS) {
						console_server_internal::remove_client_by_socket(*this, cur_socket);
						_active_socket_set.clr(&cur_socket);
						cur_socket.close();
						break;
					}

					bw.write(buf, rr.bytes_read);
					num_read += rr.bytes_read;
				}

				if (num_read != msg_len) {
					// Remove partial data that has been written to the input buffer.
					for (u32 cc = 0; cc < 4 + 4 + num_read; ++cc)
						array::pop_back(*_input_write);
				}
			}
		}

		if (array::size(*_input_write) > 0) {
			_input_semaphore.post();
			if (!_thread_exit)
				_handlers_semaphore.wait();
		}
	}

	return 0;
}

s32 ConsoleServer::run_output_thread()
{
	while (1) {
		_output_mutex.lock();
		while (array::size(*_output_write) == 0 && !_thread_exit)
			_output_condition.wait(_output_mutex);

		if (_thread_exit) {
			_output_mutex.unlock();
			break;
		}

		Buffer *temp = _output_read;
		_output_read = _output_write;
		_output_write = temp;
		_output_mutex.unlock();

		FileBuffer fb(*_output_read);
		BinaryReader br(fb);
		while (!fb.end_of_file()) {
			// Read client, message size and message.
			u32 client_id;
			u32 msg_len;
			br.read(client_id);
			br.read(msg_len);
			const char *msg = array::begin(*_output_read) + fb.position();
			br.skip(msg_len);

			// Lookup socket by its ID.
			TCPSocket socket;
			if (console_server_internal::get_socket_by_id(&socket, *this, client_id) != true)
				continue;

			socket.write(msg - 4, msg_len + 4);
		}

		array::clear(*_output_read);
	}

	return 0;
}

namespace console_server_globals
{
	ConsoleServer *_console_server = NULL;

	void init()
	{
		_console_server = CE_NEW(default_allocator(), ConsoleServer)(default_allocator());
	}

	void shutdown()
	{
		_console_server->shutdown();
		CE_DELETE(default_allocator(), _console_server);
		_console_server = NULL;
	}

} // namespace console_server_globals

ConsoleServer *console_server()
{
	return console_server_globals::_console_server;
}

} // namespace crown
