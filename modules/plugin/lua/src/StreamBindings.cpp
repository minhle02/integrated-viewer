#include "StreamBindings.h"

#include <charconv>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

#include "BindingSupport.h"

namespace iv::plugin {
namespace {

constexpr const char* PROCESS_TYPE = "iv.plugin.Process";
constexpr const char* READER_TYPE = "iv.plugin.Reader";
constexpr const char* HELPER_TYPE = "iv.plugin.Helper";
// The user values of a process: its two readers. Of a reader of a process: the
// process, which it keeps.
constexpr int32_t STDOUT_VALUE = 1;
constexpr int32_t STDERR_VALUE = 2;
constexpr int32_t PROCESS_VALUE = 1;

// A stream that Lua holds: a process, a reader of a process, a socket, or a
// helper.
struct StreamHandle {
  std::shared_ptr<DeviceStream> stream;
  StreamChannel channel = STREAM_CHANNEL_STDOUT;
  bool socket = false;  // a reader that is a socket: it writes too
  bool owner = false;   // its collection closes the stream
  // The stream of a helper that the app has now. None: it ended, or the app
  // has none.
  std::weak_ptr<DeviceStream> given;
};

StreamHandle* handleOf(lua_State* const o_lua, const int32_t i_index) {
  for (const char* const type : {PROCESS_TYPE, READER_TYPE, HELPER_TYPE}) {
    if (auto* const handle =
            static_cast<StreamHandle*>(luaL_testudata(o_lua, i_index, type))) {
      return handle;
    }
  }
  return nullptr;
}

StreamHandle& handleAt(lua_State* const o_lua, const int32_t i_index,
                       const char* const i_what) {
  StreamHandle* const handle = handleOf(o_lua, i_index);
  if (handle == nullptr) {
    fail(std::format("{} works on what spawn, openTunnel or a helper call gave",
                     i_what));
  }
  if (!handle->stream) {
    fail(std::format("{}: the app has this helper now", i_what));
  }
  return *handle;
}

StreamHandle& readerAt(lua_State* const o_lua, const char* const i_what) {
  auto* handle =
      static_cast<StreamHandle*>(luaL_testudata(o_lua, 1, READER_TYPE));
  if (handle == nullptr) {
    handle = static_cast<StreamHandle*>(luaL_testudata(o_lua, 1, HELPER_TYPE));
  }
  if (handle == nullptr) {
    fail(std::format("{} works on p.stdout, p.stderr, a socket or a helper",
                     i_what));
  }
  if (!handle->stream) {
    fail(std::format("{}: the app has this helper now", i_what));
  }
  return *handle;
}

// The reason of a stream that ended with an error: nil, the reason and the
// device's message. Gives the count of values.
int pushEnd(lua_State* const o_lua, const DeviceStream& i_stream,
            const char* const i_closed = nullptr) {
  lua_pushnil(o_lua);
  const StreamError error = i_stream.error();
  if (error == STREAM_ERROR_NONE) {
    if (i_closed == nullptr) {
      return 1;
    }
    lua_pushstring(o_lua, i_closed);
    return 2;
  }
  lua_pushstring(o_lua,
                 error == STREAM_ERROR_NO_DEVICE ? "no device" : "failed");
  PluginContext& context = Sandbox::contextOf(o_lua);
  context.scratchText = i_stream.message();
  if (context.scratchText.empty()) {
    return 2;
  }
  lua_pushlstring(o_lua, context.scratchText.data(),
                  context.scratchText.size());
  return 3;
}

// Pushes the text of the context, the text of a stream.
int pushText(lua_State* const o_lua) {
  const std::string& text = Sandbox::contextOf(o_lua).scratchText;
  lua_pushlstring(o_lua, text.data(), text.size());
  return 1;
}

// Puts the whole lines of the error output of a helper in the log, and the
// last piece once it ended. Nothing of Lua runs here.
void logErrorsOf(PluginContext& o_context, DeviceStream& o_stream) {
  while (o_stream.hasLine(STREAM_CHANNEL_STDERR)) {
    const std::optional<std::string> line =
        o_stream.takeLine(STREAM_CHANNEL_STDERR);
    if (!line) {
      break;
    }
    o_context.log.add(PLUGIN_LOG_LEVEL_WARNING,
                      std::format("helper: {}", *line));
  }
}

// Before a helper closes: what it wrote to its error output is not lost. A
// piece with no end of line goes too.
void logLastErrors(lua_State* const o_lua, const int32_t i_index) {
  const auto* const handle =
      static_cast<StreamHandle*>(luaL_testudata(o_lua, i_index, HELPER_TYPE));
  if (handle == nullptr || !handle->stream) {
    return;
  }
  PluginContext& context = Sandbox::contextOf(o_lua);
  DeviceStream& stream = *handle->stream;
  logErrorsOf(context, stream);
  if (stream.waiting(STREAM_CHANNEL_STDERR) > 0U) {
    context.log.add(
        PLUGIN_LOG_LEVEL_WARNING,
        std::format("helper: {}",
                    stream.take(STREAM_CHANNEL_STDERR,
                                stream.waiting(STREAM_CHANNEL_STDERR))));
  }
}

// ---- Opening

// After spawn or openTunnel: the handle is at the top of the stack.
int opened(lua_State* const o_lua) {
  {
    const StreamHandle& handle =
        handleAt(o_lua, lua_gettop(o_lua), "adbDeviceChannel.spawn");
    const DeviceStream& stream = *handle.stream;
    if (stream.phase() == STREAM_PHASE_OPENING) {
      Task& task = runningTask(o_lua, "adbDeviceChannel.spawn");
      task.wait = StreamWait{handle.stream, STREAM_WAIT_OPEN,
                             STREAM_CHANNEL_STDOUT, 0U};
    } else if (stream.phase() == STREAM_PHASE_OPEN) {
      return 1;
    } else {
      // It did not open: a closed stream has no error, but is a failure too.
      if (stream.error() == STREAM_ERROR_NONE) {
        lua_pushnil(o_lua);
        lua_pushliteral(o_lua, "failed");
        return 2;
      }
      return pushEnd(o_lua, stream);
    }
  }
  return lua_yieldk(o_lua, 0, 0, again<opened>);
}

// Makes the handle of a stream at the top of the stack, with no stream yet.
StreamHandle& newHandle(lua_State* const o_lua, const char* const i_type,
                        const int32_t i_values) {
  void* const memory = lua_newuserdatauv(o_lua, sizeof(StreamHandle), i_values);
  auto* const handle = new (memory) StreamHandle{};
  luaL_setmetatable(o_lua, i_type);
  return *handle;
}

// The stream that the device gave, in the handle at the top of the stack. None:
// too many are open.
bool keepStream(lua_State* const o_lua, StreamHandle const& i_handle) {
  if (!i_handle.stream) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "busy");
    return false;
  }
  Sandbox::contextOf(o_lua).streams.push_back(i_handle.stream);
  return true;
}

// adbDeviceChannel.spawn(command): a Process, or nil and the reason.
int adbSpawn(lua_State* const o_lua) {
  {
    runningTask(o_lua, "adbDeviceChannel.spawn");
    const std::string_view command =
        stringAt(o_lua, 1, "adbDeviceChannel.spawn: the command");
    if (command.empty()) {
      fail("adbDeviceChannel.spawn: the command is empty");
    }
    AdbDeviceChannel* const device = adbOf(o_lua);
    if (device == nullptr || !device->ready()) {
      lua_pushnil(o_lua);
      lua_pushliteral(o_lua, "no device");
      return 2;
    }
    lua_settop(o_lua, 1);
    StreamHandle& process = newHandle(o_lua, PROCESS_TYPE, 2);
    process.owner = true;
    process.stream = device->spawn(std::string(command));
    if (!keepStream(o_lua, process)) {
      return 2;
    }
    // The readers keep the process, and the process gives them.
    for (const StreamChannel channel :
         {STREAM_CHANNEL_STDOUT, STREAM_CHANNEL_STDERR}) {
      StreamHandle& reader = newHandle(o_lua, READER_TYPE, 1);
      reader.stream = process.stream;
      reader.channel = channel;
      lua_pushvalue(o_lua, 2);
      lua_setiuservalue(o_lua, -2, PROCESS_VALUE);
      lua_setiuservalue(
          o_lua, 2,
          channel == STREAM_CHANNEL_STDOUT ? STDOUT_VALUE : STDERR_VALUE);
    }
  }
  return opened(o_lua);
}

// The port of "tcp:<port>", or none.
std::optional<uint16_t> portOf(const std::string_view i_text) {
  uint32_t port = 0U;
  const char* const first = std::to_address(i_text.begin());
  const char* const last = std::to_address(i_text.end());
  const auto [end, error] = std::from_chars(first, last, port);
  if (error != std::errc{} || end != last || port == 0U || port > 65535U) {
    return std::nullopt;
  }
  return static_cast<uint16_t>(port);
}

// adbDeviceChannel.openTunnel(address): a Socket, or nil and the reason.
int adbOpenTunnel(lua_State* const o_lua) {
  {
    runningTask(o_lua, "adbDeviceChannel.openTunnel");
    const std::string_view address =
        stringAt(o_lua, 1, "adbDeviceChannel.openTunnel: the address");
    constexpr std::string_view TCP = "tcp:";
    constexpr std::string_view LOCAL = "localabstract:";
    const bool tcp =
        address.starts_with(TCP) && portOf(address.substr(TCP.size()));
    const bool local =
        address.starts_with(LOCAL) && address.size() > LOCAL.size();
    if (!tcp && !local) {
      fail(
          "adbDeviceChannel.openTunnel: the address is \"tcp:<1-65535>\" or "
          "\"localabstract:<name>\"");
    }
    AdbDeviceChannel* const device = adbOf(o_lua);
    if (device == nullptr || !device->ready()) {
      lua_pushnil(o_lua);
      lua_pushliteral(o_lua, "no device");
      return 2;
    }
    lua_settop(o_lua, 1);
    StreamHandle& socket = newHandle(o_lua, READER_TYPE, 1);
    socket.owner = true;
    socket.socket = true;
    socket.stream = device->openTunnel(std::string(address));
    if (!keepStream(o_lua, socket)) {
      return 2;
    }
  }
  return opened(o_lua);
}

// ---- Reading

// The most bytes that r:read takes, when it is not told.
constexpr int64_t READ_DEFAULT = 65536;

// r:read(max): at most max bytes; nil at the end, with the reason of an error.
int readerRead(lua_State* const o_lua) {
  {
    const StreamHandle& handle = readerAt(o_lua, "r:read");
    int64_t most = READ_DEFAULT;
    if (!lua_isnoneornil(o_lua, 2)) {
      if (lua_isinteger(o_lua, 2) == 0 || lua_tointeger(o_lua, 2) < 1) {
        fail("r:read: max is a whole number, 1 or more");
      }
      most = lua_tointeger(o_lua, 2);
    }
    Task& task = runningTask(o_lua, "r:read");
    DeviceStream& stream = *handle.stream;
    if (stream.waiting(handle.channel) > 0U) {
      Sandbox::contextOf(o_lua).scratchText =
          stream.take(handle.channel, static_cast<size_t>(most));
      return pushText(o_lua);
    }
    if (stream.drained(handle.channel)) {
      return pushEnd(o_lua, stream);
    }
    task.wait = StreamWait{handle.stream, STREAM_WAIT_READ, handle.channel, 0U};
  }
  return lua_yieldk(o_lua, 0, 0, again<readerRead>);
}

// r:readLine(): a line with no end of line; nil at the end.
int readerReadLine(lua_State* const o_lua) {
  {
    const StreamHandle& handle = readerAt(o_lua, "r:readLine");
    Task& task = runningTask(o_lua, "r:readLine");
    DeviceStream& stream = *handle.stream;
    if (stream.hasLine(handle.channel)) {
      Sandbox::contextOf(o_lua).scratchText =
          stream.takeLine(handle.channel).value_or(std::string());
      return pushText(o_lua);
    }
    if (stream.drained(handle.channel)) {
      return pushEnd(o_lua, stream);
    }
    task.wait = StreamWait{handle.stream, STREAM_WAIT_LINE, handle.channel, 0U};
  }
  return lua_yieldk(o_lua, 0, 0, again<readerReadLine>);
}

// r:lines(): for line in r:lines() do. The loop calls r:readLine(r, line),
// which ignores the second argument.
int readerLines(lua_State* const o_lua) {
  readerAt(o_lua, "r:lines");
  lua_pushcfunction(o_lua, guarded<readerReadLine>);
  lua_pushvalue(o_lua, 1);
  return 2;
}

// ---- Writing and the end

// p:write(s) and s:write(s): true, or nil and the reason.
int streamWrite(lua_State* const o_lua) {
  {
    const StreamHandle& handle = handleAt(o_lua, 1, "write");
    if (!handle.owner) {
      fail("write works on a process or a socket");
    }
    const std::string_view bytes = stringAt(o_lua, 2, "write: the bytes");
    Task& task = runningTask(o_lua, "write");
    DeviceStream& stream = *handle.stream;
    if (stream.phase() != STREAM_PHASE_OPEN) {
      return pushEnd(o_lua, stream, "closed");
    }
    if (stream.canWrite()) {
      stream.write(bytes);
      lua_pushboolean(o_lua, 1);
      return 1;
    }
    task.wait =
        StreamWait{handle.stream, STREAM_WAIT_WRITE, handle.channel, 0U};
  }
  return lua_yieldk(o_lua, 0, 0, again<streamWrite>);
}

// h:readExactly(n): n bytes; nil at the end, with the reason of an error.
int helperReadExactly(lua_State* const o_lua) {
  {
    const StreamHandle& handle = readerAt(o_lua, "h:readExactly");
    if (lua_isinteger(o_lua, 2) == 0 || lua_tointeger(o_lua, 2) < 1 ||
        lua_tointeger(o_lua, 2) >
            static_cast<lua_Integer>(ProcessHelpers::MOST_WAITING)) {
      fail(std::format("h:readExactly: n is a whole number from 1 to {}",
                       ProcessHelpers::MOST_WAITING));
    }
    const auto count = static_cast<size_t>(lua_tointeger(o_lua, 2));
    Task& task = runningTask(o_lua, "h:readExactly");
    DeviceStream& stream = *handle.stream;
    if (stream.waiting(handle.channel) >= count) {
      Sandbox::contextOf(o_lua).scratchText =
          stream.take(handle.channel, count);
      return pushText(o_lua);
    }
    if (stream.phase() == STREAM_PHASE_ENDED) {
      return pushEnd(o_lua, stream);
    }
    task.wait =
        StreamWait{handle.stream, STREAM_WAIT_EXACT, handle.channel, count};
  }
  return lua_yieldk(o_lua, 0, 0, again<helperReadExactly>);
}

// h:running(): true until the helper ends. It also works when the app has the
// helper, so that connect knows whether it can give it again.
int helperRunning(lua_State* const o_lua) {
  const auto* const handle =
      static_cast<StreamHandle*>(luaL_testudata(o_lua, 1, HELPER_TYPE));
  if (handle == nullptr) {
    fail("h:running works on a helper");
  }
  const std::shared_ptr<DeviceStream> stream =
      handle->stream ? handle->stream : handle->given.lock();
  const bool running = stream && stream->phase() != STREAM_PHASE_ENDED;
  lua_pushboolean(o_lua, running ? 1 : 0);
  return 1;
}

// p:closeInput()
int processCloseInput(lua_State* const o_lua) {
  handleAt(o_lua, 1, "p:closeInput").stream->closeInput();
  return 0;
}

// p:wait(): the exit code, or nil with no shell protocol 2 or on an error.
int processWait(lua_State* const o_lua) {
  {
    const StreamHandle& handle = handleAt(o_lua, 1, "p:wait");
    Task& task = runningTask(o_lua, "p:wait");
    const DeviceStream& stream = *handle.stream;
    if (stream.phase() == STREAM_PHASE_ENDED) {
      if (const std::optional<int32_t> code = stream.exitCode()) {
        lua_pushinteger(o_lua, *code);
        return 1;
      }
      return pushEnd(o_lua, stream);
    }
    task.wait = StreamWait{handle.stream, STREAM_WAIT_END, handle.channel, 0U};
  }
  return lua_yieldk(o_lua, 0, 0, again<processWait>);
}

// p:close(), s:close(), and the __close of each.
int streamClose(lua_State* const o_lua) {
  logLastErrors(o_lua, 1);
  handleAt(o_lua, 1, "close").stream->close();
  return 0;
}

// The __close of each: nothing for a helper that the app has now.
int closeVariable(lua_State* const o_lua) {
  const StreamHandle* const handle = handleOf(o_lua, 1);
  if (handle != nullptr && !handle->stream) {
    return 0;
  }
  return streamClose(o_lua);
}

// The __gc of each: a process or a socket closes; a reader lets it go.
int collectStream(lua_State* const o_lua) {
  auto* const handle = static_cast<StreamHandle*>(lua_touserdata(o_lua, 1));
  if (handle == nullptr) {
    return 0;
  }
  if (handle->owner && handle->stream) {
    logLastErrors(o_lua, 1);
    handle->stream->close();
  }
  handle->~StreamHandle();
  return 0;
}

// p.stdout, p.stderr, and the methods of a process.
int processIndex(lua_State* const o_lua) {
  if (lua_type(o_lua, 2) == LUA_TSTRING) {
    const std::string_view key = lua_tostring(o_lua, 2);
    if (key == "stdout" || key == "stderr") {
      lua_getiuservalue(o_lua, 1,
                        key == "stdout" ? STDOUT_VALUE : STDERR_VALUE);
      return 1;
    }
  }
  lua_pushvalue(o_lua, 2);
  lua_rawget(o_lua, lua_upvalueindex(1));
  return 1;
}

void makeType(lua_State* const o_lua, const char* const i_name,
              const luaL_Reg* const i_methods, const bool i_process) {
  luaL_newmetatable(o_lua, i_name);
  lua_pushcfunction(o_lua, collectStream);
  lua_setfield(o_lua, -2, "__gc");
  lua_pushcfunction(o_lua, guarded<closeVariable>);
  lua_setfield(o_lua, -2, "__close");
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, i_methods, 0);
  if (i_process) {
    lua_pushcclosure(o_lua, processIndex, 1);
  }
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);
}

}  // namespace

void StreamBindings::install(lua_State* const o_lua, const int32_t i_channel) {
  const int32_t channel = lua_absindex(o_lua, i_channel);
  const luaL_Reg processMethods[] = {entry<streamWrite>("write"),
                                     entry<processCloseInput>("closeInput"),
                                     entry<processWait>("wait"),
                                     entry<streamClose>("close"),
                                     {nullptr, nullptr}};
  makeType(o_lua, PROCESS_TYPE, processMethods, true);
  const luaL_Reg readerMethods[] = {
      entry<readerRead>("read"),   entry<readerReadLine>("readLine"),
      entry<readerLines>("lines"), entry<streamWrite>("write"),
      entry<streamClose>("close"), {nullptr, nullptr}};
  makeType(o_lua, READER_TYPE, readerMethods, false);
  const luaL_Reg helperMethods[] = {entry<streamWrite>("write"),
                                    entry<readerRead>("read"),
                                    entry<helperReadExactly>("readExactly"),
                                    entry<readerReadLine>("readLine"),
                                    entry<readerLines>("lines"),
                                    entry<processCloseInput>("closeInput"),
                                    entry<processWait>("wait"),
                                    entry<streamClose>("kill"),
                                    entry<helperRunning>("running"),
                                    {nullptr, nullptr}};
  makeType(o_lua, HELPER_TYPE, helperMethods, false);

  lua_pushcfunction(o_lua, guarded<adbSpawn>);
  lua_setfield(o_lua, channel, "spawn");
  lua_pushcfunction(o_lua, guarded<adbOpenTunnel>);
  lua_setfield(o_lua, channel, "openTunnel");
}

bool StreamBindings::pushHelper(lua_State* const o_lua,
                                std::shared_ptr<DeviceStream> i_stream) {
  StreamHandle& helper = newHandle(o_lua, HELPER_TYPE, 0);
  helper.owner = true;
  helper.stream = std::move(i_stream);
  if (!keepStream(o_lua, helper)) {
    return false;
  }
  Sandbox::contextOf(o_lua).helperStreams.push_back(helper.stream);
  return true;
}

std::shared_ptr<DeviceStream> StreamBindings::takeHelper(
    lua_State* const o_lua, const int32_t i_index) {
  auto* const handle =
      static_cast<StreamHandle*>(luaL_testudata(o_lua, i_index, HELPER_TYPE));
  if (handle == nullptr || !handle->stream) {
    return nullptr;
  }
  logLastErrors(o_lua, i_index);
  handle->owner = false;
  handle->given = handle->stream;
  return std::exchange(handle->stream, nullptr);
}

std::shared_ptr<DeviceStream> StreamBindings::givenHelper(
    lua_State* const o_lua, const int32_t i_index) {
  const auto* const handle =
      static_cast<StreamHandle*>(luaL_testudata(o_lua, i_index, HELPER_TYPE));
  return handle != nullptr ? handle->given.lock() : nullptr;
}

int StreamBindings::waitOpened(lua_State* const o_lua) { return opened(o_lua); }

void StreamBindings::logHelperErrors(PluginContext& o_context) {
  std::erase_if(o_context.helperStreams,
                [&o_context](const std::weak_ptr<DeviceStream>& i_weak) {
                  const auto stream = i_weak.lock();
                  if (!stream) {
                    return true;
                  }
                  logErrorsOf(o_context, *stream);
                  return stream->drained(STREAM_CHANNEL_STDERR);
                });
}

void StreamBindings::closeAll(PluginContext& o_context) {
  logHelperErrors(o_context);
  for (const std::weak_ptr<DeviceStream>& weak : o_context.streams) {
    if (const auto stream = weak.lock()) {
      stream->close();
    }
  }
  o_context.streams.clear();
}

}  // namespace iv::plugin
