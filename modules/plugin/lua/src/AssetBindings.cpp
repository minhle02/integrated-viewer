#include "AssetBindings.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "BindingSupport.h"

namespace iv::plugin {
namespace {

constexpr const char* LOAD_TYPE = "iv.plugin.AssetLoad";

// What assets.read and adbDeviceChannel.push keep across their waits, in a
// userdata at the top of the stack.
struct AssetLoad {
  std::shared_ptr<AssetJob> asset;
  std::shared_ptr<const base::ByteSource> data;  // once the asset is ready
  std::shared_ptr<DeviceJob> job;                // once the copy started
  uint32_t mode = 0U;
};

int collectLoad(lua_State* const o_lua) {
  if (auto* const load = static_cast<AssetLoad*>(lua_touserdata(o_lua, 1))) {
    load->~AssetLoad();
  }
  return 0;
}

AssetLoad& loadAt(lua_State* const o_lua, const int32_t i_index) {
  return *static_cast<AssetLoad*>(luaL_checkudata(o_lua, i_index, LOAD_TYPE));
}

// The name at i_index, a declared asset of the plugin.
std::string_view declaredAt(lua_State* const o_lua, const int32_t i_index,
                            const char* const i_what) {
  const std::string_view name =
      stringAt(o_lua, i_index, std::format("{}: the asset", i_what).c_str());
  const std::vector<std::string>& names = Sandbox::contextOf(o_lua).assetNames;
  if (std::ranges::find(names, name) == names.end()) {
    fail(std::format("{}: \"{}\" is not in the assets of plugin.toml", i_what,
                     name));
  }
  return name;
}

// Pushes a new load at the top of the stack, and starts to load the asset.
AssetLoad& newLoad(lua_State* const o_lua, const std::string_view i_name) {
  void* const memory = lua_newuserdatauv(o_lua, sizeof(AssetLoad), 0);
  auto* const load = new (memory) AssetLoad{};
  luaL_setmetatable(o_lua, LOAD_TYPE);
  const PluginContext& context = Sandbox::contextOf(o_lua);
  // Nothing of Lua runs here: the temporaries cannot be jumped over.
  load->asset = context.assets != nullptr
                    ? context.assets->open(context.folder, std::string(i_name))
                    : std::make_shared<DoneAsset>(ASSET_STATUS_NOT_FOUND);
  return *load;
}

// nil and the reason of an asset that did not load. Gives the count.
int pushAssetError(lua_State* const o_lua, const AssetStatus i_status) {
  lua_pushnil(o_lua);
  if (i_status == ASSET_STATUS_NOT_FOUND) {
    lua_pushliteral(o_lua, "not found");
  } else {
    lua_pushliteral(o_lua, "failed");
  }
  return 2;
}

// Whether the asset of the load at the top is there. False: the task waits
// for it, or the reason is pushed (*o_count values).
bool assetReady(lua_State* const o_lua, AssetLoad& o_load, const char* i_what,
                int* const o_count) {
  const AssetStatus status = o_load.asset->status();
  if (status == ASSET_STATUS_LOADING) {
    runningTask(o_lua, i_what).wait = AssetWait{o_load.asset};
    *o_count = -1;
    return false;
  }
  if (status != ASSET_STATUS_READY || !o_load.asset->data()) {
    *o_count = pushAssetError(
        o_lua, status == ASSET_STATUS_READY ? ASSET_STATUS_FAILED : status);
    return false;
  }
  if (!o_load.data) {
    o_load.data = o_load.asset->data();
  }
  return true;
}

// ---- assets.read

int readStep(lua_State* const o_lua) {
  {
    AssetLoad& load = loadAt(o_lua, lua_gettop(o_lua));
    int count = 0;
    if (assetReady(o_lua, load, "assets.read", &count)) {
      const base::ByteSource& data = *load.data;
      const uint64_t size = data.size();
      if (size > AssetBindings::MOST_READ) {
        lua_pushnil(o_lua);
        lua_pushliteral(o_lua, "too large");
        return 2;
      }
      luaL_Buffer buffer;
      char* const bytes =
          luaL_buffinitsize(o_lua, &buffer, static_cast<size_t>(size));
      const size_t read = data.read(0U, std::as_writable_bytes(std::span(
                                            bytes, static_cast<size_t>(size))));
      luaL_pushresultsize(&buffer, read);
      if (read != size) {
        lua_pop(o_lua, 1);
        lua_pushnil(o_lua);
        lua_pushliteral(o_lua, "failed");
        return 2;
      }
      return 1;
    }
    if (count >= 0) {
      return count;
    }
  }
  return lua_yieldk(o_lua, 0, 0, again<readStep>);
}

// assets.read(name): the bytes, or nil and the reason.
int assetsRead(lua_State* const o_lua) {
  {
    runningTask(o_lua, "assets.read");
    const std::string_view name = declaredAt(o_lua, 1, "assets.read");
    lua_settop(o_lua, 1);
    newLoad(o_lua, name);
  }
  return readStep(o_lua);
}

// ---- adbDeviceChannel.push

// The permissions of options.mode, such as "755". 0644 with none.
uint32_t modeAt(lua_State* const o_lua, const int32_t i_index) {
  constexpr uint32_t PLAIN = 0644U;
  if (lua_isnoneornil(o_lua, i_index)) {
    return PLAIN;
  }
  if (lua_type(o_lua, i_index) != LUA_TTABLE) {
    fail("adbDeviceChannel.push: the options must be a table");
  }
  lua_getfield(o_lua, i_index, "mode");
  if (lua_isnil(o_lua, -1)) {
    lua_pop(o_lua, 1);
    return PLAIN;
  }
  uint32_t mode = 0U;
  bool valid = false;
  if (lua_type(o_lua, -1) == LUA_TSTRING) {
    size_t size = 0U;
    const char* const text = lua_tolstring(o_lua, -1, &size);
    const auto [end, error] = std::from_chars(text, text + size, mode, 8);
    valid = size >= 3U && size <= 4U && error == std::errc{} &&
            end == text + size && mode <= 07777U;
  }
  if (!valid) {
    fail(
        "adbDeviceChannel.push: mode must be 3 or 4 octal digits, such as "
        "\"755\"");
  }
  lua_pop(o_lua, 1);
  return mode;
}

int noDevice(lua_State* const o_lua) {
  lua_pushnil(o_lua);
  lua_pushliteral(o_lua, "no device");
  return 2;
}

// After adbDeviceChannel.push: the arguments are 1 to 3, and the load is at 4.
int pushStep(lua_State* const o_lua) {
  {
    AssetLoad& load = loadAt(o_lua, 4);
    int count = 0;
    if (!load.job) {
      if (!assetReady(o_lua, load, "adbDeviceChannel.push", &count)) {
        if (count >= 0) {
          return count;
        }
      } else if (adbOf(o_lua) == nullptr || !adbOf(o_lua)->ready()) {
        return noDevice(o_lua);
      } else {
        const std::string_view path =
            stringAt(o_lua, 2, "adbDeviceChannel.push: the path");
        load.job = adbOf(o_lua)->push(load.data, std::string(path), load.mode);
      }
    }
    if (load.job) {
      switch (load.job->status()) {
        case JOB_STATUS_RUNNING:
        case JOB_STATUS_MAX:
          runningTask(o_lua, "adbDeviceChannel.push").wait = JobWait{load.job};
          break;
        case JOB_STATUS_OK:
          lua_pushboolean(o_lua, 1);
          return 1;
        case JOB_STATUS_NO_DEVICE:
          return noDevice(o_lua);
        case JOB_STATUS_FAILED: {
          lua_pushnil(o_lua);
          lua_pushliteral(o_lua, "failed");
          PluginContext& context = Sandbox::contextOf(o_lua);
          context.scratchText = load.job->message();
          if (context.scratchText.empty()) {
            return 2;
          }
          lua_pushlstring(o_lua, context.scratchText.data(),
                          context.scratchText.size());
          return 3;
        }
      }
    }
  }
  return lua_yieldk(o_lua, 0, 0, again<pushStep>);
}

// adbDeviceChannel.push(asset, path, options): true, or nil and the reason.
int adbPush(lua_State* const o_lua) {
  {
    runningTask(o_lua, "adbDeviceChannel.push");
    const std::string_view name = declaredAt(o_lua, 1, "adbDeviceChannel.push");
    const std::string_view path =
        stringAt(o_lua, 2, "adbDeviceChannel.push: the path");
    if (path.empty()) {
      fail("adbDeviceChannel.push: the path is empty");
    }
    const uint32_t mode = modeAt(o_lua, 3);
    if (adbOf(o_lua) == nullptr || !adbOf(o_lua)->ready()) {
      return noDevice(o_lua);
    }
    lua_settop(o_lua, 3);
    newLoad(o_lua, name).mode = mode;
  }
  return pushStep(o_lua);
}

}  // namespace

void AssetBindings::install(lua_State* const o_lua, const int32_t i_channel) {
  const int32_t channel = lua_absindex(o_lua, i_channel);
  luaL_newmetatable(o_lua, LOAD_TYPE);
  lua_pushcfunction(o_lua, collectLoad);
  lua_setfield(o_lua, -2, "__gc");
  lua_pop(o_lua, 1);

  lua_pushcfunction(o_lua, guarded<adbPush>);
  lua_setfield(o_lua, channel, "push");

  const luaL_Reg assetFunctions[] = {entry<assetsRead>("read"),
                                     {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, assetFunctions, 0);
  lua_setglobal(o_lua, "assets");
}

}  // namespace iv::plugin
