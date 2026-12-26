#include "HelperBindings.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BindingSupport.h"
#include "StreamBindings.h"
#include "iv/plugin/core/ProgramSearch.h"

namespace iv::plugin {
namespace {

// The helpers of the plugin that still run.
size_t runningOf(const PluginContext& i_context) {
  return static_cast<size_t>(std::ranges::count_if(
      i_context.helperStreams, [](const std::weak_ptr<DeviceStream>& i_weak) {
        const auto stream = i_weak.lock();
        return stream && stream->phase() != STREAM_PHASE_ENDED;
      }));
}

// The list of strings at i_index, or none when it is nil.
std::vector<std::string> wordsAt(lua_State* const o_lua, const int32_t i_index,
                                 const char* const i_what) {
  std::vector<std::string> words;
  if (lua_isnoneornil(o_lua, i_index)) {
    return words;
  }
  if (lua_type(o_lua, i_index) != LUA_TTABLE) {
    fail(std::format("{}: args must be a list of strings", i_what));
  }
  const lua_Unsigned count = lua_rawlen(o_lua, i_index);
  for (lua_Unsigned each = 1U; each <= count; ++each) {
    lua_rawgeti(o_lua, i_index, static_cast<lua_Integer>(each));
    if (lua_type(o_lua, -1) != LUA_TSTRING) {
      fail(std::format("{}: args[{}] must be a string", i_what, each));
    }
    size_t size = 0U;
    const char* const text = lua_tolstring(o_lua, -1, &size);
    words.emplace_back(text, size);
    lua_pop(o_lua, 1);
  }
  return words;
}

// nil, the reason, and the message of the context. Gives the count.
int pushFailure(lua_State* const o_lua, const char* const i_reason) {
  lua_settop(o_lua, 0);
  lua_pushnil(o_lua);
  lua_pushstring(o_lua, i_reason);
  const std::string& message = Sandbox::contextOf(o_lua).scratchText;
  if (message.empty()) {
    return 2;
  }
  lua_pushlstring(o_lua, message.data(), message.size());
  return 3;
}

#if !defined(__EMSCRIPTEN__)

// opts.cwd and opts.env of the table at i_index, into the request.
void optionsAt(lua_State* const o_lua, const int32_t i_index,
               const std::filesystem::path& i_folder,
               ProcessRequest& o_request) {
  o_request.folder = i_folder;
  if (lua_isnoneornil(o_lua, i_index)) {
    return;
  }
  if (lua_type(o_lua, i_index) != LUA_TTABLE) {
    fail("helper.spawnProcess: opts must be a table");
  }
  if (lua_getfield(o_lua, i_index, "cwd") != LUA_TNIL) {
    const std::string_view cwd =
        stringAt(o_lua, -1, "helper.spawnProcess: opts.cwd");
    // A relative folder is in the plugin's folder.
    o_request.folder = i_folder / std::filesystem::path(cwd);
  }
  lua_pop(o_lua, 1);
  if (lua_getfield(o_lua, i_index, "env") != LUA_TNIL) {
    if (lua_type(o_lua, -1) != LUA_TTABLE) {
      fail("helper.spawnProcess: opts.env must be a table of strings");
    }
    const int32_t env = lua_gettop(o_lua);
    lua_pushnil(o_lua);
    while (lua_next(o_lua, env) != 0) {
      if (lua_type(o_lua, -2) != LUA_TSTRING ||
          lua_type(o_lua, -1) != LUA_TSTRING) {
        fail("helper.spawnProcess: opts.env must be a table of strings");
      }
      size_t nameSize = 0U;
      const char* const name = lua_tolstring(o_lua, -2, &nameSize);
      size_t valueSize = 0U;
      const char* const value = lua_tolstring(o_lua, -1, &valueSize);
      o_request.environment.emplace_back(std::string(name, nameSize),
                                         std::string(value, valueSize));
      lua_pop(o_lua, 1);
    }
    // The same order on each run.
    std::ranges::sort(o_request.environment);
  }
  lua_pop(o_lua, 1);
}

// The interpreters of the scripts: sh for a .sh, PowerShell for a .ps1. On
// Windows both come from PATH.
std::optional<std::filesystem::path> interpreterOf(
    const ProgramPlaces& i_places, const std::string_view i_name) {
  std::string looked;
  return ProgramSearch::find(i_name, i_places, &looked);
}

std::optional<std::filesystem::path> shellOf(const ProgramPlaces& i_places) {
#if defined(_WIN32)
  return interpreterOf(i_places, "sh");
#else
  static_cast<void>(i_places);
  return std::filesystem::path("/bin/sh");
#endif
}

std::optional<std::filesystem::path> powerShellOf(
    const ProgramPlaces& i_places) {
#if defined(_WIN32)
  return interpreterOf(i_places, "powershell");
#else
  return interpreterOf(i_places, "pwsh");
#endif
}

// helper.spawnProcess(program, args, opts): a helper, or nil and the reason.
int spawnProcess(lua_State* const o_lua) {
  {
    runningTask(o_lua, "helper.spawnProcess");
    PluginContext& context = Sandbox::contextOf(o_lua);
    context.scratchText.clear();
    const std::string_view program =
        stringAt(o_lua, 1, "helper.spawnProcess: the program");
    if (program.empty()) {
      fail("helper.spawnProcess: the program is empty");
    }
    ProcessRequest request;
    std::vector<std::string> args = wordsAt(o_lua, 2, "helper.spawnProcess");
    optionsAt(o_lua, 3, context.folder, request);
    ProcessHelpers* const port =
        context.helpers != nullptr ? context.helpers->processes : nullptr;
    if (port == nullptr) {
      context.scratchText = "this window starts no helpers";
      return pushFailure(o_lua, "failed");
    }
    if (runningOf(context) >= HelperBindings::MOST_OF_PLUGIN) {
      context.scratchText = std::format("{} helpers of this plugin run",
                                        HelperBindings::MOST_OF_PLUGIN);
      return pushFailure(o_lua, "busy");
    }
    const ProgramPlaces places =
        ProgramSearch::placesOfMachine(context.folder, context.assetNames);
    const std::optional<std::filesystem::path> file =
        ProgramSearch::find(program, places, &context.scratchText);
    if (!file) {
      return pushFailure(o_lua, "not found");
    }
    std::optional<FoundProgram> found =
        ProgramSearch::starter(*file, shellOf(places), powerShellOf(places));
    if (!found) {
      context.scratchText = std::format("no interpreter of {} on PATH",
                                        file->filename().string());
      return pushFailure(o_lua, "not found");
    }
    request.program = std::move(found->program);
    request.args = std::move(found->words);
    std::ranges::move(args, std::back_inserter(request.args));
    std::shared_ptr<DeviceStream> stream = port->spawn(std::move(request));
    lua_settop(o_lua, 0);
    if (!StreamBindings::pushHelper(o_lua, std::move(stream))) {
      return 2;
    }
  }
  return StreamBindings::waitOpened(o_lua);
}

#else

constexpr const char* WORKER_LOAD_TYPE = "iv.plugin.WorkerLoad";

// What helper.spawnWorker keeps across its wait for the script, in a userdata
// at the top of the stack.
struct WorkerLoad {
  std::shared_ptr<AssetJob> asset;
};

int collectWorkerLoad(lua_State* const o_lua) {
  if (auto* const load = static_cast<WorkerLoad*>(lua_touserdata(o_lua, 1))) {
    load->~WorkerLoad();
  }
  return 0;
}

// The bytes of a script that loaded, or none: too large, or not all read.
std::optional<std::string> scriptOf(const base::ByteSource& i_data) {
  const uint64_t size = i_data.size();
  if (size > WorkerHelpers::MOST_WAITING) {
    return std::nullopt;
  }
  std::string bytes(static_cast<size_t>(size), '\0');
  const size_t read = i_data.read(0U, std::as_writable_bytes(std::span(bytes)));
  if (read != size) {
    return std::nullopt;
  }
  return bytes;
}

// With the script, the args and the load on the stack: waits for the script,
// then starts the Worker.
int workerStep(lua_State* const o_lua) {
  constexpr int32_t SCRIPT = 1;
  constexpr int32_t ARGS = 2;
  constexpr int32_t LOAD = 3;
  bool waits = false;
  {
    const WorkerLoad& load = *static_cast<WorkerLoad*>(
        luaL_checkudata(o_lua, LOAD, WORKER_LOAD_TYPE));
    PluginContext& context = Sandbox::contextOf(o_lua);
    const AssetStatus status = load.asset->status();
    if (status == ASSET_STATUS_LOADING) {
      runningTask(o_lua, "helper.spawnWorker").wait = AssetWait{load.asset};
      waits = true;
    } else {
      const std::shared_ptr<const base::ByteSource> data = load.asset->data();
      if (status == ASSET_STATUS_NOT_FOUND) {
        context.scratchText = "the script is not in the plugin";
        return pushFailure(o_lua, "not found");
      }
      std::optional<std::string> bytes;
      if (status == ASSET_STATUS_READY && data) {
        bytes = scriptOf(*data);
      }
      if (!bytes) {
        context.scratchText = "the script could not be read";
        return pushFailure(o_lua, "failed");
      }
      WorkerHelpers* const port =
          context.helpers != nullptr ? context.helpers->workers : nullptr;
      if (port == nullptr) {
        context.scratchText = "this window starts no helpers";
        return pushFailure(o_lua, "failed");
      }
      WorkerRequest request;
      request.script = std::string(
          stringAt(o_lua, SCRIPT, "helper.spawnWorker: the script"));
      request.bytes = std::move(*bytes);
      request.args = wordsAt(o_lua, ARGS, "helper.spawnWorker");
      request.folder = context.folder.generic_string();
      request.assets = context.assetNames;
      std::shared_ptr<DeviceStream> stream = port->spawn(std::move(request));
      lua_settop(o_lua, 0);
      if (!StreamBindings::pushHelper(o_lua, std::move(stream))) {
        return 2;
      }
    }
  }
  if (waits) {
    return lua_yieldk(o_lua, 0, 0, again<workerStep>);
  }
  return StreamBindings::waitOpened(o_lua);
}

// helper.spawnWorker(script, args): a helper, or nil and the reason.
int spawnWorker(lua_State* const o_lua) {
  {
    runningTask(o_lua, "helper.spawnWorker");
    PluginContext& context = Sandbox::contextOf(o_lua);
    context.scratchText.clear();
    const std::string_view script =
        stringAt(o_lua, 1, "helper.spawnWorker: the script");
    const std::vector<std::string>& names = context.assetNames;
    if (std::ranges::find(names, script) == names.end() ||
        !script.ends_with(".js")) {
      fail(std::format(
          "helper.spawnWorker: \"{}\" is not a .js file in the assets of "
          "plugin.toml",
          script));
    }
    static_cast<void>(wordsAt(o_lua, 2, "helper.spawnWorker"));
    if (context.helpers == nullptr || context.helpers->workers == nullptr) {
      context.scratchText = "this window starts no helpers";
      return pushFailure(o_lua, "failed");
    }
    if (runningOf(context) >= HelperBindings::MOST_OF_PLUGIN) {
      context.scratchText = std::format("{} helpers of this plugin run",
                                        HelperBindings::MOST_OF_PLUGIN);
      return pushFailure(o_lua, "busy");
    }
    lua_settop(o_lua, 2);
    void* const memory = lua_newuserdatauv(o_lua, sizeof(WorkerLoad), 0);
    auto* const load = new (memory) WorkerLoad{};
    luaL_setmetatable(o_lua, WORKER_LOAD_TYPE);
    // Nothing of Lua runs here: the temporaries cannot be jumped over.
    load->asset =
        context.assets != nullptr
            ? context.assets->open(context.folder, std::string(script))
            : std::make_shared<DoneAsset>(ASSET_STATUS_NOT_FOUND);
  }
  return workerStep(o_lua);
}

#endif

}  // namespace

void HelperBindings::install(lua_State* const o_lua) {
  lua_newtable(o_lua);
#if !defined(__EMSCRIPTEN__)
  lua_pushcfunction(o_lua, guarded<spawnProcess>);
  lua_setfield(o_lua, -2, "spawnProcess");
#else
  luaL_newmetatable(o_lua, WORKER_LOAD_TYPE);
  lua_pushcfunction(o_lua, collectWorkerLoad);
  lua_setfield(o_lua, -2, "__gc");
  lua_pop(o_lua, 1);
  lua_pushcfunction(o_lua, guarded<spawnWorker>);
  lua_setfield(o_lua, -2, "spawnWorker");
#endif
  lua_setglobal(o_lua, "helper");
}

}  // namespace iv::plugin
