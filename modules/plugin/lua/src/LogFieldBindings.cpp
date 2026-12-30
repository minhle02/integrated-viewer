#include "LogFieldBindings.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "BindingSupport.h"
#include "ComponentSupport.h"

namespace iv::plugin {
namespace {

// What a word is between.
constexpr std::string_view EDGES = "|()^$";

// Which function got a field.
enum FieldUse : uint8_t {
  FIELD_USE_EDIT = 0,
  FIELD_USE_PICK,
  FIELD_USE_MAX,
};

// The methods of a field have the revision of its text as the first upvalue,
// and its FieldUse as the second.
uint64_t revisionOf(lua_State* const o_lua) {
  return static_cast<uint64_t>(lua_tointeger(o_lua, lua_upvalueindex(1)));
}

FieldUse useOf(lua_State* const o_lua) {
  return static_cast<FieldUse>(lua_tointeger(o_lua, lua_upvalueindex(2)));
}

bool isCurrent(lua_State* const o_lua) {
  const PluginContext::LogField& field = Sandbox::contextOf(o_lua).logField;
  return field.text && field.revision == revisionOf(o_lua);
}

void needTask(lua_State* const o_lua, const char* const i_what) {
  if (schedulerOf(o_lua).running(o_lua) == nullptr) {
    fail(std::format("{} works in a task only", i_what));
  }
}

// Reads the byte positions of the marks, from 1.
void readMarks(lua_State* const o_lua, const Fields& i_row,
               LogFieldRow& o_row) {
  const int32_t type = i_row.push("marks");
  if (type == LUA_TNIL) {
    lua_pop(o_lua, 1);
    return;
  }
  if (type != LUA_TTABLE) {
    fail("field:showSuggestions: \"marks\" is a list of positions");
  }
  const auto size = static_cast<lua_Integer>(o_row.text.size());
  const lua_Unsigned count = lua_rawlen(o_lua, -1);
  for (lua_Unsigned index = 1U; index <= count; ++index) {
    lua_rawgeti(o_lua, -1, static_cast<lua_Integer>(index));
    int isInteger = 0;
    const lua_Integer mark = lua_tointegerx(o_lua, -1, &isInteger);
    if (isInteger == 0 || mark < 1 || mark > size) {
      fail(
          "field:showSuggestions: a mark is a position in the text of its row");
    }
    o_row.marks.push_back(static_cast<size_t>(mark - 1));
    lua_pop(o_lua, 1);
  }
  lua_pop(o_lua, 1);
  std::ranges::sort(o_row.marks);
  const auto same = std::ranges::unique(o_row.marks);
  o_row.marks.erase(same.begin(), same.end());
}

// Reads the row at the top of the stack.
void readRow(lua_State* const o_lua, LogFieldRow& o_row) {
  const Fields fields(o_lua, -1, "field:showSuggestions: a row");
  fields.allow({"text", "detail", "marks", "guess", "indent", "onPicked"});
  o_row.text = fields.string("text").value_or("");
  if (o_row.text.empty()) {
    fail("field:showSuggestions: a row needs a \"text\"");
  }
  o_row.detail = fields.string("detail").value_or("");
  o_row.guess = fields.boolean("guess").value_or(false);
  o_row.indent = fields.boolean("indent").value_or(false);
  readMarks(o_lua, fields, o_row);
  const int32_t type = fields.push("onPicked");
  if (type == LUA_TFUNCTION) {
    o_row.onPicked = FunctionRef{luaL_ref(o_lua, LUA_REGISTRYINDEX)};
    return;
  }
  lua_pop(o_lua, 1);
  if (type != LUA_TNIL) {
    fail("field:showSuggestions: \"onPicked\" must be a function");
  }
}

// Reads the groups at index 2 into o_rows. Rows that cannot show are not read.
void readGroups(lua_State* const o_lua, LogFieldRows& o_rows) {
  if (lua_type(o_lua, 2) != LUA_TTABLE) {
    fail("field:showSuggestions needs a list of groups");
  }
  size_t left = LogFieldRows::MOST;
  const lua_Unsigned groups = lua_rawlen(o_lua, 2);
  for (lua_Unsigned at = 1U; at <= groups && left > 0U; ++at) {
    lua_rawgeti(o_lua, 2, static_cast<lua_Integer>(at));
    const Fields fields(o_lua, -1, "field:showSuggestions: a group");
    fields.allow({"heading", "rows"});
    LogFieldGroup& group = o_rows.groups.emplace_back();
    group.heading = fields.string("heading").value_or("");
    if (fields.push("rows") != LUA_TTABLE) {
      fail("field:showSuggestions: a group needs a list of \"rows\"");
    }
    const lua_Unsigned rows = lua_rawlen(o_lua, -1);
    for (lua_Unsigned row = 1U; row <= rows && left > 0U; ++row, --left) {
      lua_rawgeti(o_lua, -1, static_cast<lua_Integer>(row));
      readRow(o_lua, group.rows.emplace_back());
      lua_pop(o_lua, 1);
    }
    lua_pop(o_lua, 2);
  }
}

// field:showSuggestions(groups, options): whether the rows show.
int showSuggestions(lua_State* const o_lua) {
  needTask(o_lua, "field:showSuggestions");
  PluginContext::LogField& field = Sandbox::contextOf(o_lua).logField;
  // Not a local: an error of memory jumps over this frame.
  LogFieldBindings::dropRows(o_lua, field.draft);
  readGroups(o_lua, field.draft);
  if (!lua_isnoneornil(o_lua, 3)) {
    const Fields options(o_lua, 3, "field:showSuggestions: the options");
    options.allow({"note"});
    field.draft.note = options.string("note").value_or("");
  }
  const bool shows = isCurrent(o_lua);
  if (shows) {
    std::swap(field.rows, field.draft);
  }
  LogFieldBindings::dropRows(o_lua, field.draft);
  lua_pushboolean(o_lua, shows ? 1 : 0);
  return 1;
}

// field:holdApply()
int holdApply(lua_State* const o_lua) {
  PluginContext::LogField& field = Sandbox::contextOf(o_lua).logField;
  const Task* const task = schedulerOf(o_lua).running(o_lua);
  if (useOf(o_lua) != FIELD_USE_EDIT || task == nullptr ||
      field.editTask != task->id || task->hasWaited) {
    fail("field:holdApply works in onEdit only, before its first wait");
  }
  if (isCurrent(o_lua)) {
    field.isHeld = true;
  }
  return 0;
}

lua_Integer positionAt(lua_State* const o_lua, const int32_t i_index) {
  int isInteger = 0;
  const lua_Integer value = lua_tointegerx(o_lua, i_index, &isInteger);
  if (isInteger == 0) {
    fail("field:replace(from, to, text): from and to are positions");
  }
  return value;
}

// field:replace(from, to, text): whether the text was still the same.
int replace(lua_State* const o_lua) {
  needTask(o_lua, "field:replace");
  if (useOf(o_lua) != FIELD_USE_PICK) {
    fail("field:replace works in onPicked only");
  }
  const lua_Integer from = positionAt(o_lua, 2);
  const lua_Integer to = positionAt(o_lua, 3);
  const std::string_view text = stringAt(o_lua, 4, "field:replace: the text");
  PluginContext::LogField& field = Sandbox::contextOf(o_lua).logField;
  if (!isCurrent(o_lua) || !field.text) {
    lua_pushboolean(o_lua, 0);
    return 1;
  }
  const std::string& old = field.text->text;
  if (from < 1 || to < from - 1 || to > static_cast<lua_Integer>(old.size())) {
    fail(std::format("field:replace: {} to {} is not in the text", from, to));
  }
  const auto start = static_cast<size_t>(from - 1);
  LogFieldEdit edit{old, start + text.size()};
  edit.text.replace(start, static_cast<size_t>(to) - start, text);
  field.edit = std::move(edit);
  lua_pushboolean(o_lua, 1);
  return 1;
}

void setMethod(lua_State* const o_lua, const char* const i_name,
               const lua_CFunction i_function, const uint64_t i_revision,
               const FieldUse i_use) {
  lua_pushinteger(o_lua, static_cast<lua_Integer>(i_revision));
  lua_pushinteger(o_lua, i_use);
  lua_pushcclosure(o_lua, i_function, 2);
  lua_setfield(o_lua, -2, i_name);
}

// Pushes `field`. It holds no object of C++: an error of memory jumps over it.
void pushField(lua_State* const o_lua, const LogFieldText& i_now,
               const FieldUse i_use) {
  const uint64_t revision = Sandbox::contextOf(o_lua).logField.revision;
  const std::string_view text = i_now.text;
  const size_t cursor = std::min(i_now.cursor, text.size());
  const size_t before = cursor > 0U ? text.find_last_of(EDGES, cursor - 1U)
                                    : std::string_view::npos;
  const size_t from = before == std::string_view::npos ? 0U : before + 1U;
  const size_t to = std::min(text.find_first_of(EDGES, cursor), text.size());

  lua_createtable(o_lua, 0, 7);
  lua_pushstring(o_lua, QUICK_SLOT_NAMES.at(i_now.slot));
  lua_setfield(o_lua, -2, "name");
  lua_pushlstring(o_lua, text.data(), text.size());
  lua_setfield(o_lua, -2, "text");
  lua_pushinteger(o_lua, static_cast<lua_Integer>(cursor) + 1);
  lua_setfield(o_lua, -2, "cursor");
  lua_createtable(o_lua, 0, 3);
  lua_pushlstring(o_lua, text.data() + from, to - from);
  lua_setfield(o_lua, -2, "text");
  lua_pushinteger(o_lua, static_cast<lua_Integer>(from) + 1);
  lua_setfield(o_lua, -2, "from");
  lua_pushinteger(o_lua, static_cast<lua_Integer>(to));
  lua_setfield(o_lua, -2, "to");
  lua_setfield(o_lua, -2, "word");
  setMethod(o_lua, "showSuggestions", guarded<showSuggestions>, revision,
            i_use);
  setMethod(o_lua, "holdApply", guarded<holdApply>, revision, i_use);
  setMethod(o_lua, "replace", guarded<replace>, revision, i_use);
}

// The task of the function at the top of the stack, with a new field.
int createTask(lua_State* const o_lua, const FieldUse i_use) {
  const auto& text = Sandbox::contextOf(o_lua).logField.text;
  if (!text) {
    lua_pushnil(o_lua);
    return 1;
  }
  pushField(o_lua, *text, i_use);
  const std::optional<uint64_t> id =
      schedulerOf(o_lua).create(o_lua, 1, TASK_OWNER_PLUGIN);
  if (!id) {
    lua_pushnil(o_lua);
    return 1;
  }
  lua_pushinteger(o_lua, static_cast<lua_Integer>(*id));
  return 1;
}

// plugin.registerLogcatFieldListener{ fields, onEdit }
int registerListener(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  constexpr const char* NAME = "plugin.registerLogcatFieldListener";
  if (!context.loading) {
    fail(std::format("{} works while the plugin loads only", NAME));
  }
  if (context.registry.logFieldListener) {
    fail(std::format("{} works once", NAME));
  }
  const Fields fields(o_lua, 1, NAME);
  fields.allow({"fields", "onEdit"});
  LogFieldListener listener;
  if (fields.push("fields") != LUA_TTABLE || lua_rawlen(o_lua, -1) == 0U) {
    fail(std::format("{}: \"fields\" is a list, such as {{ \"pid\" }}", NAME));
  }
  const lua_Unsigned count = lua_rawlen(o_lua, -1);
  for (lua_Unsigned index = 1U; index <= count; ++index) {
    lua_rawgeti(o_lua, -1, static_cast<lua_Integer>(index));
    const std::string_view name = stringAt(o_lua, -1, "a name in \"fields\"");
    const auto found = std::ranges::find(QUICK_SLOT_NAMES, name);
    if (found == QUICK_SLOT_NAMES.end()) {
      fail(std::format("{}: there is no field \"{}\"", NAME, name));
    }
    listener.slots.at(static_cast<size_t>(found - QUICK_SLOT_NAMES.begin())) =
        true;
    lua_pop(o_lua, 1);
  }
  lua_pop(o_lua, 1);
  if (fields.push("onEdit") != LUA_TFUNCTION) {
    fail(std::format("{}: \"onEdit\" must be a function", NAME));
  }
  listener.onEdit = FunctionRef{luaL_ref(o_lua, LUA_REGISTRYINDEX)};
  context.registry.logFieldListener = listener;
  return 0;
}

}  // namespace

void LogFieldBindings::install(lua_State* const o_lua, const int32_t i_plugin) {
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_pushcfunction(o_lua, guarded<registerListener>);
  lua_setfield(o_lua, plugin, "registerLogcatFieldListener");
}

void LogFieldBindings::dropRows(lua_State* const o_lua, LogFieldRows& o_rows) {
  for (const LogFieldGroup& group : o_rows.groups) {
    for (const LogFieldRow& row : group.rows) {
      if (row.onPicked) {
        luaL_unref(o_lua, LUA_REGISTRYINDEX, row.onPicked->id);
      }
    }
  }
  o_rows = {};
}

int LogFieldBindings::createEdit(lua_State* const o_lua) {
  const auto& listener = Sandbox::contextOf(o_lua).registry.logFieldListener;
  if (!listener) {
    lua_pushnil(o_lua);
    return 1;
  }
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, listener->onEdit.id);
  return createTask(o_lua, FIELD_USE_EDIT);
}

int LogFieldBindings::createPick(lua_State* const o_lua) {
  const auto* const function =
      static_cast<const FunctionRef*>(lua_touserdata(o_lua, 1));
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, function->id);
  return createTask(o_lua, FIELD_USE_PICK);
}

}  // namespace iv::plugin
