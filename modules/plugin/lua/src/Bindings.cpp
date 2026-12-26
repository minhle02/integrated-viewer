#include "Bindings.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <initializer_list>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include "AssetBindings.h"
#include "BindingSupport.h"
#include "OptionBindings.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "ScriptError.h"
#include "StreamBindings.h"
#include "TaskScheduler.h"
#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/KeyNames.h"
#include "iv/plugin/core/Layout.h"
#include "iv/plugin/core/RotaryGeometry.h"
#include "iv/plugin/core/SliderGeometry.h"

namespace iv::plugin {
namespace {

constexpr const char* BOX_TYPE = "iv.plugin.Component";
constexpr const char* TASK_TYPE = "iv.plugin.Task";
// The time limits that a plugin may give to exec, in milliseconds.
constexpr int64_t LEAST_EXEC_TIME = 1;
constexpr int64_t MOST_EXEC_TIME = 10000;
// The most that a server of the key text takes in one message.
constexpr size_t TEXT_PIECE = 300U;
constexpr int64_t MOST_CELLS = 64;
constexpr float MIN_KNOB = 60.0F;
constexpr float MAX_KNOB = 400.0F;
constexpr float MAX_AREA = 1000.0F;

// A component that a script holds. The component is shared with the tree.
struct Box {
  std::shared_ptr<Component> component;
};

// A table argument, read by name. Every access is raw, so a table with a
// metatable cannot run a script in the middle of a binding.
class Fields {
 public:
  Fields(lua_State* const o_lua, const int32_t i_index, std::string i_what)
      : m_lua(o_lua),
        m_table(lua_absindex(o_lua, i_index)),
        m_what(std::move(i_what)) {
    if (lua_type(o_lua, m_table) != LUA_TTABLE) {
      fail(std::format("{} needs a table", m_what));
    }
  }

  // Refuses a field that is not in the list: a mistake in a name is found at
  // once.
  void allow(const std::initializer_list<std::string_view> i_names) const {
    lua_pushnil(m_lua);
    while (lua_next(m_lua, m_table) != 0) {
      if (lua_type(m_lua, -2) != LUA_TSTRING) {
        lua_pop(m_lua, 2);
        fail(std::format("{}: the names of fields are strings", m_what));
      }
      size_t size = 0U;
      const char* const key = lua_tolstring(m_lua, -2, &size);
      const std::string_view name(key, size);
      lua_pop(m_lua, 1);
      if (std::ranges::find(i_names, name) == i_names.end()) {
        const std::string text(name);
        lua_pop(m_lua, 1);
        fail(std::format("{}: unknown field \"{}\"", m_what, text));
      }
    }
  }

  // Pushes the field and gives its type: LUA_TNIL if it is not there.
  int32_t push(const char* const i_name) const {
    lua_pushstring(m_lua, i_name);
    return lua_rawget(m_lua, m_table);
  }

  bool has(const char* const i_name) const {
    const bool found = push(i_name) != LUA_TNIL;
    lua_pop(m_lua, 1);
    return found;
  }

  std::optional<std::string_view> string(const char* const i_name) const {
    const int32_t type = push(i_name);
    if (type == LUA_TNIL) {
      lua_pop(m_lua, 1);
      return std::nullopt;
    }
    if (type != LUA_TSTRING) {
      lua_pop(m_lua, 1);
      fail(std::format("{}: \"{}\" must be a string", m_what, i_name));
    }
    size_t size = 0U;
    const char* const text = lua_tolstring(m_lua, -1, &size);
    lua_pop(m_lua, 1);  // the table keeps the string
    return std::string_view(text, size);
  }

  std::optional<double> number(const char* const i_name) const {
    const int32_t type = push(i_name);
    if (type == LUA_TNIL) {
      lua_pop(m_lua, 1);
      return std::nullopt;
    }
    if (type != LUA_TNUMBER) {
      lua_pop(m_lua, 1);
      fail(std::format("{}: \"{}\" must be a number", m_what, i_name));
    }
    const double value = lua_tonumber(m_lua, -1);
    lua_pop(m_lua, 1);
    return value;
  }

  std::optional<int64_t> integer(const char* const i_name) const {
    const std::optional<double> value = number(i_name);
    if (!value) {
      return std::nullopt;
    }
    if (std::floor(*value) != *value || std::abs(*value) > 1e9) {
      fail(std::format("{}: \"{}\" must be a whole number", m_what, i_name));
    }
    return static_cast<int64_t>(*value);
  }

  const std::string& what() const { return m_what; }
  int32_t index() const { return m_table; }
  lua_State* lua() const { return m_lua; }

 private:
  lua_State* m_lua;
  int32_t m_table;
  std::string m_what;
};

uint32_t keyCodeAt(lua_State* const o_lua, const int32_t i_index,
                   const std::string& i_what) {
  if (lua_type(o_lua, i_index) == LUA_TSTRING) {
    size_t size = 0U;
    const char* const text = lua_tolstring(o_lua, i_index, &size);
    const std::string_view name(text, size);
    if (const auto code = KeyNames::codeOf(name)) {
      return *code;
    }
    fail(std::format("{}: unknown key \"{}\"", i_what, name));
  }
  if (lua_type(o_lua, i_index) == LUA_TNUMBER) {
    const double value = lua_tonumber(o_lua, i_index);
    if (std::floor(value) == value && value >= 0.0 && value <= 100000.0) {
      return static_cast<uint32_t>(value);
    }
  }
  fail(std::format("{}: a key is a name such as \"VOLUME_UP\", or a number",
                   i_what));
}

// The function at the index, kept in the registry.
FunctionRef refOf(lua_State* const o_lua, const int32_t i_index) {
  lua_pushvalue(o_lua, i_index);
  return FunctionRef{luaL_ref(o_lua, LUA_REGISTRYINDEX)};
}

// A function that a script gave for a field.
FunctionRef functionAt(lua_State* const o_lua, const int32_t i_index,
                       const std::string& i_what) {
  if (lua_type(o_lua, i_index) != LUA_TFUNCTION) {
    fail(std::format("{} must be a function", i_what));
  }
  return refOf(o_lua, i_index);
}

// The function of a field, if the field is there.
std::optional<FunctionRef> optionalFunction(const Fields& i_fields,
                                            const char* const i_name) {
  if (i_fields.push(i_name) == LUA_TNIL) {
    lua_pop(i_fields.lua(), 1);
    return std::nullopt;
  }
  const FunctionRef function = functionAt(
      i_fields.lua(), -1, std::format("{}: {}", i_fields.what(), i_name));
  lua_pop(i_fields.lua(), 1);
  return function;
}

bool isPressedForm(const Fields& i_fields) {
  return i_fields.has("onPressed") || i_fields.has("onReleased");
}

// An action: a function, or a table with `key` or `shell`. A part that is held
// (i_held) takes `onPressed` and `onReleased` as well.
Action actionAt(lua_State* const o_lua, const int32_t i_index,
                const std::string& i_what, const bool i_held = false) {
  const int32_t index = lua_absindex(o_lua, i_index);
  if (lua_type(o_lua, index) == LUA_TFUNCTION) {
    return refOf(o_lua, index);
  }
  if (lua_type(o_lua, index) != LUA_TTABLE) {
    if (i_held) {
      fail(std::format(
          "{} must be a function, {{ key = ... }}, {{ shell = ... }} or "
          "{{ onPressed = ..., onReleased = ... }}",
          i_what));
    }
    fail(std::format(
        "{} must be a function, {{ key = ... }} or {{ shell = ... }}", i_what));
  }
  const Fields fields(o_lua, index, i_what);
  if (i_held && isPressedForm(fields)) {
    fields.allow({"onPressed", "onReleased"});
    PressedForm form;
    form.pressed = optionalFunction(fields, "onPressed");
    form.released = optionalFunction(fields, "onReleased");
    return form;
  }
  fields.allow({"key", "shell"});
  const bool hasKey = fields.has("key");
  const bool hasShell = fields.has("shell");
  if (hasKey == hasShell) {
    fail(std::format("{} needs one of key and shell", i_what));
  }
  if (hasKey) {
    fields.push("key");
    const uint32_t code = keyCodeAt(o_lua, -1, i_what);
    lua_pop(o_lua, 1);
    return KeyForm{code};
  }
  const auto command = fields.string("shell");
  if (!command || command->empty()) {
    fail(std::format("{}: shell needs a command", i_what));
  }
  return ShellForm{std::string(*command)};
}

// The action of a field, if the field is there.
std::optional<Action> optionalAction(const Fields& i_fields,
                                     const char* const i_name,
                                     const bool i_held = false) {
  if (i_fields.push(i_name) == LUA_TNIL) {
    lua_pop(i_fields.lua(), 1);
    return std::nullopt;
  }
  Action action =
      actionAt(i_fields.lua(), -1,
               std::format("{}: {}", i_fields.what(), i_name), i_held);
  lua_pop(i_fields.lua(), 1);
  return action;
}

// A table that is one action for all, and not one for each name.
bool isShortForm(const Fields& i_fields, const bool i_held = false) {
  return i_fields.has("key") || i_fields.has("shell") ||
         (i_held && isPressedForm(i_fields));
}

void pushBox(lua_State* const o_lua, std::shared_ptr<Component> i_component) {
  void* const memory = lua_newuserdatauv(o_lua, sizeof(Box), 0);
  auto* const box = new (memory) Box{};
  luaL_setmetatable(o_lua, BOX_TYPE);
  box->component = std::move(i_component);
}

Box& boxAt(lua_State* const o_lua, const int32_t i_index,
           const std::string& i_what) {
  auto* const box = static_cast<Box*>(luaL_testudata(o_lua, i_index, BOX_TYPE));
  if (box == nullptr || !box->component) {
    fail(std::format("{} needs a component", i_what));
  }
  return *box;
}

int collectBox(lua_State* const o_lua) {
  static_cast<Box*>(lua_touserdata(o_lua, 1))->~Box();
  return 0;
}

// ---- Components

int newIconButton(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "IconButton");
  fields.allow({"icon", "text", "key", "shell", "onPressed", "onReleased"});
  IconButton button;
  const auto icon = fields.string("icon");
  if (!icon) {
    fail("IconButton: icon is missing");
  }
  const auto glyph = IconNames::glyphOf(*icon);
  if (!glyph) {
    fail(std::format("unknown icon \"{}\"", *icon));
  }
  button.icon = *glyph;
  button.text = std::string(fields.string("text").value_or(""));

  const int32_t forms = static_cast<int32_t>(fields.has("key")) +
                        static_cast<int32_t>(fields.has("shell")) +
                        static_cast<int32_t>(fields.has("onPressed"));
  if (forms > 1) {
    fail("IconButton: use one of key, shell and onPressed");
  }
  if (fields.has("key")) {
    fields.push("key");
    button.press = KeyForm{keyCodeAt(o_lua, -1, "IconButton: key")};
    lua_pop(o_lua, 1);
  } else if (fields.has("shell")) {
    const auto command = fields.string("shell");
    if (!command || command->empty()) {
      fail("IconButton: shell needs a command");
    }
    button.press = ShellForm{std::string(*command)};
  } else if (const auto pressed = optionalFunction(fields, "onPressed")) {
    button.press = *pressed;
  }
  if (const auto released = optionalFunction(fields, "onReleased")) {
    button.release = *released;
  }
  auto component = std::make_shared<Component>();
  component->node = std::move(button);
  pushBox(o_lua, std::move(component));
  return 1;
}

// `rotate` and `nudge` take a function, a short form, or a table of actions.
void readRotate(const Fields& i_fields, RotaryActions& o_actions) {
  lua_State* const lua = i_fields.lua();
  if (i_fields.push("rotate") == LUA_TNIL) {
    lua_pop(lua, 1);
    return;
  }
  const int32_t index = lua_absindex(lua, -1);
  bool perDirection = false;
  if (lua_type(lua, index) == LUA_TTABLE) {
    const Fields rotate(lua, index, "RotaryControl: rotate");
    perDirection = !isShortForm(rotate);
    if (perDirection) {
      rotate.allow({"cw", "ccw"});
      if (auto cw = optionalAction(rotate, "cw")) {
        o_actions.clockwise = std::move(*cw);
      }
      if (auto ccw = optionalAction(rotate, "ccw")) {
        o_actions.counterClockwise = std::move(*ccw);
      }
    }
  }
  if (!perDirection) {
    o_actions.clockwise = actionAt(lua, index, "RotaryControl: rotate");
    o_actions.counterClockwise = o_actions.clockwise;
    // A function is shared: one reference, two uses.
  }
  lua_pop(lua, 1);
}

void readNudge(const Fields& i_fields, RotaryActions& o_actions) {
  lua_State* const lua = i_fields.lua();
  if (i_fields.push("nudge") == LUA_TNIL) {
    lua_pop(lua, 1);
    return;
  }
  const int32_t index = lua_absindex(lua, -1);
  bool perDirection = false;
  if (lua_type(lua, index) == LUA_TTABLE) {
    const Fields nudge(lua, index, "RotaryControl: nudge");
    perDirection = !isShortForm(nudge, true);
    if (perDirection) {
      nudge.allow({"up", "up-right", "right", "down-right", "down", "down-left",
                   "left", "up-left"});
      for (uint8_t each = 0U; each < DIRECTION_MAX; ++each) {
        const auto direction = static_cast<Direction>(each);
        if (auto action = optionalAction(
                nudge, RotaryGeometry::nameOf(direction), true)) {
          o_actions.nudge.at(each) = std::move(*action);
        }
      }
    }
  }
  if (!perDirection) {
    o_actions.nudgeAll = actionAt(lua, index, "RotaryControl: nudge", true);
  }
  lua_pop(lua, 1);
}

int newRotaryControl(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "RotaryControl");
  fields.allow({"nudges", "center", "rotate", "nudge", "size"});
  RotaryControl knob;
  if (const auto nudges = fields.integer("nudges")) {
    if (*nudges != 4 && *nudges != 8) {
      fail("RotaryControl: nudges is 4 or 8");
    }
    knob.nudges = static_cast<uint32_t>(*nudges);
  }
  if (const auto size = fields.number("size")) {
    if (!(*size >= MIN_KNOB && *size <= MAX_KNOB)) {
      fail(std::format("RotaryControl: size is from {} to {}", MIN_KNOB,
                       MAX_KNOB));
    }
    knob.size = static_cast<float>(*size);
  }
  if (auto center = optionalAction(fields, "center", true)) {
    knob.actions.center = std::move(*center);
  }
  readRotate(fields, knob.actions);
  readNudge(fields, knob.actions);
  auto component = std::make_shared<Component>();
  component->node = std::move(knob);
  pushBox(o_lua, std::move(component));
  return 1;
}

int newGridLayout(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "GridLayout");
  fields.allow({"rows", "cols", "title"});
  const auto rows = fields.integer("rows");
  const auto cols = fields.integer("cols");
  if (!rows || !cols || *rows < 1 || *cols < 1 || *rows > MOST_CELLS ||
      *cols > MOST_CELLS) {
    fail(std::format("GridLayout: rows and cols are numbers from 1 to {}",
                     MOST_CELLS));
  }
  GridLayout grid;
  grid.rows = static_cast<uint32_t>(*rows);
  grid.cols = static_cast<uint32_t>(*cols);
  grid.title = std::string(fields.string("title").value_or(""));
  grid.cells.resize(static_cast<size_t>(grid.rows) * grid.cols);
  auto component = std::make_shared<Component>();
  component->node = std::move(grid);
  pushBox(o_lua, std::move(component));
  return 1;
}

// grid:at(row, col, component)
int gridAt(lua_State* const o_lua) {
  const Box& gridBox = boxAt(o_lua, 1, "at");
  auto* const grid = std::get_if<GridLayout>(&gridBox.component->node);
  if (grid == nullptr) {
    fail("at works on a GridLayout");
  }
  if (lua_type(o_lua, 2) != LUA_TNUMBER || lua_type(o_lua, 3) != LUA_TNUMBER) {
    fail("at needs a row and a column, from 1");
  }
  const double row = lua_tonumber(o_lua, 2);
  const double col = lua_tonumber(o_lua, 3);
  if (std::floor(row) != row || std::floor(col) != col || row < 1.0 ||
      col < 1.0 || row > grid->rows || col > grid->cols) {
    fail(
        std::format("at: the cell ({}, {}) is not in a grid of {} rows and {} "
                    "columns",
                    row, col, grid->rows, grid->cols));
  }
  const Box& cell = boxAt(o_lua, 4, "at");
  if (cell.component->placed) {
    fail("this component is in a place already");
  }
  if (Layout::contains(*cell.component, *gridBox.component)) {
    fail("a grid cannot hold itself");
  }
  std::shared_ptr<Component>& slot =
      grid->cells.at((static_cast<size_t>(row) - 1U) * grid->cols +
                     static_cast<size_t>(col) - 1U);
  if (slot) {
    slot->placed = false;
  }
  slot = cell.component;
  slot->placed = true;
  return 0;
}

void pushSliderValue(lua_State* const o_lua, const Slider& i_slider,
                     const double i_value) {
  if (i_slider.whole) {
    lua_pushinteger(o_lua, static_cast<lua_Integer>(std::llround(i_value)));
  } else {
    lua_pushnumber(o_lua, i_value);
  }
}

// ui.Slider{ min, max, step, value, onChanged }
int newSlider(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Slider");
  fields.allow({"min", "max", "step", "value", "onChanged"});
  const auto min = fields.number("min");
  const auto max = fields.number("max");
  const auto step = fields.number("step");
  if (!min || !max || !step) {
    fail("Slider needs min, max and step");
  }
  if (const auto wrong = SliderGeometry::check(*min, *max, *step)) {
    fail(std::format("Slider: {}", *wrong));
  }
  Slider slider = SliderGeometry::make(*min, *max, *step);
  if (const auto value = fields.number("value")) {
    slider.value = SliderGeometry::snap(slider, *value);
  }
  slider.onChanged = optionalFunction(fields, "onChanged");
  auto component = std::make_shared<Component>();
  component->node = slider;
  pushBox(o_lua, std::move(component));
  return 1;
}

// The slider of the first argument of a method.
Slider& sliderAt(lua_State* const o_lua, const char* const i_method) {
  const Box& box = boxAt(o_lua, 1, i_method);
  auto* const slider = std::get_if<Slider>(&box.component->node);
  if (slider == nullptr) {
    fail(std::format("{} works on a Slider", i_method));
  }
  return *slider;
}

// slider:setValue(value): the value is kept from min to max, and made to fit a
// step. Gives the value that it kept. It does not call onChanged: only the
// user's changes do.
int sliderSetValue(lua_State* const o_lua) {
  Slider& slider = sliderAt(o_lua, "setValue");
  if (lua_type(o_lua, 2) != LUA_TNUMBER) {
    fail("setValue: the value must be a number");
  }
  const double raw = lua_tonumber(o_lua, 2);
  if (!std::isfinite(raw)) {
    fail("setValue: the value must be a finite number");
  }
  slider.value = SliderGeometry::snap(slider, raw);
  pushSliderValue(o_lua, slider, slider.value);
  return 1;
}

// slider:getValue(): an integer if min, max and step are whole numbers.
int sliderGetValue(lua_State* const o_lua) {
  const Slider& slider = sliderAt(o_lua, "getValue");
  pushSliderValue(o_lua, slider, slider.value);
  return 1;
}

int newCustom(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Custom");
  fields.allow({"width", "height", "draw", "release_all"});
  Custom custom;
  const auto width = fields.number("width");
  const auto height = fields.number("height");
  if (!width || !height || !(*width > 0.0 && *width <= MAX_AREA) ||
      !(*height > 0.0 && *height <= MAX_AREA)) {
    fail(
        std::format("Custom: width and height are numbers up to {}", MAX_AREA));
  }
  custom.width = static_cast<float>(*width);
  custom.height = static_cast<float>(*height);
  if (fields.push("draw") != LUA_TFUNCTION) {
    lua_pop(o_lua, 1);
    fail("Custom: draw must be a function");
  }
  custom.draw = refOf(o_lua, -1);
  lua_pop(o_lua, 1);
  if (const int32_t type = fields.push("release_all"); type != LUA_TNIL) {
    if (type != LUA_TFUNCTION) {
      lua_pop(o_lua, 1);
      fail("Custom: release_all must be a function");
    }
    custom.releaseAll = refOf(o_lua, -1);
  }
  lua_pop(o_lua, 1);
  auto component = std::make_shared<Component>();
  component->node = custom;
  pushBox(o_lua, std::move(component));
  return 1;
}

// ---- The card of a mirror

constexpr const char* CARD_TYPE = "iv.plugin.Card";

// A card that a build function holds: the column of its components.
struct CardHandle {
  std::shared_ptr<Component> root;
};

CardHandle& cardAt(lua_State* const o_lua, const char* const i_method) {
  auto* const card =
      static_cast<CardHandle*>(luaL_testudata(o_lua, 1, CARD_TYPE));
  if (card == nullptr || !card->root) {
    fail(std::format("{} works on the card that build gets", i_method));
  }
  return *card;
}

int collectCard(lua_State* const o_lua) {
  static_cast<CardHandle*>(lua_touserdata(o_lua, 1))->~CardHandle();
  return 0;
}

// The components of a card, in order. The column has one empty cell when
// there is none.
std::vector<std::shared_ptr<Component>> childrenOf(const Component& i_root) {
  std::vector<std::shared_ptr<Component>> children;
  for (const auto& cell : std::get<GridLayout>(i_root.node).cells) {
    if (cell) {
      children.push_back(cell);
    }
  }
  return children;
}

void setChildren(Component& o_root,
                 std::vector<std::shared_ptr<Component>> i_children) {
  auto& column = std::get<GridLayout>(o_root.node);
  column.rows = static_cast<uint32_t>(std::max<size_t>(i_children.size(), 1U));
  column.cols = 1U;
  column.cells = std::move(i_children);
  column.cells.resize(column.rows);
}

// A component that a card may take: in no place yet, and not too wide.
std::shared_ptr<Component> newChildAt(lua_State* const o_lua,
                                      const int32_t i_index,
                                      const char* const i_method) {
  const Box& box = boxAt(o_lua, i_index, i_method);
  if (box.component->placed) {
    fail("this component is in a place already");
  }
  const float narrowest =
      Layout::narrowestButton(*box.component, FIRST_CARD_WIDTH);
  if (narrowest < ICON_BUTTON_MIN_WIDTH) {
    fail(
        std::format("an icon button is {:.0f} wide in a new card: the least "
                    "is {:.0f}. Use fewer columns",
                    narrowest, ICON_BUTTON_MIN_WIDTH));
  }
  return box.component;
}

// card:add(component): at the end.
int cardAdd(lua_State* const o_lua) {
  const CardHandle& card = cardAt(o_lua, "card:add");
  std::shared_ptr<Component> child = newChildAt(o_lua, 2, "card:add");
  std::vector<std::shared_ptr<Component>> children = childrenOf(*card.root);
  child->placed = true;
  children.push_back(std::move(child));
  setChildren(*card.root, std::move(children));
  return 0;
}

// card:insert(index, component): at index, from 1.
int cardInsert(lua_State* const o_lua) {
  const CardHandle& card = cardAt(o_lua, "card:insert");
  std::vector<std::shared_ptr<Component>> children = childrenOf(*card.root);
  const double index =
      lua_type(o_lua, 2) == LUA_TNUMBER ? lua_tonumber(o_lua, 2) : 0.0;
  if (std::floor(index) != index || index < 1.0 ||
      index > static_cast<double>(children.size() + 1U)) {
    fail(std::format("card:insert: the index is from 1 to {}",
                     children.size() + 1U));
  }
  std::shared_ptr<Component> child = newChildAt(o_lua, 3, "card:insert");
  child->placed = true;
  children.insert(children.begin() + static_cast<ptrdiff_t>(index) - 1,
                  std::move(child));
  setChildren(*card.root, std::move(children));
  return 0;
}

// card:remove(component): it may be placed again.
int cardRemove(lua_State* const o_lua) {
  const CardHandle& card = cardAt(o_lua, "card:remove");
  const Box& box = boxAt(o_lua, 2, "card:remove");
  std::vector<std::shared_ptr<Component>> children = childrenOf(*card.root);
  const auto found = std::ranges::find(children, box.component);
  if (found == children.end()) {
    fail("card:remove: the component is not in the card");
  }
  (*found)->placed = false;
  children.erase(found);
  setChildren(*card.root, std::move(children));
  return 0;
}

int cardClear(lua_State* const o_lua) {
  const CardHandle& card = cardAt(o_lua, "card:clear");
  for (const auto& child : childrenOf(*card.root)) {
    child->placed = false;
  }
  setChildren(*card.root, {});
  return 0;
}

// ---- plugin

// plugin.registerMirrorPluginCard{ build = function(card, scrcpyChannel) }
int registerMirrorPluginCard(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail("plugin.registerMirrorPluginCard works while the plugin loads only");
  }
  const Fields fields(o_lua, 1, "registerMirrorPluginCard");
  fields.allow({"build"});
  if (context.cardBuildRef != PluginContext::NO_REF) {
    fail("a plugin has at most one card");
  }
  if (fields.push("build") != LUA_TFUNCTION) {
    lua_pop(o_lua, 1);
    fail("registerMirrorPluginCard: build must be a function");
  }
  context.cardBuildRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  return 0;
}

// ---- system

const char* platformName() {
#if defined(__EMSCRIPTEN__)
  return "web";
#elif defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "linux";
#endif
}

// ---- scrcpyChannel

// The mirror of a function of a scrcpyChannel table: its first upvalue.
MirrorSlot slotOf(lua_State* const o_lua) {
  return static_cast<MirrorSlot>(lua_tointeger(o_lua, lua_upvalueindex(1)));
}

// scrcpyChannel.ready(): the mirror runs.
int scrcpyReady(lua_State* const o_lua) {
  const ScrcpyChannel* const channel = scrcpyOf(o_lua, slotOf(o_lua));
  lua_pushboolean(o_lua, channel != nullptr && channel->ready() ? 1 : 0);
  return 1;
}

// scrcpyChannel.key(code, action)
int scrcpyKey(lua_State* const o_lua) {
  const MirrorSlot slot = slotOf(o_lua);
  const uint32_t code = keyCodeAt(o_lua, 1, "scrcpyChannel.key");
  std::string_view action = "press";
  if (!lua_isnoneornil(o_lua, 2)) {
    action = stringAt(o_lua, 2, "scrcpyChannel.key: the action");
  }
  if (action != "down" && action != "up" && action != "press") {
    fail(
        std::format("scrcpyChannel.key: the action is \"down\", \"up\" or "
                    "\"press\", not \"{}\"",
                    action));
  }
  ScrcpyChannel* const channel = scrcpyOf(o_lua, slot);
  if (channel == nullptr || !channel->ready()) {
    return 0;  // no mirror runs: dropped
  }
  std::set<uint32_t>& down = Sandbox::contextOf(o_lua).held.at(slot).keysDown;
  if (action == "down") {
    down.insert(code);
    channel->key(KEY_ACTION_DOWN, code);
  } else if (action == "up") {
    down.erase(code);
    channel->key(KEY_ACTION_UP, code);
  } else {
    channel->key(KEY_ACTION_DOWN, code);
    channel->key(KEY_ACTION_UP, code);
  }
  return 0;
}

float pixelAt(lua_State* const o_lua, const int32_t i_index,
              const char* const i_what) {
  const double value = lua_type(o_lua, i_index) == LUA_TNUMBER
                           ? lua_tonumber(o_lua, i_index)
                           : std::nan("");
  if (!std::isfinite(value)) {
    fail(
        std::format("scrcpyChannel.touch: {} must be a number of display "
                    "pixels",
                    i_what));
  }
  return static_cast<float>(value);
}

// scrcpyChannel.touch(action, x, y, finger): x and y in display pixels.
int scrcpyTouch(lua_State* const o_lua) {
  const MirrorSlot slot = slotOf(o_lua);
  const std::string_view name =
      stringAt(o_lua, 1, "scrcpyChannel.touch: the action");
  TouchAction action = TOUCH_ACTION_DOWN;
  if (name == "move") {
    action = TOUCH_ACTION_MOVE;
  } else if (name == "up") {
    action = TOUCH_ACTION_UP;
  } else if (name != "down") {
    fail(
        std::format("scrcpyChannel.touch: the action is \"down\", \"move\" or "
                    "\"up\", not \"{}\"",
                    name));
  }
  const float x = pixelAt(o_lua, 2, "x");
  const float y = pixelAt(o_lua, 3, "y");
  uint32_t finger = 0U;
  if (!lua_isnoneornil(o_lua, 4)) {
    const double value =
        lua_type(o_lua, 4) == LUA_TNUMBER ? lua_tonumber(o_lua, 4) : -1.0;
    if (!(std::floor(value) == value && value >= 0.0 &&
          value < static_cast<double>(FINGER_COUNT))) {
      fail("scrcpyChannel.touch: the finger is a number from 0 to 9");
    }
    finger = static_cast<uint32_t>(value);
  }
  ScrcpyChannel* const channel = scrcpyOf(o_lua, slot);
  if (channel == nullptr || !channel->ready()) {
    return 0;  // no mirror runs: dropped
  }
  PluginContext& context = Sandbox::contextOf(o_lua);
  auto& fingers = context.held.at(slot).fingersDown;
  if (action == TOUCH_ACTION_UP) {
    fingers.erase(finger);
  } else if (action == TOUCH_ACTION_DOWN || fingers.contains(finger)) {
    fingers[finger] = {x, y};
  }
  channel->touch(action, x, y, uint64_t{context.index} * FINGER_COUNT + finger);
  return 0;
}

// scrcpyChannel.text(s): in pieces that the server takes, cut between
// characters.
int scrcpyText(lua_State* const o_lua) {
  const MirrorSlot slot = slotOf(o_lua);
  std::string_view text = stringAt(o_lua, 1, "scrcpyChannel.text: the text");
  ScrcpyChannel* const channel = scrcpyOf(o_lua, slot);
  while (!text.empty()) {
    size_t length = std::min(text.size(), TEXT_PIECE);
    // A byte that starts with 10 continues a character.
    while (length < text.size() && length > 0U &&
           (static_cast<uint8_t>(text[length]) & 0xC0U) == 0x80U) {
      --length;
    }
    if (length == 0U) {
      fail("scrcpyChannel.text: the text is not UTF-8");
    }
    if (channel != nullptr && channel->ready()) {
      channel->text(std::string(text.substr(0U, length)));
    }
    text.remove_prefix(length);
  }
  return 0;
}

// ---- adbDeviceChannel

// adbDeviceChannel.ready(): a device is chosen.
int adbReady(lua_State* const o_lua) {
  const AdbDeviceChannel* const channel = adbOf(o_lua);
  lua_pushboolean(o_lua, channel != nullptr && channel->ready() ? 1 : 0);
  return 1;
}

// adbDeviceChannel.shell(command)
int adbShell(lua_State* const o_lua) {
  const std::string_view command =
      stringAt(o_lua, 1, "adbDeviceChannel.shell: the command");
  if (command.empty()) {
    fail("adbDeviceChannel.shell: the command is empty");
  }
  AdbDeviceChannel* const channel = adbOf(o_lua);
  if (channel != nullptr && channel->ready()) {
    channel->shell(std::string(command));
  }
  return 0;
}

// ---- Tasks

struct TaskHandle {
  uint64_t id = 0U;
};

// What a wait gave, pushed when the task runs again.
int wakeValues(lua_State* const o_lua) {
  Task* const task = schedulerOf(o_lua).running(o_lua);
  if (task == nullptr) {
    return 0;
  }
  return schedulerOf(o_lua).pushWake(o_lua, *task);
}

// The continuation of each call that waits. A call that waits sets the wait
// of its task in a block, so that nothing that it holds is alive at the yield,
// then returns lua_yieldk with this.
int afterWait(lua_State* const o_lua, const int /*i_status*/,
              const lua_KContext /*i_context*/) {
  return guarded<wakeValues>(o_lua);
}

uint64_t handleAt(lua_State* const o_lua, const int32_t i_index) {
  const auto* const handle =
      static_cast<TaskHandle*>(luaL_testudata(o_lua, i_index, TASK_TYPE));
  if (handle == nullptr) {
    fail("this works on a task that task.spawn gave");
  }
  return handle->id;
}

// task.spawn(f, ...): a task, or nil and "busy".
int taskSpawn(lua_State* const o_lua) {
  if (lua_type(o_lua, 1) != LUA_TFUNCTION) {
    fail("task.spawn needs a function");
  }
  const int32_t args = lua_gettop(o_lua) - 1;
  // The new task belongs to the owner of the code that made it.
  const Task* const parent = schedulerOf(o_lua).running(o_lua);
  const uint8_t owner =
      parent != nullptr ? parent->owner : Sandbox::contextOf(o_lua).callOwner;
  const std::optional<uint64_t> id =
      schedulerOf(o_lua).create(o_lua, args, owner);
  if (!id) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "busy");
    return 2;
  }
  void* const memory = lua_newuserdatauv(o_lua, sizeof(TaskHandle), 0);
  new (memory) TaskHandle{*id};
  luaL_setmetatable(o_lua, TASK_TYPE);
  schedulerOf(o_lua).markHandled(*id);
  return 1;
}

// task.sleep(ms)
int taskSleep(lua_State* const o_lua) {
  {
    Task& task = runningTask(o_lua, "task.sleep");
    const double milliseconds =
        lua_type(o_lua, 1) == LUA_TNUMBER ? lua_tonumber(o_lua, 1) : -1.0;
    if (!(milliseconds >= 0.0 && milliseconds <= 1e9)) {
      fail("task.sleep: the time is a number of milliseconds, 0 or more");
    }
    const auto time = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::duration<double, std::milli>(milliseconds));
    task.wait = SleepWait{Sandbox::contextOf(o_lua).clock() + time};
  }
  return lua_yieldk(o_lua, 0, 0, afterWait);
}

// task.now(): milliseconds from a fixed point. It only goes up.
int taskNow(lua_State* const o_lua) {
  const auto since = Sandbox::contextOf(o_lua).clock().time_since_epoch();
  lua_pushinteger(
      o_lua, static_cast<lua_Integer>(
                 std::chrono::duration_cast<std::chrono::milliseconds>(since)
                     .count()));
  return 1;
}

// t:await(): what the task's function returned, or nil and "cancelled".
int taskAwait(lua_State* const o_lua) {
  {
    const uint64_t id = handleAt(o_lua, 1);
    Task& self = runningTask(o_lua, "t:await");
    if (self.id == id) {
      fail("a task cannot await itself");
    }
    TaskScheduler& scheduler = schedulerOf(o_lua);
    const Task* const target = scheduler.find(id);
    if (target == nullptr || target->state == TASK_STATE_ENDED) {
      if (target == nullptr) {
        lua_pushnil(o_lua);
        lua_pushliteral(o_lua, "cancelled");
        return 2;
      }
      return scheduler.pushResults(o_lua, *target);
    }
    self.wait = JoinWait{id};
  }
  return lua_yieldk(o_lua, 0, 0, afterWait);
}

// t:cancel()
int taskCancel(lua_State* const o_lua) {
  const uint64_t id = handleAt(o_lua, 1);
  TaskScheduler& scheduler = schedulerOf(o_lua);
  const Task* const self = scheduler.running(o_lua);
  if (self != nullptr && self->id == id) {
    fail("a task cannot cancel itself");
  }
  if (auto error = scheduler.cancel(id, o_lua)) {
    fail(std::move(*error));
  }
  return 0;
}

// t:done()
int taskDone(lua_State* const o_lua) {
  const Task* const task = schedulerOf(o_lua).find(handleAt(o_lua, 1));
  lua_pushboolean(o_lua,
                  task == nullptr || task->state == TASK_STATE_ENDED ? 1 : 0);
  return 1;
}

int collectTask(lua_State* const o_lua) {
  const auto* const handle = static_cast<TaskHandle*>(lua_touserdata(o_lua, 1));
  if (const PluginContext& context = Sandbox::contextOf(o_lua);
      context.scheduler != nullptr) {
    context.scheduler->dropHandle(handle->id);
  }
  return 0;
}

// adbDeviceChannel.exec(command, options): the task waits for the output, or
// nil and the reason.
int adbExec(lua_State* const o_lua) {
  {
    const std::string_view command =
        stringAt(o_lua, 1, "adbDeviceChannel.exec: the command");
    if (command.empty()) {
      fail("adbDeviceChannel.exec: the command is empty");
    }
    if (lua_type(o_lua, 2) == LUA_TFUNCTION) {
      fail("adbDeviceChannel.exec takes no callback: call it in a task");
    }
    std::chrono::milliseconds time = AdbDeviceChannel::EXEC_TIME;
    if (!lua_isnoneornil(o_lua, 2)) {
      const Fields fields(o_lua, 2, "adbDeviceChannel.exec: the options");
      fields.allow({"timeout"});
      if (const auto timeout = fields.integer("timeout")) {
        if (*timeout < LEAST_EXEC_TIME || *timeout > MOST_EXEC_TIME) {
          fail(std::format("adbDeviceChannel.exec: timeout is from {} to {} ms",
                           LEAST_EXEC_TIME, MOST_EXEC_TIME));
        }
        time = std::chrono::milliseconds{*timeout};
      }
    }
    Task& task = runningTask(o_lua, "adbDeviceChannel.exec");
    AdbDeviceChannel* const channel = adbOf(o_lua);
    if (channel == nullptr || !channel->ready()) {
      lua_pushnil(o_lua);
      lua_pushliteral(o_lua, "no device");
      return 2;
    }
    if (schedulerOf(o_lua).execWaits() >= PluginContext::MOST_EXECS) {
      lua_pushnil(o_lua);
      lua_pushliteral(o_lua, "busy");
      return 2;
    }
    task.wait = ExecWait{channel->exec(std::string(command), time)};
  }
  return lua_yieldk(o_lua, 0, 0, afterWait);
}

// ---- Drawing

CustomCanvas& canvasOf(lua_State* const o_lua) {
  CustomCanvas* const canvas = Sandbox::contextOf(o_lua).canvas;
  if (canvas == nullptr) {
    fail("drawing works inside the draw function of a Custom area only");
  }
  return *canvas;
}

float numberAt(lua_State* const o_lua, const int32_t i_index,
               const char* const i_what) {
  if (lua_type(o_lua, i_index) != LUA_TNUMBER) {
    fail(std::format("{} must be a number", i_what));
  }
  const double value = lua_tonumber(o_lua, i_index);
  if (!std::isfinite(value)) {
    fail(std::format("{} must be a finite number", i_what));
  }
  return static_cast<float>(value);
}

std::optional<PaintColor> colorOf(const Fields& i_fields,
                                  const char* const i_name) {
  const auto name = i_fields.string(i_name);
  if (!name) {
    return std::nullopt;
  }
  const auto color = PaintColors::named(*name);
  if (!color) {
    fail(std::format("style: unknown color \"{}\"", *name));
  }
  return color;
}

// The fields of a style that Custom and the overlay share.
DrawStyle styleOf(const Fields& i_fields) {
  DrawStyle style;
  style.fill = colorOf(i_fields, "fill");
  style.stroke = colorOf(i_fields, "stroke");
  if (const auto width = i_fields.number("width")) {
    style.width = static_cast<float>(*width);
  }
  if (const auto radius = i_fields.number("radius")) {
    style.radius = static_cast<float>(*radius);
  }
  if (const auto size = i_fields.string("size")) {
    if (*size == "small") {
      style.size = TEXT_SIZE_SMALL;
    } else if (*size == "title") {
      style.size = TEXT_SIZE_TITLE;
    } else if (*size != "normal") {
      fail(
          std::format("style: size is \"small\", \"normal\" or \"title\", "
                      "not \"{}\"",
                      *size));
    }
  }
  return style;
}

DrawStyle styleAt(lua_State* const o_lua, const int32_t i_index) {
  if (lua_isnoneornil(o_lua, i_index)) {
    return {};
  }
  const Fields fields(o_lua, i_index, "style");
  fields.allow({"fill", "stroke", "width", "radius", "size"});
  return styleOf(fields);
}

int drawLine(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  canvas.line(numberAt(o_lua, 1, "x1"), numberAt(o_lua, 2, "y1"),
              numberAt(o_lua, 3, "x2"), numberAt(o_lua, 4, "y2"),
              styleAt(o_lua, 5));
  return 0;
}

int drawRect(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  canvas.rect(numberAt(o_lua, 1, "x"), numberAt(o_lua, 2, "y"),
              numberAt(o_lua, 3, "w"), numberAt(o_lua, 4, "h"),
              styleAt(o_lua, 5));
  return 0;
}

int drawCircle(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  canvas.circle(numberAt(o_lua, 1, "x"), numberAt(o_lua, 2, "y"),
                numberAt(o_lua, 3, "r"), styleAt(o_lua, 4));
  return 0;
}

int drawArc(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  canvas.arc(numberAt(o_lua, 1, "x"), numberAt(o_lua, 2, "y"),
             numberAt(o_lua, 3, "r"), numberAt(o_lua, 4, "from"),
             numberAt(o_lua, 5, "to"), styleAt(o_lua, 6));
  return 0;
}

int drawText(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  const float x = numberAt(o_lua, 1, "x");
  const float y = numberAt(o_lua, 2, "y");
  canvas.text(x, y, stringAt(o_lua, 3, "the text"), styleAt(o_lua, 4));
  return 0;
}

int drawIcon(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  const float x = numberAt(o_lua, 1, "x");
  const float y = numberAt(o_lua, 2, "y");
  const std::string_view name = stringAt(o_lua, 3, "the icon name");
  const auto glyph = IconNames::glyphOf(name);
  if (!glyph) {
    fail(std::format("unknown icon \"{}\"", name));
  }
  canvas.icon(x, y, *glyph, styleAt(o_lua, 4));
  return 0;
}

// ui.hit(id, x, y, w, h): { pressed, held, released, hovered }
int drawHit(lua_State* const o_lua) {
  CustomCanvas& canvas = canvasOf(o_lua);
  std::string id;
  if (lua_type(o_lua, 1) == LUA_TSTRING) {
    id = std::string(stringAt(o_lua, 1, "the id"));
  } else if (lua_type(o_lua, 1) == LUA_TNUMBER) {
    id = std::format("{}", lua_tonumber(o_lua, 1));
  } else {
    fail("ui.hit: the id is a string or a number");
  }
  const HitResult hit =
      canvas.hit(id, numberAt(o_lua, 2, "x"), numberAt(o_lua, 3, "y"),
                 numberAt(o_lua, 4, "w"), numberAt(o_lua, 5, "h"));
  lua_createtable(o_lua, 0, 4);
  lua_pushboolean(o_lua, hit.pressed ? 1 : 0);
  lua_setfield(o_lua, -2, "pressed");
  lua_pushboolean(o_lua, hit.held ? 1 : 0);
  lua_setfield(o_lua, -2, "held");
  lua_pushboolean(o_lua, hit.released ? 1 : 0);
  lua_setfield(o_lua, -2, "released");
  lua_pushboolean(o_lua, hit.hovered ? 1 : 0);
  lua_setfield(o_lua, -2, "hovered");
  return 1;
}

// ui.mouse(): x, y, wheel
int drawMouse(lua_State* const o_lua) {
  const MouseInArea mouse = canvasOf(o_lua).mouse();
  lua_pushnumber(o_lua, static_cast<lua_Number>(mouse.x));
  lua_pushnumber(o_lua, static_cast<lua_Number>(mouse.y));
  lua_pushnumber(o_lua, static_cast<lua_Number>(mouse.wheel));
  return 3;
}

int32_t keep(lua_State* const o_lua) {
  lua_pushvalue(o_lua, -1);
  return luaL_ref(o_lua, LUA_REGISTRYINDEX);
}

// mirrorOverlay: over the picture of the first mirror. Each call works on the
// shapes of the plugin.

constexpr const char* CAPTURE_TYPE = "iv.plugin.Capture";

struct CaptureHandle {
  uint64_t id = 0U;
};

OverlayScene& sceneOf(lua_State* const o_lua) {
  OverlayScene* const scene = Sandbox::contextOf(o_lua).scene;
  if (scene == nullptr) {
    fail("mirrorOverlay works only in a window with a mirror");
  }
  return *scene;
}

void addShape(lua_State* const o_lua, Shape i_shape) {
  const uint32_t slot = Sandbox::contextOf(o_lua).index;
  if (!sceneOf(o_lua).add(slot, std::move(i_shape))) {
    fail(std::format("mirrorOverlay: a plugin has at most {} shapes",
                     OverlayScene::MOST_SHAPES));
  }
}

// A style of the overlay: that of Custom, and alpha.
void overlayStyleAt(lua_State* const o_lua, const int32_t i_index,
                    Shape& o_shape) {
  if (lua_isnoneornil(o_lua, i_index)) {
    return;
  }
  const Fields fields(o_lua, i_index, "style");
  fields.allow({"fill", "stroke", "width", "radius", "size", "alpha"});
  o_shape.style = styleOf(fields);
  if (const auto alpha = fields.number("alpha")) {
    if (!(*alpha >= 0.0 && *alpha <= 1.0)) {
      fail("style: alpha is from 0 to 1");
    }
    o_shape.alpha = static_cast<float>(*alpha);
  }
}

// The first mirror's display. 0 while there is no picture.
ScreenInfo firstDisplay(lua_State* const o_lua) {
  const ScrcpyChannel* const channel = scrcpyOf(o_lua, MIRROR_SLOT_FIRST);
  return channel != nullptr && channel->ready() ? channel->display()
                                                : ScreenInfo{};
}

// mirrorOverlay.size(): w, h in display pixels, or nil with no picture.
int overlaySize(lua_State* const o_lua) {
  const ScreenInfo display = firstDisplay(o_lua);
  if (display.width == 0U || display.height == 0U) {
    lua_pushnil(o_lua);
    return 1;
  }
  lua_pushinteger(o_lua, display.width);
  lua_pushinteger(o_lua, display.height);
  return 2;
}

// mirrorOverlay.pointer(): x, y in display pixels, or nil.
int overlayPointer(lua_State* const o_lua) {
  const std::optional<PointerEvent>& mouse = sceneOf(o_lua).mouse();
  if (!mouse) {
    lua_pushnil(o_lua);
    return 1;
  }
  lua_pushnumber(o_lua, mouse->x);
  lua_pushnumber(o_lua, mouse->y);
  return 2;
}

// Keeps a function of mirrorOverlay.onInput or mirrorOverlay.onResize in o_ref.
// nil forgets it.
void keepHandler(lua_State* const o_lua, int& o_ref, const char* const i_what) {
  if (!lua_isnoneornil(o_lua, 1) && lua_type(o_lua, 1) != LUA_TFUNCTION) {
    fail(std::format("{} needs a function, or nil", i_what));
  }
  sceneOf(o_lua);
  luaL_unref(o_lua, LUA_REGISTRYINDEX, o_ref);
  o_ref = PluginContext::NO_REF;
  if (lua_type(o_lua, 1) == LUA_TFUNCTION) {
    lua_settop(o_lua, 1);
    o_ref = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  }
}

int overlayOnInput(lua_State* const o_lua) {
  keepHandler(o_lua, Sandbox::contextOf(o_lua).inputRef,
              "mirrorOverlay.onInput");
  return 0;
}

int overlayOnResize(lua_State* const o_lua) {
  keepHandler(o_lua, Sandbox::contextOf(o_lua).resizeRef,
              "mirrorOverlay.onResize");
  return 0;
}

int overlayClear(lua_State* const o_lua) {
  sceneOf(o_lua).clear(Sandbox::contextOf(o_lua).index);
  return 0;
}

int overlaySetVisible(lua_State* const o_lua) {
  if (lua_type(o_lua, 1) != LUA_TBOOLEAN) {
    fail("mirrorOverlay.setVisible needs true or false");
  }
  sceneOf(o_lua).setVisible(Sandbox::contextOf(o_lua).index,
                            lua_toboolean(o_lua, 1) != 0);
  return 0;
}

int overlayLine(lua_State* const o_lua) {
  Shape shape;
  shape.kind = SHAPE_KIND_LINE;
  shape.x = numberAt(o_lua, 1, "x1");
  shape.y = numberAt(o_lua, 2, "y1");
  shape.x2 = numberAt(o_lua, 3, "x2");
  shape.y2 = numberAt(o_lua, 4, "y2");
  overlayStyleAt(o_lua, 5, shape);
  addShape(o_lua, std::move(shape));
  return 0;
}

int overlayRect(lua_State* const o_lua) {
  Shape shape;
  shape.kind = SHAPE_KIND_RECT;
  shape.x = numberAt(o_lua, 1, "x");
  shape.y = numberAt(o_lua, 2, "y");
  shape.x2 = numberAt(o_lua, 3, "w");
  shape.y2 = numberAt(o_lua, 4, "h");
  overlayStyleAt(o_lua, 5, shape);
  addShape(o_lua, std::move(shape));
  return 0;
}

int overlayCircle(lua_State* const o_lua) {
  Shape shape;
  shape.kind = SHAPE_KIND_CIRCLE;
  shape.x = numberAt(o_lua, 1, "x");
  shape.y = numberAt(o_lua, 2, "y");
  shape.radius = numberAt(o_lua, 3, "r");
  overlayStyleAt(o_lua, 4, shape);
  addShape(o_lua, std::move(shape));
  return 0;
}

int overlayText(lua_State* const o_lua) {
  Shape shape;
  shape.kind = SHAPE_KIND_TEXT;
  shape.x = numberAt(o_lua, 1, "x");
  shape.y = numberAt(o_lua, 2, "y");
  shape.text = std::string(stringAt(o_lua, 3, "the text"));
  overlayStyleAt(o_lua, 4, shape);
  addShape(o_lua, std::move(shape));
  return 0;
}

// Why a capture or a selection cannot start now, or none.
const char* refusalOf(lua_State* const o_lua) {
  const ScrcpyChannel* const channel = scrcpyOf(o_lua, MIRROR_SLOT_FIRST);
  if (channel == nullptr || !channel->ready()) {
    return "no device";
  }
  if (!sceneOf(o_lua).shown()) {
    return "cancelled";
  }
  return nullptr;
}

// mirrorOverlay.capture(): a Capture, or nil and the reason.
int overlayCapture(lua_State* const o_lua) {
  const Task& task = runningTask(o_lua, "mirrorOverlay.capture");
  if (const char* const refusal = refusalOf(o_lua)) {
    lua_pushnil(o_lua);
    lua_pushstring(o_lua, refusal);
    return 2;
  }
  const std::optional<uint64_t> id = sceneOf(o_lua).startCapture(
      Sandbox::contextOf(o_lua).index, task.id, CAPTURE_KIND_EVENTS);
  if (!id) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "busy");
    return 2;
  }
  void* const memory = lua_newuserdatauv(o_lua, sizeof(CaptureHandle), 0);
  new (memory) CaptureHandle{*id};
  luaL_setmetatable(o_lua, CAPTURE_TYPE);
  return 1;
}

// mirrorOverlay.selectRegion() and mirrorOverlay.selectPoint(): the app runs a
// capture.
int overlaySelect(lua_State* const o_lua, const CaptureKind i_kind,
                  const char* const i_what) {
  {
    Task& task = runningTask(o_lua, i_what);
    if (const char* const refusal = refusalOf(o_lua)) {
      lua_pushnil(o_lua);
      lua_pushstring(o_lua, refusal);
      return 2;
    }
    const std::optional<uint64_t> id = sceneOf(o_lua).startCapture(
        Sandbox::contextOf(o_lua).index, task.id, i_kind);
    if (!id) {
      lua_pushnil(o_lua);
      lua_pushliteral(o_lua, "busy");
      return 2;
    }
    task.wait = CaptureWait{*id, i_kind};
  }
  return lua_yieldk(o_lua, 0, 0, afterWait);
}

int overlaySelectRegion(lua_State* const o_lua) {
  return overlaySelect(o_lua, CAPTURE_KIND_REGION,
                       "mirrorOverlay.selectRegion");
}

int overlaySelectPoint(lua_State* const o_lua) {
  return overlaySelect(o_lua, CAPTURE_KIND_POINT, "mirrorOverlay.selectPoint");
}

uint64_t captureAt(lua_State* const o_lua, const int32_t i_index) {
  const auto* const handle =
      static_cast<CaptureHandle*>(luaL_testudata(o_lua, i_index, CAPTURE_TYPE));
  if (handle == nullptr) {
    fail("this works on a capture that mirrorOverlay.capture gave");
  }
  return handle->id;
}

// cap:next(): the next event, or nil and the reason of the end.
int captureNext(lua_State* const o_lua) {
  {
    const uint64_t id = captureAt(o_lua, 1);
    Task& task = runningTask(o_lua, "cap:next");
    const OverlayScene& scene = sceneOf(o_lua);
    const std::optional<OverlayScene::Capture>& active = scene.capture();
    if (scene.hasEvent(id) || !active || active->id != id) {
      // An event waits, or the capture ended: no need to wait.
      return schedulerOf(o_lua).pushCapture(o_lua, {id, CAPTURE_KIND_EVENTS});
    }
    task.wait = CaptureWait{id, CAPTURE_KIND_EVENTS};
  }
  return lua_yieldk(o_lua, 0, 0, afterWait);
}

int captureRelease(lua_State* const o_lua) {
  sceneOf(o_lua).release(captureAt(o_lua, 1));
  return 0;
}

// The __gc and __close of a capture: it ends, and its result goes.
int collectCapture(lua_State* const o_lua) {
  const auto* const handle =
      static_cast<CaptureHandle*>(lua_touserdata(o_lua, 1));
  if (OverlayScene* const scene = Sandbox::contextOf(o_lua).scene;
      handle != nullptr && scene != nullptr) {
    scene->release(handle->id);
    scene->forget(handle->id);
  }
  return 0;
}

}  // namespace

void Bindings::install(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);

  luaL_newmetatable(o_lua, BOX_TYPE);
  lua_pushcfunction(o_lua, collectBox);
  lua_setfield(o_lua, -2, "__gc");
  lua_newtable(o_lua);
  lua_pushcfunction(o_lua, guarded<gridAt>);
  lua_setfield(o_lua, -2, "at");
  lua_pushcfunction(o_lua, guarded<sliderSetValue>);
  lua_setfield(o_lua, -2, "setValue");
  lua_pushcfunction(o_lua, guarded<sliderGetValue>);
  lua_setfield(o_lua, -2, "getValue");
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);

  const luaL_Reg uiFunctions[] = {entry<newIconButton>("IconButton"),
                                  entry<newRotaryControl>("RotaryControl"),
                                  entry<newGridLayout>("GridLayout"),
                                  entry<newCustom>("Custom"),
                                  entry<newSlider>("Slider"),
                                  entry<drawLine>("line"),
                                  entry<drawRect>("rect"),
                                  entry<drawCircle>("circle"),
                                  entry<drawArc>("arc"),
                                  entry<drawText>("text"),
                                  entry<drawIcon>("icon"),
                                  entry<drawHit>("hit"),
                                  entry<drawMouse>("mouse"),
                                  {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, uiFunctions, 0);
  lua_pushvalue(o_lua, -1);
  lua_setglobal(o_lua, "ui");
  context.uiRef = keep(o_lua);
  lua_pop(o_lua, 1);

  luaL_newmetatable(o_lua, CARD_TYPE);
  lua_pushcfunction(o_lua, collectCard);
  lua_setfield(o_lua, -2, "__gc");
  const luaL_Reg cardMethods[] = {entry<cardAdd>("add"),
                                  entry<cardInsert>("insert"),
                                  entry<cardRemove>("remove"),
                                  entry<cardClear>("clear"),
                                  {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, cardMethods, 0);
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);

  // plugin: the name, the title and the register calls.
  const luaL_Reg pluginFunctions[] = {
      entry<registerMirrorPluginCard>("registerMirrorPluginCard"),
      {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, pluginFunctions, 0);
  lua_pushstring(o_lua, context.name.c_str());
  lua_setfield(o_lua, -2, "name");
  lua_pushstring(o_lua, context.title.c_str());
  lua_setfield(o_lua, -2, "title");
  OptionBindings::install(o_lua, -1);
  lua_setglobal(o_lua, "plugin");

  lua_newtable(o_lua);
  lua_pushstring(o_lua, platformName());
  lua_setfield(o_lua, -2, "platform");
  lua_setglobal(o_lua, "system");

  // A scrcpyChannel table for each mirror. The global is the first one's.
  for (uint8_t each = 0U; each < MIRROR_SLOT_MAX; ++each) {
    const luaL_Reg scrcpyFunctions[] = {entry<scrcpyReady>("ready"),
                                        entry<scrcpyKey>("key"),
                                        entry<scrcpyTouch>("touch"),
                                        entry<scrcpyText>("text"),
                                        {nullptr, nullptr}};
    lua_newtable(o_lua);
    lua_pushinteger(o_lua, each);
    luaL_setfuncs(o_lua, scrcpyFunctions, 1);
    if (each == MIRROR_SLOT_FIRST) {
      lua_pushvalue(o_lua, -1);
      lua_setglobal(o_lua, "scrcpyChannel");
    }
    context.scrcpyRefs.at(each) = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  }

  const luaL_Reg adbFunctions[] = {entry<adbReady>("ready"),
                                   entry<adbShell>("shell"),
                                   entry<adbExec>("exec"),
                                   {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, adbFunctions, 0);
  StreamBindings::install(o_lua, -1);
  AssetBindings::install(o_lua, -1);
  lua_setglobal(o_lua, "adbDeviceChannel");

  luaL_newmetatable(o_lua, TASK_TYPE);
  lua_pushcfunction(o_lua, collectTask);
  lua_setfield(o_lua, -2, "__gc");
  const luaL_Reg taskMethods[] = {entry<taskAwait>("await"),
                                  entry<taskCancel>("cancel"),
                                  entry<taskDone>("done"),
                                  {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, taskMethods, 0);
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);

  const luaL_Reg taskFunctions[] = {entry<taskSpawn>("spawn"),
                                    entry<taskSleep>("sleep"),
                                    entry<taskNow>("now"),
                                    {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, taskFunctions, 0);
  lua_setglobal(o_lua, "task");

  luaL_newmetatable(o_lua, CAPTURE_TYPE);
  lua_pushcfunction(o_lua, collectCapture);
  lua_setfield(o_lua, -2, "__gc");
  lua_pushcfunction(o_lua, collectCapture);
  lua_setfield(o_lua, -2, "__close");
  const luaL_Reg captureMethods[] = {entry<captureNext>("next"),
                                     entry<captureRelease>("release"),
                                     {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, captureMethods, 0);
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);

  const luaL_Reg overlayFunctions[] = {
      entry<overlaySize>("size"),
      entry<overlayPointer>("pointer"),
      entry<overlayOnResize>("onResize"),
      entry<overlayClear>("clear"),
      entry<overlayLine>("line"),
      entry<overlayRect>("rect"),
      entry<overlayCircle>("circle"),
      entry<overlayText>("text"),
      entry<overlaySetVisible>("setVisible"),
      entry<overlayOnInput>("onInput"),
      entry<overlayCapture>("capture"),
      entry<overlaySelectRegion>("selectRegion"),
      entry<overlaySelectPoint>("selectPoint"),
      {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, overlayFunctions, 0);
  lua_setglobal(o_lua, "mirrorOverlay");
}

void Bindings::pushEvent(lua_State* const o_lua, const PointerEvent& i_event) {
  static constexpr const char* KINDS[] = {"press", "move", "release", "wheel",
                                          "hover"};
  lua_createtable(o_lua, 0, 4);
  lua_pushstring(
      o_lua, i_event.kind < POINTER_KIND_MAX ? KINDS[i_event.kind] : "move");
  lua_setfield(o_lua, -2, "kind");
  lua_pushnumber(o_lua, i_event.x);
  lua_setfield(o_lua, -2, "x");
  lua_pushnumber(o_lua, i_event.y);
  lua_setfield(o_lua, -2, "y");
  if (i_event.kind == POINTER_KIND_WHEEL) {
    lua_pushnumber(o_lua, i_event.steps);
    lua_setfield(o_lua, -2, "steps");
  }
}

const char* Bindings::reasonOf(const CaptureEnd i_end) {
  return i_end == CAPTURE_END_NO_DEVICE ? "no device" : "cancelled";
}

std::shared_ptr<Component> Bindings::newCard() {
  auto root = std::make_shared<Component>();
  root->node = GridLayout{};
  setChildren(*root, {});
  return root;
}

void Bindings::pushCard(lua_State* const o_lua,
                        std::shared_ptr<Component> i_root) {
  void* const memory = lua_newuserdatauv(o_lua, sizeof(CardHandle), 0);
  auto* const card = new (memory) CardHandle{};
  luaL_setmetatable(o_lua, CARD_TYPE);
  card->root = std::move(i_root);
}

void Bindings::pushScrcpyChannel(lua_State* const o_lua,
                                 const MirrorSlot i_slot) {
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX,
              Sandbox::contextOf(o_lua).scrcpyRefs.at(i_slot));
}

void Bindings::pushUi(lua_State* const o_lua) {
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, Sandbox::contextOf(o_lua).uiRef);
}

const char* Bindings::nameOfDirection(const Direction i_direction) {
  return RotaryGeometry::nameOf(i_direction);
}

}  // namespace iv::plugin
