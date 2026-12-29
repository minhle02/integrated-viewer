#include "LogcatBindings.h"

#include <cstddef>
#include <format>
#include <string>
#include <string_view>

#include "BindingSupport.h"
#include "ComponentSupport.h"

// The functions that push an answer hold no object of C++ that must be cleaned:
// an error of memory jumps over their frames.

namespace iv::plugin {
namespace {

constexpr int64_t MOST_LINES = 10000;
constexpr std::string_view LEVELS = "VDIWEFS";

LogAccess* accessOf(lua_State* const o_lua) {
  const PluginChannels* const channels = Sandbox::contextOf(o_lua).channels;
  return channels != nullptr ? channels->log : nullptr;
}

void needTask(lua_State* const o_lua, const char* const i_what) {
  if (schedulerOf(o_lua).running(o_lua) == nullptr) {
    fail(std::format("{} works in a task only", i_what));
  }
}

int pushFailure(lua_State* const o_lua, const std::string& i_reason,
                const std::string& i_message) {
  lua_pushnil(o_lua);
  lua_pushlstring(o_lua, i_reason.data(), i_reason.size());
  lua_pushlstring(o_lua, i_message.data(), i_message.size());
  return 3;
}

// The weak table from an answer to its LogMark, pushed. An answer keeps its
// mark there and not in a field, which a plugin could change.
void pushMarks(lua_State* const o_lua) {
  int& ref = Sandbox::contextOf(o_lua).scanMarksRef;
  if (ref != PluginContext::NO_REF) {
    lua_rawgeti(o_lua, LUA_REGISTRYINDEX, ref);
    return;
  }
  lua_newtable(o_lua);
  lua_createtable(o_lua, 0, 1);
  lua_pushliteral(o_lua, "k");
  lua_setfield(o_lua, -2, "__mode");
  lua_setmetatable(o_lua, -2);
  lua_pushvalue(o_lua, -1);
  ref = luaL_ref(o_lua, LUA_REGISTRYINDEX);
}

// Keeps the mark of the answer at the top of the stack.
void keepMark(lua_State* const o_lua, const LogMark& i_mark) {
  pushMarks(o_lua);
  lua_pushvalue(o_lua, -2);
  auto* const kept =
      static_cast<LogMark*>(lua_newuserdatauv(o_lua, sizeof(LogMark), 0));
  *kept = i_mark;
  lua_rawset(o_lua, -3);
  lua_pop(o_lua, 1);
}

void setString(lua_State* const o_lua, const char* const i_name,
               const std::string& i_value) {
  lua_pushlstring(o_lua, i_value.data(), i_value.size());
  lua_setfield(o_lua, -2, i_name);
}

void setInteger(lua_State* const o_lua, const char* const i_name,
                const std::optional<int64_t>& i_value) {
  if (i_value) {
    lua_pushinteger(o_lua, *i_value);
    lua_setfield(o_lua, -2, i_name);
  }
}

template <class Number>
void setList(lua_State* const o_lua, const char* const i_name,
             const std::vector<Number>& i_numbers) {
  lua_createtable(o_lua, static_cast<int32_t>(i_numbers.size()), 0);
  lua_Integer place = 0;
  for (const Number number : i_numbers) {
    lua_pushinteger(o_lua, static_cast<lua_Integer>(number));
    lua_rawseti(o_lua, -2, ++place);
  }
  lua_setfield(o_lua, -2, i_name);
}

void pushItem(lua_State* const o_lua, const LogTagCount& i_count) {
  lua_createtable(o_lua, 0, 4);
  setString(o_lua, "tag", i_count.tag);
  lua_pushinteger(o_lua, static_cast<lua_Integer>(i_count.lines));
  lua_setfield(o_lua, -2, "lines");
  setList(o_lua, "ids", i_count.ids);
  setList(o_lua, "idLines", i_count.idLines);
}

void pushItem(lua_State* const o_lua, const LogFoundLine& i_line) {
  lua_createtable(o_lua, 0, 7);
  if (!i_line.time.empty()) {
    setString(o_lua, "time", i_line.time);
  }
  setInteger(o_lua, "pid", i_line.pid);
  setInteger(o_lua, "tid", i_line.tid);
  if (!i_line.level.empty()) {
    setString(o_lua, "level", i_line.level);
  }
  setString(o_lua, "tag", i_line.tag);
  setString(o_lua, "message", i_line.message);
  setString(o_lua, "text", i_line.text);
}

template <class Item>
int32_t pushItems(lua_State* const o_lua, const LogScanDone& i_done,
                  const std::vector<Item>& i_items) {
  lua_createtable(o_lua, static_cast<int32_t>(i_items.size()), 1);
  lua_Integer place = 0;
  for (const Item& item : i_items) {
    pushItem(o_lua, item);
    lua_rawseti(o_lua, -2, ++place);
  }
  lua_pushboolean(o_lua, i_done.cut ? 1 : 0);
  lua_setfield(o_lua, -2, "cut");
  keepMark(o_lua, i_done.mark);
  return 1;
}

// Starts a scan for the task that runs, and gives 0. If it cannot, it pushes
// why, and gives the count of values.
template <class Ask>
int startScan(lua_State* const o_lua, const char* const i_what,
              const Ask& i_ask) {
  Task& task = runningTask(o_lua, i_what);
  LogAccess* const access = accessOf(o_lua);
  if (access == nullptr) {
    return pushFailure(o_lua, "no log", "");
  }
  if (schedulerOf(o_lua).scanWaits() >= PluginContext::MOST_SCANS) {
    return pushFailure(o_lua, "busy", "");
  }
  const std::expected<uint64_t, LogScanFailure> ticket = i_ask(*access);
  if (!ticket) {
    return pushFailure(o_lua, ticket.error().reason, ticket.error().message);
  }
  task.wait = ScanWait{*ticket};
  return 0;
}

int pushScanAnswer(lua_State* const o_lua) {
  Task* const task = schedulerOf(o_lua).running(o_lua);
  return task != nullptr ? schedulerOf(o_lua).pushWake(o_lua, *task) : 0;
}

int afterScan(lua_State* const o_lua, const int /*i_status*/,
              const lua_KContext /*i_context*/) {
  return guarded<pushScanAnswer>(o_lua);
}

template <LogIdKind Kind>
int countLines(lua_State* const o_lua) {
  constexpr const char* NAME = Kind == LOG_ID_KIND_PID
                                   ? "logcat.countLinesByTagAndPid"
                                   : "logcat.countLinesByTagAndTid";
  const int given = startScan(
      o_lua, NAME, [](LogAccess& o_access) { return o_access.count(Kind); });
  return given > 0 ? given : lua_yieldk(o_lua, 0, 0, afterScan);
}

// A pattern of findLines: a string, or { pattern, ignoreCase = true }.
std::optional<LogPattern> patternAt(lua_State* const o_lua,
                                    const Fields& i_fields,
                                    const char* const i_name) {
  const int32_t type = i_fields.push(i_name);
  if (type != LUA_TTABLE) {
    lua_pop(o_lua, 1);
    const auto text = i_fields.string(i_name);
    return text ? std::optional(LogPattern{std::string(*text), false})
                : std::nullopt;
  }
  const std::string what = std::format("logcat.findLines: \"{}\"", i_name);
  const Fields pattern(o_lua, -1, what);
  pattern.allow({"ignoreCase"}, {}, true);
  LogPattern made;
  made.ignoreCase = pattern.boolean("ignoreCase").value_or(false);
  lua_rawgeti(o_lua, -1, 1);
  made.pattern = stringAt(o_lua, -1, what.c_str());
  lua_pop(o_lua, 2);
  return made;
}

std::string levelsAt(lua_State* const o_lua, const Fields& i_fields) {
  std::string levels;
  const int32_t type = i_fields.push("levels");
  if (type != LUA_TNIL && type != LUA_TTABLE) {
    fail("logcat.findLines: \"levels\" is a list, such as { \"W\", \"E\" }");
  }
  const lua_Unsigned count = type == LUA_TTABLE ? lua_rawlen(o_lua, -1) : 0U;
  for (lua_Unsigned index = 1U; index <= count; ++index) {
    lua_rawgeti(o_lua, -1, static_cast<lua_Integer>(index));
    const std::string_view level =
        stringAt(o_lua, -1, "logcat.findLines: a level");
    if (level.size() != 1U || !LEVELS.contains(level.front())) {
      fail(std::format("logcat.findLines: there is no level \"{}\"", level));
    }
    levels += level;
    lua_pop(o_lua, 1);
  }
  lua_pop(o_lua, 1);
  return levels;
}

LogFind findAt(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "logcat.findLines");
  fields.allow({"pid", "tid", "tag", "message", "levels", "limit"});
  LogFind find;
  for (size_t slot = 0U; slot < QUICK_SLOT_MAX; ++slot) {
    find.patterns.at(slot) =
        patternAt(o_lua, fields, QUICK_SLOT_NAMES.at(slot));
  }
  find.levels = levelsAt(o_lua, fields);
  const std::optional<int64_t> limit = fields.integer("limit");
  if (!limit || *limit < 1 || *limit > MOST_LINES) {
    fail(std::format("logcat.findLines: \"limit\" is needed, from 1 to {}",
                     MOST_LINES));
  }
  find.limit = static_cast<uint32_t>(*limit);
  return find;
}

int findLines(lua_State* const o_lua) {
  int given = 0;
  {
    // Gone before the yield, which jumps over this frame.
    const LogFind find = findAt(o_lua);
    given = startScan(o_lua, "logcat.findLines", [&find](LogAccess& o_access) {
      return o_access.find(find);
    });
  }
  return given > 0 ? given : lua_yieldk(o_lua, 0, 0, afterScan);
}

int isCurrent(lua_State* const o_lua) {
  needTask(o_lua, "logcat.isCurrent");
  if (lua_type(o_lua, 1) != LUA_TTABLE) {
    fail("logcat.isCurrent needs the answer of a scan");
  }
  pushMarks(o_lua);
  lua_pushvalue(o_lua, 1);
  lua_rawget(o_lua, -2);
  const auto* const mark =
      static_cast<const LogMark*>(lua_touserdata(o_lua, -1));
  if (mark == nullptr) {
    fail("logcat.isCurrent needs the answer of a scan");
  }
  const LogAccess* const access = accessOf(o_lua);
  lua_pushboolean(o_lua, access != nullptr && access->mark() == *mark ? 1 : 0);
  return 1;
}

int quickFilter(lua_State* const o_lua) {
  needTask(o_lua, "logcat.quickFilter");
  // Not a local: a push can jump over this frame.
  QuickTexts& texts = Sandbox::contextOf(o_lua).quickTexts;
  const LogAccess* const access = accessOf(o_lua);
  texts = access != nullptr ? access->quickFilter() : QuickTexts{};
  lua_createtable(o_lua, 0, QUICK_SLOT_MAX);
  for (size_t slot = 0U; slot < QUICK_SLOT_MAX; ++slot) {
    if (const std::optional<std::string>& text = texts.at(slot);
        text && !text->empty()) {
      setString(o_lua, QUICK_SLOT_NAMES.at(slot), *text);
    }
  }
  return 1;
}

int setQuickFilter(lua_State* const o_lua) {
  needTask(o_lua, "logcat.setQuickFilter");
  const Fields fields(o_lua, 1, "logcat.setQuickFilter");
  fields.allow({"pid", "tid", "tag", "message"});
  QuickTexts texts;
  for (size_t slot = 0U; slot < QUICK_SLOT_MAX; ++slot) {
    if (const auto text = fields.string(QUICK_SLOT_NAMES.at(slot))) {
      texts.at(slot) = std::string(*text);
    }
  }
  if (LogAccess* const access = accessOf(o_lua)) {
    access->setQuickFilter(texts);
  }
  return 0;
}

}  // namespace

void LogcatBindings::install(lua_State* const o_lua) {
  const luaL_Reg functions[] = {
      entry<countLines<LOG_ID_KIND_PID>>("countLinesByTagAndPid"),
      entry<countLines<LOG_ID_KIND_TID>>("countLinesByTagAndTid"),
      entry<findLines>("findLines"),
      entry<isCurrent>("isCurrent"),
      entry<quickFilter>("quickFilter"),
      entry<setQuickFilter>("setQuickFilter"),
      {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, functions, 0);
  lua_setglobal(o_lua, "logcat");
}

int32_t LogcatBindings::pushScan(lua_State* const o_lua,
                                 const std::optional<LogScanDone>& i_done) {
  if (!i_done) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "closed");
    return 2;
  }
  if (const auto* const counts =
          std::get_if<std::vector<LogTagCount>>(&i_done->result)) {
    return pushItems(o_lua, *i_done, *counts);
  }
  if (const auto* const lines =
          std::get_if<std::vector<LogFoundLine>>(&i_done->result)) {
    return pushItems(o_lua, *i_done, *lines);
  }
  const auto* const failure = std::get_if<LogScanFailure>(&i_done->result);
  return pushFailure(o_lua, failure->reason, failure->message);
}

}  // namespace iv::plugin
