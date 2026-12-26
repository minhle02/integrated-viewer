#include "OptionBindings.h"

#include <algorithm>
#include <array>
#include <format>
#include <initializer_list>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "BindingSupport.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "iv/options/OptionRules.h"

namespace iv::plugin {
namespace {

using options::OptionChoice;
using options::OptionKind;
using options::OptionRules;
using options::OptionSpec;
using options::OptionValue;

constexpr std::array<const char*, options::OPTION_KIND_MAX> KIND_NAMES{
    "boolean", "integer", "number", "string", "choice"};

// The field of the table at i_table, pushed. Raw, so that no metatable runs.
int32_t pushField(lua_State* const o_lua, const int32_t i_table,
                  const char* const i_name) {
  lua_pushstring(o_lua, i_name);
  return lua_rawget(o_lua, i_table);
}

// Refuses a field of the table that is not in the list.
void allowOnly(lua_State* const o_lua, const int32_t i_table,
               const std::initializer_list<std::string_view> i_names,
               const char* const i_what) {
  lua_pushnil(o_lua);
  while (lua_next(o_lua, i_table) != 0) {
    lua_pop(o_lua, 1);
    if (lua_type(o_lua, -1) != LUA_TSTRING) {
      lua_pop(o_lua, 1);
      fail(std::format("{}: the names of fields are strings", i_what));
    }
    size_t size = 0U;
    const char* const key = lua_tolstring(o_lua, -1, &size);
    const std::string name(key, size);
    if (std::ranges::find(i_names, name) == i_names.end()) {
      lua_pop(o_lua, 1);
      fail(std::format("{}: unknown field \"{}\"", i_what, name));
    }
  }
}

// A string field, or none if it is not there.
std::optional<std::string> stringField(lua_State* const o_lua,
                                       const int32_t i_table,
                                       const char* const i_name,
                                       const char* const i_what) {
  const int32_t type = pushField(o_lua, i_table, i_name);
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return std::nullopt;
  }
  if (type != LUA_TSTRING) {
    lua_pop(o_lua, 1);
    fail(std::format("{}: \"{}\" must be a string", i_what, i_name));
  }
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, -1, &size);
  std::string value(text, size);
  lua_pop(o_lua, 1);
  return value;
}

std::optional<double> numberField(lua_State* const o_lua, const int32_t i_table,
                                  const char* const i_name) {
  const int32_t type = pushField(o_lua, i_table, i_name);
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return std::nullopt;
  }
  if (type != LUA_TNUMBER) {
    lua_pop(o_lua, 1);
    fail(std::format("registerOption: \"{}\" must be a number", i_name));
  }
  const double value = lua_tonumber(o_lua, -1);
  lua_pop(o_lua, 1);
  return value;
}

// The Lua value at i_index as an option value. Another type is a mistake.
OptionValue valueAt(lua_State* const o_lua, const int32_t i_index,
                    const char* const i_what) {
  switch (lua_type(o_lua, i_index)) {
    case LUA_TBOOLEAN:
      return lua_toboolean(o_lua, i_index) != 0;
    case LUA_TNUMBER:
      if (lua_isinteger(o_lua, i_index) != 0) {
        return int64_t{lua_tointeger(o_lua, i_index)};
      }
      return double{lua_tonumber(o_lua, i_index)};
    case LUA_TSTRING: {
      size_t size = 0U;
      const char* const text = lua_tolstring(o_lua, i_index, &size);
      return std::string(text, size);
    }
    default:
      fail(std::format("{} must be a boolean, a number or a string", i_what));
  }
}

// The choices field: values, or tables of a value and a label.
std::vector<OptionChoice> choicesAt(lua_State* const o_lua,
                                    const int32_t i_table) {
  std::vector<OptionChoice> choices;
  const int32_t type = pushField(o_lua, i_table, "choices");
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return choices;
  }
  if (type != LUA_TTABLE) {
    lua_pop(o_lua, 1);
    fail("registerOption: \"choices\" must be a list");
  }
  const int32_t list = lua_gettop(o_lua);
  const auto count = static_cast<int64_t>(lua_rawlen(o_lua, list));
  for (int64_t each = 1; each <= count; ++each) {
    const int32_t item = lua_rawgeti(o_lua, list, each);
    if (item == LUA_TSTRING) {
      size_t size = 0U;
      const char* const text = lua_tolstring(o_lua, -1, &size);
      choices.push_back(
          {.value = std::string(text, size), .label = std::string(text, size)});
    } else if (item == LUA_TTABLE) {
      const int32_t choice = lua_gettop(o_lua);
      allowOnly(o_lua, choice, {"value", "label"}, "registerOption: a choice");
      std::optional<std::string> value =
          stringField(o_lua, choice, "value", "registerOption: a choice");
      if (!value) {
        fail("registerOption: a choice needs a value");
      }
      std::optional<std::string> label =
          stringField(o_lua, choice, "label", "registerOption: a choice");
      choices.push_back(
          {.value = *value, .label = label ? std::move(*label) : *value});
    } else {
      fail(
          "registerOption: a choice is a string, or a table of a value and "
          "a label");
    }
    lua_pop(o_lua, 1);
  }
  lua_pop(o_lua, 1);
  return choices;
}

OptionKind kindOf(const std::string_view i_name) {
  const auto found = std::ranges::find(KIND_NAMES, i_name);
  if (found == KIND_NAMES.end()) {
    fail(std::format(
        "registerOption: the type \"{}\" is not boolean, integer, number, "
        "string or choice",
        i_name));
  }
  return static_cast<OptionKind>(found - KIND_NAMES.begin());
}

// plugin.registerOption{ key, type, default, title, description, min, max,
// choices }
int registerOption(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail("plugin.registerOption works while the plugin loads only");
  }
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail("registerOption needs a table");
  }
  allowOnly(o_lua, 1,
            {"key", "type", "default", "title", "description", "min", "max",
             "choices"},
            "registerOption");
  OptionSpec spec;
  spec.key = stringField(o_lua, 1, "key", "registerOption").value_or("");
  const std::optional<std::string> type =
      stringField(o_lua, 1, "type", "registerOption");
  if (!type) {
    fail("registerOption: \"type\" is needed");
  }
  spec.kind = kindOf(*type);
  spec.title = stringField(o_lua, 1, "title", "registerOption").value_or("");
  spec.description =
      stringField(o_lua, 1, "description", "registerOption").value_or("");
  spec.min = numberField(o_lua, 1, "min");
  spec.max = numberField(o_lua, 1, "max");
  spec.choices = choicesAt(o_lua, 1);
  if (pushField(o_lua, 1, "default") == LUA_TNIL) {
    lua_pop(o_lua, 1);
    fail("registerOption: \"default\" is needed");
  }
  spec.fallback = valueAt(o_lua, -1, "registerOption: \"default\"");
  lua_pop(o_lua, 1);

  if (auto good = OptionRules::checkSpec(spec); !good) {
    fail(std::format("registerOption: {}", good.error()));
  }
  // As the kind wants it: an integer default of a number is a double.
  spec.fallback = *OptionRules::check(spec, spec.fallback);
  std::vector<OptionSpec>& registered = context.registry.options;
  if (OptionBindings::specOf(context, spec.key) != nullptr) {
    fail(
        std::format("registerOption: the key \"{}\" is there twice", spec.key));
  }
  if (registered.size() >= OptionBindings::MOST_OPTIONS) {
    fail(std::format("a plugin has at most {} options",
                     OptionBindings::MOST_OPTIONS));
  }
  registered.push_back(std::move(spec));
  return 0;
}

// The spec of the key in argument 1. An unknown key is a mistake.
const OptionSpec& specAt(lua_State* const o_lua, const char* const i_what) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.loading) {
    fail(std::format("{} works in a task or a draw function, not in the load",
                     i_what));
  }
  const std::string_view key = stringAt(o_lua, 1, "the key");
  const OptionSpec* const spec = OptionBindings::specOf(context, key);
  if (spec == nullptr) {
    fail(std::format("{}: the plugin has no option \"{}\"", i_what, key));
  }
  return *spec;
}

// options.get(key) --> the value, or the default
int optionsGet(lua_State* const o_lua) {
  const OptionSpec& spec = specAt(o_lua, "options.get");
  OptionBindings::pushValue(
      o_lua, OptionBindings::valueOf(Sandbox::contextOf(o_lua), spec));
  return 1;
}

// options.set(key, value) --> true, or nil, a reason and a message
int optionsSet(lua_State* const o_lua) {
  const OptionSpec& spec = specAt(o_lua, "options.set");
  const OptionValue value = valueAt(o_lua, 2, "options.set: the value");
  auto fits = OptionRules::check(spec, value);
  if (!fits) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "invalid");
    lua_pushstring(o_lua, fits.error().c_str());
    return 3;
  }
  auto kept = OptionBindings::keep(Sandbox::contextOf(o_lua), spec, *fits);
  if (!kept) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "not kept");
    lua_pushstring(o_lua, kept.error().c_str());
    return 3;
  }
  lua_pushboolean(o_lua, 1);
  return 1;
}

// options.onChanged(function(key, value) end), or nil to stop it
int optionsOnChanged(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.canvas != nullptr) {
    fail("options.onChanged does not work in a draw function");
  }
  if (!lua_isnoneornil(o_lua, 1) && lua_type(o_lua, 1) != LUA_TFUNCTION) {
    fail("options.onChanged needs a function, or nil");
  }
  luaL_unref(o_lua, LUA_REGISTRYINDEX, context.changedRef);
  context.changedRef = PluginContext::NO_REF;
  if (lua_type(o_lua, 1) == LUA_TFUNCTION) {
    lua_settop(o_lua, 1);
    context.changedRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  }
  return 0;
}

}  // namespace

void OptionBindings::install(lua_State* const o_lua, const int32_t i_plugin) {
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_pushcfunction(o_lua, guarded<registerOption>);
  lua_setfield(o_lua, plugin, "registerOption");

  const luaL_Reg optionFunctions[] = {entry<optionsGet>("get"),
                                      entry<optionsSet>("set"),
                                      entry<optionsOnChanged>("onChanged"),
                                      {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, optionFunctions, 0);
  lua_setglobal(o_lua, "options");
}

const OptionSpec* OptionBindings::specOf(const PluginContext& i_context,
                                         const std::string_view i_key) {
  const std::vector<OptionSpec>& registered = i_context.registry.options;
  const auto found = std::ranges::find(registered, i_key, &OptionSpec::key);
  return found == registered.end() ? nullptr : &*found;
}

OptionValue OptionBindings::valueOf(const PluginContext& i_context,
                                    const OptionSpec& i_spec) {
  if (i_context.optionStore == nullptr) {
    return i_spec.fallback;
  }
  const std::optional<OptionValue> kept =
      i_context.optionStore->read({.part = i_context.name, .key = i_spec.key});
  if (!kept) {
    return i_spec.fallback;
  }
  auto fits = OptionRules::check(i_spec, *kept);
  if (!fits) {
    return i_spec.fallback;
  }
  return std::move(*fits);
}

std::expected<void, std::string> OptionBindings::keep(
    PluginContext& o_context, const OptionSpec& i_spec,
    const OptionValue& i_value) {
  if (o_context.optionStore == nullptr) {
    return std::unexpected("The app keeps no options");
  }
  const options::OptionId option{.part = o_context.name, .key = i_spec.key};
  if (i_value == i_spec.fallback) {
    o_context.optionStore->remove(option);
    return {};
  }
  return o_context.optionStore->write(option, i_value);
}

void OptionBindings::pushValue(lua_State* const o_lua,
                               const OptionValue& i_value) {
  std::visit(
      [o_lua](const auto& i_held) {
        using Held = std::decay_t<decltype(i_held)>;
        if constexpr (std::is_same_v<Held, bool>) {
          lua_pushboolean(o_lua, i_held ? 1 : 0);
        } else if constexpr (std::is_same_v<Held, int64_t>) {
          lua_pushinteger(o_lua, static_cast<lua_Integer>(i_held));
        } else if constexpr (std::is_same_v<Held, double>) {
          lua_pushnumber(o_lua, i_held);
        } else {
          lua_pushlstring(o_lua, i_held.data(), i_held.size());
        }
      },
      i_value);
}

}  // namespace iv::plugin
