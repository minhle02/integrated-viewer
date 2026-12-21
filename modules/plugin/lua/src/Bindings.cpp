#include "Bindings.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <initializer_list>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include "PluginContext.h"
#include "Sandbox.h"
#include "ScriptError.h"
#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/KeyNames.h"
#include "iv/plugin/core/Layout.h"
#include "iv/plugin/core/RotaryGeometry.h"
#include "iv/plugin/core/SliderGeometry.h"

namespace iv::plugin {
namespace {

constexpr const char* BOX_TYPE = "iv.plugin.Component";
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

[[noreturn]] void fail(std::string i_message) {
  throw ScriptError{std::move(i_message)};
}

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
  const FunctionRef function =
      functionAt(i_fields.lua(), -1,
                 std::format("{}: {}", i_fields.what(), i_name));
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
  Action action = actionAt(i_fields.lua(), -1,
                           std::format("{}: {}", i_fields.what(), i_name),
                           i_held);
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
        if (auto action =
                optionalAction(nudge, RotaryGeometry::nameOf(direction), true)) {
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
  Box& gridBox = boxAt(o_lua, 1, "at");
  auto* const grid = std::get_if<GridLayout>(&gridBox.component->node);
  if (grid == nullptr) {
    fail("at works on a GridLayout");
  }
  if (lua_type(o_lua, 2) != LUA_TNUMBER || lua_type(o_lua, 3) != LUA_TNUMBER) {
    fail("at needs a row and a column, from 0");
  }
  const double row = lua_tonumber(o_lua, 2);
  const double col = lua_tonumber(o_lua, 3);
  if (std::floor(row) != row || std::floor(col) != col || row < 0.0 ||
      col < 0.0 || row >= grid->rows || col >= grid->cols) {
    fail(
        std::format("at: the cell ({}, {}) is not in a grid of {} rows and {} "
                    "columns",
                    row, col, grid->rows, grid->cols));
  }
  Box& cell = boxAt(o_lua, 4, "at");
  if (cell.component->placed) {
    fail("this component is in a place already");
  }
  if (Layout::contains(*cell.component, *gridBox.component)) {
    fail("a grid cannot hold itself");
  }
  std::shared_ptr<Component>& slot = grid->cells.at(
      static_cast<size_t>(row) * grid->cols + static_cast<size_t>(col));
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
  component->node = std::move(slider);
  pushBox(o_lua, std::move(component));
  return 1;
}

// The slider of the first argument of a method.
Slider& sliderAt(lua_State* const o_lua, const char* const i_method) {
  Box& box = boxAt(o_lua, 1, i_method);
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
  component->node = std::move(custom);
  pushBox(o_lua, std::move(component));
  return 1;
}

// panel.add(component)
int panelAdd(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail("panel.add works while the plugin loads only");
  }
  Box& box = boxAt(o_lua, 1, "panel.add");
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
  box.component->placed = true;
  context.cards.push_back(box.component);
  return 0;
}

// ---- The device

PluginDevice& deviceOf(lua_State* const o_lua) {
  PluginDevice* const device = Sandbox::contextOf(o_lua).device;
  if (device == nullptr) {
    fail("dev works only while the app calls the plugin");
  }
  return *device;
}

std::string_view stringAt(lua_State* const o_lua, const int32_t i_index,
                          const char* const i_what) {
  if (lua_type(o_lua, i_index) != LUA_TSTRING) {
    fail(std::format("{} must be a string", i_what));
  }
  size_t size = 0U;
  const char* const text = lua_tolstring(o_lua, i_index, &size);
  return {text, size};
}

// dev.key(code, action)
int devKey(lua_State* const o_lua) {
  PluginDevice& device = deviceOf(o_lua);
  const uint32_t code = keyCodeAt(o_lua, 1, "dev.key");
  std::string_view action = "press";
  if (!lua_isnoneornil(o_lua, 2)) {
    action = stringAt(o_lua, 2, "dev.key: the action");
  }
  if (action == "down") {
    device.key(KEY_ACTION_DOWN, code);
  } else if (action == "up") {
    device.key(KEY_ACTION_UP, code);
  } else if (action == "press") {
    device.key(KEY_ACTION_DOWN, code);
    device.key(KEY_ACTION_UP, code);
  } else {
    fail(
        std::format("dev.key: the action is \"down\", \"up\" or \"press\", "
                    "not \"{}\"",
                    action));
  }
  return 0;
}

float unitAt(lua_State* const o_lua, const int32_t i_index,
             const char* const i_what) {
  if (lua_type(o_lua, i_index) != LUA_TNUMBER) {
    fail(std::format("dev.touch: {} must be a number from 0 to 1", i_what));
  }
  const double value = lua_tonumber(o_lua, i_index);
  if (!(value >= 0.0 && value <= 1.0)) {
    fail(std::format("dev.touch: {} must be from 0 to 1", i_what));
  }
  return static_cast<float>(value);
}

// dev.touch(action, x, y, finger)
int devTouch(lua_State* const o_lua) {
  PluginDevice& device = deviceOf(o_lua);
  const std::string_view name = stringAt(o_lua, 1, "dev.touch: the action");
  TouchAction action = TOUCH_ACTION_DOWN;
  if (name == "move") {
    action = TOUCH_ACTION_MOVE;
  } else if (name == "up") {
    action = TOUCH_ACTION_UP;
  } else if (name != "down") {
    fail(
        std::format("dev.touch: the action is \"down\", \"move\" or \"up\", "
                    "not \"{}\"",
                    name));
  }
  const float x = unitAt(o_lua, 2, "x");
  const float y = unitAt(o_lua, 3, "y");
  uint32_t finger = 0U;
  if (!lua_isnoneornil(o_lua, 4)) {
    const double value =
        lua_type(o_lua, 4) == LUA_TNUMBER ? lua_tonumber(o_lua, 4) : -1.0;
    if (!(std::floor(value) == value && value >= 0.0 &&
          value < static_cast<double>(FINGER_COUNT))) {
      fail("dev.touch: the finger is a number from 0 to 9");
    }
    finger = static_cast<uint32_t>(value);
  }
  device.touch(action, x, y, finger);
  return 0;
}

// dev.text(s): in pieces that the server takes, cut between characters.
int devText(lua_State* const o_lua) {
  PluginDevice& device = deviceOf(o_lua);
  std::string_view text = stringAt(o_lua, 1, "dev.text: the text");
  while (!text.empty()) {
    size_t length = std::min(text.size(), TEXT_PIECE);
    // A byte that starts with 10 continues a character.
    while (length < text.size() && length > 0U &&
           (static_cast<uint8_t>(text[length]) & 0xC0U) == 0x80U) {
      --length;
    }
    if (length == 0U) {
      fail("dev.text: the text is not UTF-8");
    }
    device.text(std::string(text.substr(0U, length)));
    text.remove_prefix(length);
  }
  return 0;
}

// dev.shell(command)
int devShell(lua_State* const o_lua) {
  PluginDevice& device = deviceOf(o_lua);
  const std::string_view command = stringAt(o_lua, 1, "dev.shell: the command");
  if (command.empty()) {
    fail("dev.shell: the command is empty");
  }
  device.shell(std::string(command));
  return 0;
}

// dev.exec(command, callback): the command runs, and callback(output) comes in
// a later frame. It gives true, or false and "busy" if too many commands wait.
int devExec(lua_State* const o_lua) {
  PluginDevice& device = deviceOf(o_lua);
  const std::string_view command = stringAt(o_lua, 1, "dev.exec: the command");
  if (command.empty()) {
    fail("dev.exec: the command is empty");
  }
  if (lua_type(o_lua, 2) != LUA_TFUNCTION) {
    fail("dev.exec: the second argument must be a function");
  }
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (context.execs.size() >= PluginContext::MOST_EXECS) {
    lua_pushboolean(o_lua, 0);
    lua_pushliteral(o_lua, "busy");
    return 2;
  }
  const uint64_t ticket = device.exec(std::string(command));
  context.execs.emplace(ticket, refOf(o_lua, 2).id);
  lua_pushboolean(o_lua, 1);
  return 1;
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

DrawStyle styleAt(lua_State* const o_lua, const int32_t i_index) {
  DrawStyle style;
  if (lua_isnoneornil(o_lua, i_index)) {
    return style;
  }
  const Fields fields(o_lua, i_index, "style");
  fields.allow({"fill", "stroke", "width", "radius", "size"});
  style.fill = colorOf(fields, "fill");
  style.stroke = colorOf(fields, "stroke");
  if (const auto width = fields.number("width")) {
    style.width = static_cast<float>(*width);
  }
  if (const auto radius = fields.number("radius")) {
    style.radius = static_cast<float>(*radius);
  }
  if (const auto size = fields.string("size")) {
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

template <int (*Binding)(lua_State*)>
constexpr luaL_Reg entry(const char* const i_name) {
  return luaL_Reg{i_name, guarded<Binding>};
}

int32_t keep(lua_State* const o_lua) {
  lua_pushvalue(o_lua, -1);
  return luaL_ref(o_lua, LUA_REGISTRYINDEX);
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

  const luaL_Reg panelFunctions[] = {entry<panelAdd>("add"),
                                     {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, panelFunctions, 0);
  lua_setglobal(o_lua, "panel");

  const luaL_Reg devFunctions[] = {entry<devKey>("key"),
                                   entry<devTouch>("touch"),
                                   entry<devText>("text"),
                                   entry<devShell>("shell"),
                                   entry<devExec>("exec"),
                                   {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, devFunctions, 0);
  context.devRef = keep(o_lua);
  lua_pop(o_lua, 1);
}

std::shared_ptr<Component> Bindings::rootOf(lua_State* const i_lua) {
  auto root = std::make_shared<Component>();
  GridLayout column;
  if (i_lua != nullptr) {
    column.cells = Sandbox::contextOf(i_lua).cards;
  }
  column.rows =
      static_cast<uint32_t>(std::max<size_t>(column.cells.size(), 1U));
  column.cols = 1U;
  column.cells.resize(column.rows);
  root->node = std::move(column);
  return root;
}

void Bindings::pushDev(lua_State* const o_lua) {
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, Sandbox::contextOf(o_lua).devRef);
}

void Bindings::pushUi(lua_State* const o_lua) {
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, Sandbox::contextOf(o_lua).uiRef);
}

const char* Bindings::nameOfDirection(const Direction i_direction) {
  return RotaryGeometry::nameOf(i_direction);
}

}  // namespace iv::plugin
