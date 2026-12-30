#include "FuzzyBindings.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string_view>
#include <vector>

#include "BindingSupport.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "iv/base/FuzzyMatch.h"

namespace iv::plugin {
namespace {

constexpr size_t MOST_NAMES = 20000U;
constexpr size_t MOST_HITS = 1000U;

// Gives the names at index 2 to the context. They are strings of Lua, which the
// table keeps while the call runs.
void readNames(lua_State* const o_lua) {
  if (lua_type(o_lua, 2) != LUA_TTABLE) {
    fail("fuzzy.match: the names are a list of strings");
  }
  const lua_Unsigned length = lua_rawlen(o_lua, 2);
  if (length > MOST_NAMES) {
    fail(std::format("fuzzy.match takes at most {} names", MOST_NAMES));
  }
  const auto count = static_cast<size_t>(length);
  std::vector<std::string_view>& names = Sandbox::contextOf(o_lua).fuzzyNames;
  names.clear();
  names.reserve(count);
  for (size_t index = 1U; index <= count; ++index) {
    if (lua_rawgeti(o_lua, 2, static_cast<lua_Integer>(index)) != LUA_TSTRING) {
      fail(std::format("fuzzy.match: name {} is not a string", index));
    }
    size_t size = 0U;
    const char* const text = lua_tolstring(o_lua, -1, &size);
    names.emplace_back(text, size);
    lua_pop(o_lua, 1);
  }
}

size_t limitAt(lua_State* const o_lua, const int32_t i_index) {
  const double limit = lua_type(o_lua, i_index) == LUA_TNUMBER
                           ? lua_tonumber(o_lua, i_index)
                           : 0.0;
  if (!(std::floor(limit) == limit && limit >= 1.0 &&
        limit <= static_cast<double>(MOST_HITS))) {
    fail(std::format("fuzzy.match: the limit is from 1 to {}", MOST_HITS));
  }
  return static_cast<size_t>(limit);
}

// { index = , distance = , spread = , marks = { ... } }, with places from 1.
void pushHit(lua_State* const o_lua, const base::FuzzyHit& i_hit) {
  lua_createtable(o_lua, 0, 4);
  lua_pushinteger(o_lua, static_cast<lua_Integer>(i_hit.index) + 1);
  lua_setfield(o_lua, -2, "index");
  lua_pushinteger(o_lua, static_cast<lua_Integer>(i_hit.distance));
  lua_setfield(o_lua, -2, "distance");
  lua_pushinteger(o_lua, static_cast<lua_Integer>(i_hit.spread));
  lua_setfield(o_lua, -2, "spread");
  lua_createtable(o_lua, static_cast<int32_t>(i_hit.marks.size()), 0);
  lua_Integer place = 0;
  for (const size_t mark : i_hit.marks) {
    lua_pushinteger(o_lua, static_cast<lua_Integer>(mark) + 1);
    lua_rawseti(o_lua, -2, ++place);
  }
  lua_setfield(o_lua, -2, "marks");
}

// fuzzy.match(word, names, limit): the hits, the best first.
int fuzzyMatch(lua_State* const o_lua) {
  if (schedulerOf(o_lua).running(o_lua) == nullptr) {
    fail("fuzzy.match works in a task only");
  }
  const std::string_view word = stringAt(o_lua, 1, "fuzzy.match: the word");
  const size_t limit = limitAt(o_lua, 3);
  readNames(o_lua);
  PluginContext& context = Sandbox::contextOf(o_lua);
  // The hits are not a local: a push can jump over this frame.
  context.fuzzyHits = base::FuzzyMatch::match(word, context.fuzzyNames, limit);
  context.fuzzyNames.clear();
  lua_createtable(o_lua, static_cast<int32_t>(context.fuzzyHits.size()), 0);
  lua_Integer place = 0;
  for (const base::FuzzyHit& hit : context.fuzzyHits) {
    pushHit(o_lua, hit);
    lua_rawseti(o_lua, -2, ++place);
  }
  context.fuzzyHits.clear();
  return 1;
}

}  // namespace

void FuzzyBindings::install(lua_State* const o_lua) {
  const luaL_Reg functions[] = {entry<fuzzyMatch>("match"), {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, functions, 0);
  lua_setglobal(o_lua, "fuzzy");
}

}  // namespace iv::plugin
