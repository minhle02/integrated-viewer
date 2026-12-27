#include "LogPaintBindings.h"

#include <algorithm>
#include <format>
#include <memory>
#include <new>
#include <string>

#include "BindingSupport.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "iv/ui/UserColor.h"

// The functions that make tables are plain Lua functions with no object of C++
// that must be cleaned: an error of memory jumps over their frames.

namespace iv::plugin {
namespace {

constexpr const char* MATCHER_TYPE = "iv.plugin.LogMatcher";
constexpr std::array<const char*, LOG_FIELD_MAX> FIELD_NAMES{
    "time", "pid", "tid", "level", "tag", "message"};
constexpr std::array<const char*, LOG_PANEL_MAX> PANEL_NAMES{"log", "search"};

struct MatcherBox {
  std::shared_ptr<const LogMatcher> matcher;
};

int collectMatcher(lua_State* const o_lua) {
  static_cast<MatcherBox*>(lua_touserdata(o_lua, 1))->~MatcherBox();
  return 0;
}

void setString(lua_State* const o_lua, const char* const i_name,
               const std::string_view i_value) {
  lua_pushlstring(o_lua, i_value.data(), i_value.size());
  lua_setfield(o_lua, -2, i_name);
}

// {from = , to = }, from 1 and both ends in.
void pushRange(lua_State* const o_lua, const LogRange& i_range) {
  lua_createtable(o_lua, 0, 2);
  lua_pushinteger(o_lua, lua_Integer{i_range.offset} + 1);
  lua_setfield(o_lua, -2, "from");
  lua_pushinteger(o_lua, lua_Integer{i_range.offset} + i_range.length);
  lua_setfield(o_lua, -2, "to");
}

// Puts the matches of the text at index 2 into the context, from the byte at
// i_from on.
void search(lua_State* const o_lua, const std::string_view i_text,
            const size_t i_from) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  const auto* const box = static_cast<const MatcherBox*>(
      lua_touserdata(o_lua, lua_upvalueindex(1)));
  context.logMatches.clear();
  box->matcher->matches(i_text, i_from, context.logMatches);
}

// q:find(s, init) --> from, to of the first match, or nothing
int queryFind(lua_State* const o_lua) {
  const std::string_view text = stringAt(o_lua, 2, "find: the text");
  lua_Integer init = 1;
  if (!lua_isnoneornil(o_lua, 3)) {
    int isInteger = 0;
    init = lua_tointegerx(o_lua, 3, &isInteger);
    if (isInteger == 0) {
      fail("find: init must be an integer");
    }
  }
  const auto size = static_cast<lua_Integer>(text.size());
  // As string.find: a negative init counts from the end.
  if (init < 0) {
    init = std::max<lua_Integer>(1, size + init + 1);
  }
  init = std::max<lua_Integer>(1, init);
  if (init > size) {
    return 0;
  }
  search(o_lua, text, static_cast<size_t>(init - 1));
  const std::vector<LogMatch>& matches = Sandbox::contextOf(o_lua).logMatches;
  if (matches.empty()) {
    return 0;
  }
  const LogRange whole = matches.front().whole;
  lua_pushinteger(o_lua, lua_Integer{whole.offset} + 1);
  lua_pushinteger(o_lua, lua_Integer{whole.offset} + whole.length);
  return 2;
}

// q:matches(s) --> { {from, to, groups = { {from, to} | false, ... }}, ... }
int queryMatches(lua_State* const o_lua) {
  search(o_lua, stringAt(o_lua, 2, "matches: the text"), 0U);
  const std::vector<LogMatch>& matches = Sandbox::contextOf(o_lua).logMatches;
  lua_createtable(o_lua, static_cast<int>(matches.size()), 0);
  for (size_t index = 0U; index < matches.size(); ++index) {
    const LogMatch& match = matches[index];
    pushRange(o_lua, match.whole);
    lua_createtable(o_lua, static_cast<int>(match.groups.size()), 0);
    for (size_t group = 0U; group < match.groups.size(); ++group) {
      if (const std::optional<LogRange>& part = match.groups[group]) {
        pushRange(o_lua, *part);
      } else {
        lua_pushboolean(o_lua, 0);  // so that ipairs goes on
      }
      lua_rawseti(o_lua, -2, static_cast<lua_Integer>(group) + 1);
    }
    lua_setfield(o_lua, -2, "groups");
    lua_rawseti(o_lua, -2, static_cast<lua_Integer>(index) + 1);
  }
  return 1;
}

// A query as a table. i_active: it is the active search.
void pushQuery(lua_State* const o_lua, const LogQuery& i_query,
               const bool i_active) {
  lua_createtable(o_lua, 0, 7);
  setString(o_lua, "pattern", i_query.pattern);
  lua_pushboolean(o_lua, i_query.ignoreCase ? 1 : 0);
  lua_setfield(o_lua, -2, "ignoreCase");
  if (i_active) {
    setString(o_lua, "text", i_query.text);
    lua_pushboolean(o_lua, i_query.regex ? 1 : 0);
    lua_setfield(o_lua, -2, "regex");
    lua_createtable(o_lua, static_cast<int>(i_query.groups.size()), 0);
    for (size_t index = 0U; index < i_query.groups.size(); ++index) {
      pushRange(o_lua, i_query.groups[index]);
      lua_rawseti(o_lua, -2, static_cast<lua_Integer>(index) + 1);
    }
    lua_setfield(o_lua, -2, "groups");
  }
  // The methods keep the matcher, which outlives what is applied now.
  void* const memory = lua_newuserdatauv(o_lua, sizeof(MatcherBox), 0);
  new (memory) MatcherBox{i_query.matcher};
  luaL_setmetatable(o_lua, MATCHER_TYPE);
  lua_pushvalue(o_lua, -1);
  lua_pushcclosure(o_lua, guarded<queryFind>, 1);
  lua_setfield(o_lua, -3, "find");
  lua_pushcclosure(o_lua, guarded<queryMatches>, 1);
  lua_setfield(o_lua, -2, "matches");
}

void setQuery(lua_State* const o_lua, const char* const i_name,
              const std::optional<LogQuery>& i_query) {
  if (i_query) {
    pushQuery(o_lua, *i_query, false);
    lua_setfield(o_lua, -2, i_name);
  }
}

void pushFilter(lua_State* const o_lua, const LogFilterView& i_filter) {
  lua_createtable(o_lua, 0, 10);
  if (!i_filter.kind.empty()) {
    setString(o_lua, "name", i_filter.name);
    setString(o_lua, "kind", i_filter.kind);
    setString(o_lua, "style", i_filter.style);
  }
  if (i_filter.color) {
    setString(o_lua, "color", *i_filter.color);
  }
  if (!i_filter.levels.empty()) {
    lua_createtable(o_lua, static_cast<int>(i_filter.levels.size()), 0);
    for (size_t index = 0U; index < i_filter.levels.size(); ++index) {
      lua_pushlstring(o_lua, i_filter.levels[index].data(),
                      i_filter.levels[index].size());
      lua_rawseti(o_lua, -2, static_cast<lua_Integer>(index) + 1);
    }
    lua_setfield(o_lua, -2, "levels");
  }
  setQuery(o_lua, "pid", i_filter.pid);
  setQuery(o_lua, "tid", i_filter.tid);
  setQuery(o_lua, "tag", i_filter.tag);
  setQuery(o_lua, "message", i_filter.message);
  setQuery(o_lua, "line", i_filter.line);
}

// Drops the tables of an older version of what is applied.
void follow(lua_State* const o_lua, PluginContext& o_context,
            const uint64_t i_version) {
  if (o_context.logVersion == i_version) {
    return;
  }
  for (int& ref : o_context.logViewRefs) {
    luaL_unref(o_lua, LUA_REGISTRYINDEX, ref);
    ref = PluginContext::NO_REF;
  }
  luaL_unref(o_lua, LUA_REGISTRYINDEX, o_context.logSearchRef);
  o_context.logSearchRef = PluginContext::NO_REF;
  o_context.logVersion = i_version;
}

void pushView(lua_State* const o_lua, const LogContext& i_applied,
              const LogPanel i_panel) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  int& ref = context.logViewRefs.at(i_panel);
  if (ref != PluginContext::NO_REF) {
    lua_rawgeti(o_lua, LUA_REGISTRYINDEX, ref);
    return;
  }
  lua_createtable(o_lua, 0, 4);
  lua_pushstring(o_lua, PANEL_NAMES.at(i_panel));
  lua_setfield(o_lua, -2, "panel");
  if (i_applied.search) {
    pushQuery(o_lua, *i_applied.search, true);
    lua_setfield(o_lua, -2, "search");
  }
  pushFilter(o_lua, i_applied.quick);
  lua_setfield(o_lua, -2, "quick");
  lua_createtable(o_lua, static_cast<int>(i_applied.filters.size()), 0);
  for (size_t index = 0U; index < i_applied.filters.size(); ++index) {
    pushFilter(o_lua, i_applied.filters[index]);
    lua_rawseti(o_lua, -2, static_cast<lua_Integer>(index) + 1);
  }
  lua_setfield(o_lua, -2, "filters");
  lua_pushvalue(o_lua, -1);
  ref = luaL_ref(o_lua, LUA_REGISTRYINDEX);
}

// One call of a painter.
struct PaintCall {
  const LogContext* applied = nullptr;
  uint64_t version = 0U;
  // Null: the painter of the query.
  const LogLineView* line = nullptr;
  LogPanel panel = LOG_PANEL_LOG;
  std::vector<LogPaint>* paints = nullptr;
};

// Makes the arguments, and calls the painter. Gives what it returned.
int callPainter(lua_State* const o_lua) {
  const auto* const call =
      static_cast<const PaintCall*>(lua_touserdata(o_lua, 1));
  PluginContext& context = Sandbox::contextOf(o_lua);
  follow(o_lua, context, call->version);
  if (call->line == nullptr) {
    const std::optional<FunctionRef>& painter =
        context.registry.logQueryPainter;
    const std::optional<LogQuery>& search = call->applied->search;
    if (!painter || !search) {
      return 0;
    }
    lua_rawgeti(o_lua, LUA_REGISTRYINDEX, painter->id);
    if (context.logSearchRef == PluginContext::NO_REF) {
      pushQuery(o_lua, *search, true);
      context.logSearchRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
    }
    lua_rawgeti(o_lua, LUA_REGISTRYINDEX, context.logSearchRef);
    lua_call(o_lua, 1, 1);
    return 1;
  }
  const LogLineView& line = *call->line;
  const std::optional<FunctionRef>& painter = context.registry.logPainter;
  if (!painter) {
    return 0;
  }
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, painter->id);
  lua_createtable(o_lua, 0, 7);
  if (!line.time.empty()) {
    setString(o_lua, "time", line.time);
  }
  if (line.pid) {
    lua_pushinteger(o_lua, *line.pid);
    lua_setfield(o_lua, -2, "pid");
  }
  if (line.tid) {
    lua_pushinteger(o_lua, *line.tid);
    lua_setfield(o_lua, -2, "tid");
  }
  if (!line.level.empty()) {
    setString(o_lua, "level", line.level);
  }
  setString(o_lua, "tag", line.tag);
  setString(o_lua, "message", line.message);
  setString(o_lua, "text", line.text);
  pushView(o_lua, *call->applied, call->panel);
  lua_call(o_lua, 2, 1);
  return 1;
}

// The integer field of a paint, or none.
std::optional<lua_Integer> positionField(lua_State* const o_lua,
                                         const int32_t i_table,
                                         const char* const i_name) {
  if (pushField(o_lua, i_table, i_name) == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return std::nullopt;
  }
  int isInteger = 0;
  const lua_Integer value = lua_tointegerx(o_lua, -1, &isInteger);
  if (lua_type(o_lua, -1) != LUA_TNUMBER || isInteger == 0) {
    fail(std::format("a paint: \"{}\" must be an integer", i_name));
  }
  lua_pop(o_lua, 1);
  return value;
}

ui::UserLook lookOf(lua_State* const o_lua, const int32_t i_paint) {
  const auto color = stringField(o_lua, i_paint, "color", "a paint");
  if (!color) {
    fail("a paint: \"color\" is missing");
  }
  // A color is "blue lighter" here, and "blue-lighter" in the settings.
  std::string name = *color;
  std::ranges::replace(name, ' ', '-');
  const auto found = ui::UserColors::find(name);
  if (!found) {
    fail(std::format("a paint: \"{}\" is not a user color", *color));
  }
  const auto style = stringField(o_lua, i_paint, "style", "a paint");
  if (style && *style != "color" && *style != "highlight") {
    fail(
        std::format("a paint: the style is \"color\" or \"highlight\", not "
                    "\"{}\"",
                    *style));
  }
  return {*found, style == "highlight" ? ui::USER_COLOR_STYLE_HIGHLIGHT
                                       : ui::USER_COLOR_STYLE_TEXT};
}

bool continues(const char i_byte) {
  return (static_cast<uint8_t>(i_byte) & 0xC0U) == 0x80U;
}

// The paint of the table at the top, if it paints anything. i_line: the row,
// or null for the query, whose text is i_text.
std::optional<LogPaint> paintAt(lua_State* const o_lua,
                                const LogLineView* const i_line,
                                const std::string_view i_text) {
  const int32_t paint = lua_gettop(o_lua);
  allowOnly(o_lua, paint, {"field", "from", "to", "color", "style"}, "a paint");
  const auto field = stringField(o_lua, paint, "field", "a paint");
  const std::optional<lua_Integer> from = positionField(o_lua, paint, "from");
  const std::optional<lua_Integer> to = positionField(o_lua, paint, "to");
  LogPaint made{.wholeRow = false, .range = {}, .look = lookOf(o_lua, paint)};
  // The part of the text that the positions count in.
  LogRange base{0U, static_cast<uint32_t>(i_text.size())};
  if (field) {
    if (i_line == nullptr) {
      fail("a paint of the query has no \"field\"");
    }
    const auto place = std::ranges::distance(
        FIELD_NAMES.begin(), std::ranges::find(FIELD_NAMES, *field));
    if (place == std::ranges::ssize(FIELD_NAMES)) {
      fail(std::format("a paint: there is no field \"{}\"", *field));
    }
    base = i_line->parts.at(static_cast<size_t>(place));
  } else if (i_line != nullptr && !from && !to) {
    made.wholeRow = true;
    return made;
  }
  const auto length = static_cast<lua_Integer>(base.length);
  const lua_Integer first = std::max<lua_Integer>(1, from.value_or(1));
  const lua_Integer last = std::min(length, to.value_or(length));
  if (last < first) {
    return std::nullopt;
  }
  size_t start = base.offset + static_cast<size_t>(first - 1);
  size_t end = base.offset + static_cast<size_t>(last);
  // A range takes whole characters.
  while (start > 0U && start < i_text.size() && continues(i_text[start])) {
    --start;
  }
  while (end < i_text.size() && continues(i_text[end])) {
    ++end;
  }
  made.range = {static_cast<uint32_t>(start),
                static_cast<uint32_t>(end - start)};
  return made;
}

// Reads what a painter returned, at index 1, into the call's paints.
int readPaints(lua_State* const o_lua) {
  const auto* const call =
      static_cast<const PaintCall*>(lua_touserdata(o_lua, 2));
  lua_settop(o_lua, 1);
  if (lua_isnil(o_lua, 1)) {
    return 0;
  }
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail("a painter returns a list of paints, or nothing");
  }
  const lua_Unsigned count = lua_rawlen(o_lua, 1);
  if (count > LogPaintBindings::MOST_PAINTS) {
    fail(std::format("a painter returned {} paints: at most {}", count,
                     LogPaintBindings::MOST_PAINTS));
  }
  std::string_view text;
  if (call->line != nullptr) {
    text = call->line->text;
  } else if (const std::optional<LogQuery>& search = call->applied->search) {
    text = search->text;
  }
  for (lua_Unsigned index = 1U; index <= count; ++index) {
    if (lua_rawgeti(o_lua, 1, static_cast<lua_Integer>(index)) != LUA_TTABLE) {
      fail("a paint must be a table");
    }
    if (const auto paint = paintAt(o_lua, call->line, text)) {
      call->paints->push_back(*paint);
    }
    lua_pop(o_lua, 1);
  }
  return 0;
}

std::optional<std::string> paint(lua_State* const o_lua, PaintCall i_call) {
  lua_pushcfunction(o_lua, callPainter);
  lua_pushlightuserdata(o_lua, &i_call);
  if (auto message = Sandbox::call(o_lua, 1, 1)) {
    return message;
  }
  // What it returned is under the reader and its second argument.
  lua_pushcfunction(o_lua, guarded<readPaints>);
  lua_insert(o_lua, -2);
  lua_pushlightuserdata(o_lua, &i_call);
  return Sandbox::call(o_lua, 2, 0);
}

// registerLogcatPainter and registerLogcatQueryPainter
void keepPainter(lua_State* const o_lua, std::optional<FunctionRef>& o_ref,
                 const char* const i_what) {
  if (!Sandbox::contextOf(o_lua).loading) {
    fail(std::format("{} works only in the load", i_what));
  }
  if (lua_type(o_lua, 1) != LUA_TFUNCTION) {
    fail(std::format("{} needs a function", i_what));
  }
  if (o_ref) {
    fail(std::format("{} works once", i_what));
  }
  lua_settop(o_lua, 1);
  o_ref = FunctionRef{luaL_ref(o_lua, LUA_REGISTRYINDEX)};
}

int registerLogcatPainter(lua_State* const o_lua) {
  keepPainter(o_lua, Sandbox::contextOf(o_lua).registry.logPainter,
              "plugin.registerLogcatPainter");
  return 0;
}

int registerLogcatQueryPainter(lua_State* const o_lua) {
  keepPainter(o_lua, Sandbox::contextOf(o_lua).registry.logQueryPainter,
              "plugin.registerLogcatQueryPainter");
  return 0;
}

// A painter that asks for a repaint would paint without end.
int repaintLogcat(lua_State* const o_lua) {
  const TaskScheduler* const scheduler = Sandbox::contextOf(o_lua).scheduler;
  if (scheduler == nullptr || scheduler->running(o_lua) == nullptr) {
    fail("plugin.repaintLogcat works only in a task");
  }
  ++Sandbox::contextOf(o_lua).paintEpoch;
  return 0;
}

}  // namespace

void LogPaintBindings::install(lua_State* const o_lua, const int32_t i_plugin) {
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  luaL_newmetatable(o_lua, MATCHER_TYPE);
  lua_pushcfunction(o_lua, collectMatcher);
  lua_setfield(o_lua, -2, "__gc");
  lua_pop(o_lua, 1);
  lua_pushcfunction(o_lua, guarded<registerLogcatPainter>);
  lua_setfield(o_lua, plugin, "registerLogcatPainter");
  lua_pushcfunction(o_lua, guarded<registerLogcatQueryPainter>);
  lua_setfield(o_lua, plugin, "registerLogcatQueryPainter");
  lua_pushcfunction(o_lua, guarded<repaintLogcat>);
  lua_setfield(o_lua, plugin, "repaintLogcat");
}

std::optional<std::string> LogPaintBindings::paintLine(
    lua_State* const o_lua, const LogContext& i_context,
    const uint64_t i_version, const LogLineView& i_line, const LogPanel i_panel,
    std::vector<LogPaint>& o_paints) {
  return paint(o_lua, {&i_context, i_version, &i_line, i_panel, &o_paints});
}

std::optional<std::string> LogPaintBindings::paintQuery(
    lua_State* const o_lua, const LogContext& i_context,
    const uint64_t i_version, std::vector<LogPaint>& o_paints) {
  return paint(o_lua,
               {&i_context, i_version, nullptr, LOG_PANEL_SEARCH, &o_paints});
}

}  // namespace iv::plugin
