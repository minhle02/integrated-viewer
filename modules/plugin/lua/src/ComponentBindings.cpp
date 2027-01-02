#include "ComponentBindings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "BindingSupport.h"
#include "ComponentSupport.h"
#include "PluginContext.h"
#include "Sandbox.h"
#include "iv/options/OptionRules.h"
#include "iv/plugin/core/IconNames.h"
#include "iv/plugin/core/SliderGeometry.h"

namespace iv::plugin {
namespace {

constexpr const char* PAGE_TYPE = "iv.plugin.Page";
// The fields that every flow kind takes.
constexpr std::initializer_list<std::string_view> COMMON_FIELDS = {
    "enabled", "visible", "tooltip", "width", "grow"};
constexpr float MOST_WIDTH = 4000.0F;
constexpr float MOST_GAP = 200.0F;
constexpr size_t MOST_TEXT_BYTES = size_t{64} << 10U;
constexpr size_t MOST_CHOICES = 1000U;

// A page that a script holds: build, onShow and onHide get it.
struct PageHandle {
  size_t index = 0U;
  std::shared_ptr<Component> root;
};

std::shared_ptr<Component> make(Component i_component) {
  return std::make_shared<Component>(std::move(i_component));
}

std::string textOf(const Fields& i_fields, const char* const i_name,
                   const size_t i_most = MOST_TEXT_BYTES) {
  const std::string_view text = i_fields.string(i_name).value_or("");
  if (text.size() > i_most) {
    fail(std::format("{}: \"{}\" is longer than {} bytes", i_fields.what(),
                     i_name, i_most));
  }
  return std::string(text);
}

// The glyph of an icon field, or empty if there is none.
std::string iconOf(const Fields& i_fields) {
  const auto name = i_fields.string("icon");
  if (!name) {
    return {};
  }
  const auto glyph = IconNames::glyphOf(*name);
  if (!glyph) {
    fail(std::format("{}: unknown icon \"{}\"", i_fields.what(), *name));
  }
  return std::string(*glyph);
}

// The size in i_name, from 0 to i_most, or nothing when the field is not there.
std::optional<float> sizeOf(const Fields& i_fields, const char* const i_name,
                            const float i_most) {
  const auto value = i_fields.number(i_name);
  if (!value) {
    return std::nullopt;
  }
  if (!std::isfinite(*value) || *value < 0.0 ||
      *value > static_cast<double>(i_most)) {
    fail(std::format("{}: \"{}\" is a number from 0 to {}", i_fields.what(),
                     i_name, i_most));
  }
  return static_cast<float>(*value);
}

void readCommon(const Fields& i_fields, Common& o_common) {
  o_common.enabled = i_fields.boolean("enabled").value_or(true);
  o_common.visible = i_fields.boolean("visible").value_or(true);
  o_common.tooltip = textOf(i_fields, "tooltip");
  o_common.width = sizeOf(i_fields, "width", MOST_WIDTH);
  o_common.grow = i_fields.boolean("grow").value_or(false);
}

// ---- Choices

std::string scalarText(lua_State* const o_lua, const int32_t i_index,
                       const std::string& i_what) {
  if (lua_type(o_lua, i_index) == LUA_TSTRING) {
    size_t size = 0U;
    const char* const text = lua_tolstring(o_lua, i_index, &size);
    return {text, size};
  }
  fail(
      std::format("{}: a choice is a string, or a table of a value and a "
                  "label",
                  i_what));
}

// The choices at i_index: values, or tables of a value and a label.
std::vector<options::OptionChoice> choicesAt(lua_State* const o_lua,
                                             const int32_t i_index,
                                             const std::string& i_what) {
  const int32_t list = lua_absindex(o_lua, i_index);
  if (lua_type(o_lua, list) != LUA_TTABLE) {
    fail(std::format("{}: choices must be a list", i_what));
  }
  const auto count = static_cast<int64_t>(lua_rawlen(o_lua, list));
  if (count < 1 || static_cast<size_t>(count) > MOST_CHOICES) {
    fail(std::format("{}: from 1 to {} choices", i_what, MOST_CHOICES));
  }
  std::vector<options::OptionChoice> choices;
  for (int64_t each = 1; each <= count; ++each) {
    if (lua_rawgeti(o_lua, list, each) == LUA_TTABLE) {
      const Fields choice(o_lua, -1, i_what + ": a choice");
      choice.allow({"value", "label"});
      const auto value = choice.string("value");
      if (!value) {
        fail(std::format("{}: a choice needs a value", i_what));
      }
      const auto label = choice.string("label");
      choices.push_back({.value = std::string(*value),
                         .label = std::string(label.value_or(*value))});
    } else {
      const std::string value = scalarText(o_lua, -1, i_what);
      choices.push_back({.value = value, .label = value});
    }
    lua_pop(o_lua, 1);
    if (std::ranges::count(choices, choices.back().value,
                           &options::OptionChoice::value) > 1) {
      fail(std::format("{}: the choice \"{}\" is there twice", i_what,
                       choices.back().value));
    }
  }
  return choices;
}

bool hasChoice(const std::vector<options::OptionChoice>& i_choices,
               const std::string_view i_value) {
  return std::ranges::find(i_choices, i_value, &options::OptionChoice::value) !=
         i_choices.end();
}

// The value field of a Dropdown or a SegmentedControl: one of the choices, or
// the first.
std::string choiceValue(const Fields& i_fields,
                        const std::vector<options::OptionChoice>& i_choices) {
  const auto value = i_fields.string("value");
  if (!value) {
    return i_choices.front().value;
  }
  if (!hasChoice(i_choices, *value)) {
    fail(std::format("{}: \"{}\" is not one of the choices", i_fields.what(),
                     *value));
  }
  return std::string(*value);
}

// ---- Trees

size_t countOf(const Component& i_component) {
  size_t count = 1U;
  for (const auto& child : i_component.children) {
    count += countOf(*child);
  }
  return count;
}

// The page whose tree holds i_component, if one does.
const Component* pageRootOf(const PluginContext& i_context,
                            const std::shared_ptr<Component>& i_component) {
  std::shared_ptr<Component> top = i_component;
  while (auto up = top->parent.lock()) {
    top = std::move(up);
  }
  const auto holds = [&top](const PluginContext::PageState& i_page) {
    return i_page.root == top ||
           (i_page.root && std::ranges::find(i_page.root->children, top) !=
                               i_page.root->children.end());
  };
  const auto page = std::ranges::find_if(i_context.pages, holds);
  if (page != i_context.pages.end()) {
    return page->root.get();
  }
  return holds(i_context.logcatPanel) ? i_context.logcatPanel.root.get()
                                      : nullptr;
}

// Puts i_child in i_container at i_at. i_container is a component, or the
// root of a page (i_root): the children of a root have no parent.
void adopt(lua_State* const o_lua,
           const std::shared_ptr<Component>& i_container, const bool i_root,
           std::shared_ptr<Component> i_child, const size_t i_at,
           const std::string& i_what) {
  const ComponentKind kind = i_child->kind();
  if (!ComponentKinds::isFlow(kind)) {
    fail(std::format("{}: {} works in a card only, for now", i_what,
                     ComponentKinds::nameOf(kind)));
  }
  if (i_child->placed) {
    fail(std::format("{}: this component is in a place already", i_what));
  }
  for (std::shared_ptr<Component> up = i_container; up;
       up = up->parent.lock()) {
    if (up == i_child) {
      fail(std::format("{}: a component cannot hold itself", i_what));
    }
  }
  if (const Component* const root =
          pageRootOf(Sandbox::contextOf(o_lua), i_container)) {
    if (countOf(*root) + countOf(*i_child) >
        ComponentBindings::MOST_PAGE_COMPONENTS) {
      fail(std::format("{}: a page holds at most {} components", i_what,
                       ComponentBindings::MOST_PAGE_COMPONENTS));
    }
  }
  i_child->placed = true;
  if (!i_root) {
    i_child->parent = i_container;
  }
  auto& children = i_container->children;
  children.insert(children.begin() + static_cast<ptrdiff_t>(i_at),
                  std::move(i_child));
}

void release(Component& o_child) {
  o_child.placed = false;
  o_child.parent.reset();
}

// The title of a tab at i_index: { title = "...", content = component }.
// Pushes nothing; gives the title and the content.
std::pair<std::string, std::shared_ptr<Component>> tabAt(
    lua_State* const o_lua, const int32_t i_index, const std::string& i_what) {
  const Fields tab(o_lua, i_index, i_what + ": a tab");
  tab.allow({"title", "content"});
  std::string title = textOf(tab, "title", 200U);
  if (title.empty()) {
    fail(std::format("{}: a tab needs a title", i_what));
  }
  if (tab.push("content") == LUA_TNIL) {
    lua_pop(o_lua, 1);
    fail(std::format("{}: a tab needs a content", i_what));
  }
  std::shared_ptr<Component> content =
      boxAt(o_lua, -1, i_what + ": content").component;
  lua_pop(o_lua, 1);
  return {std::move(title), std::move(content)};
}

// Adds the array part of the table at i_table to a new container.
void adoptArray(lua_State* const o_lua, const int32_t i_table,
                const std::shared_ptr<Component>& o_container,
                const std::string& i_what) {
  const auto count = static_cast<int64_t>(lua_rawlen(o_lua, i_table));
  for (int64_t each = 1; each <= count; ++each) {
    lua_rawgeti(o_lua, i_table, each);
    if (auto* const tabs = std::get_if<Tabs>(&o_container->node)) {
      auto [title, content] = tabAt(o_lua, -1, i_what);
      adopt(o_lua, o_container, false, std::move(content),
            o_container->children.size(), i_what);
      tabs->titles.push_back(std::move(title));
    } else {
      adopt(o_lua, o_container, false, boxAt(o_lua, -1, i_what).component,
            o_container->children.size(), i_what);
    }
    lua_pop(o_lua, 1);
  }
}

// ---- Constructors

int newText(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Text");
  fields.allow({"text", "size", "mono", "color"}, COMMON_FIELDS);
  Text text;
  text.text = textOf(fields, "text");
  if (const auto size = fields.string("size")) {
    constexpr std::array<std::string_view, TEXT_SIZE_MAX> SIZES = {
        "normal", "small", "title"};
    const auto found = std::ranges::find(SIZES, *size);
    if (found == SIZES.end()) {
      fail(std::format("Text: the size \"{}\" is not normal, small or title",
                       *size));
    }
    text.size = static_cast<TextSize>(found - SIZES.begin());
  }
  text.mono = fields.boolean("mono").value_or(false);
  if (const auto color = fields.string("color")) {
    const auto named = PaintColors::named(*color);
    if (!named) {
      fail(std::format("Text: unknown color \"{}\"", *color));
    }
    text.color = *named;
  }
  Component component;
  component.node = std::move(text);
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

int newButton(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Button");
  fields.allow({"text", "icon", "kind", "onPressed", "onReleased"},
               COMMON_FIELDS);
  Button button;
  button.text = textOf(fields, "text", 200U);
  button.icon = iconOf(fields);
  if (button.text.empty() && button.icon.empty()) {
    fail("Button needs a text or an icon");
  }
  if (const auto kind = fields.string("kind")) {
    if (*kind == "main") {
      button.look = BUTTON_LOOK_MAIN;
    } else if (*kind != "normal") {
      fail(std::format("Button: the kind \"{}\" is not normal or main", *kind));
    }
  }
  button.onPressed = optionalFunction(fields, "onPressed");
  button.onReleased = optionalFunction(fields, "onReleased");
  Component component;
  component.node = std::move(button);
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

int newToggleButton(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "ToggleButton");
  fields.allow({"text", "icon", "value", "onChanged"}, COMMON_FIELDS);
  ToggleButton toggle;
  toggle.text = textOf(fields, "text", 200U);
  toggle.icon = iconOf(fields);
  if (toggle.text.empty() && toggle.icon.empty()) {
    fail("ToggleButton needs a text or an icon");
  }
  toggle.value = fields.boolean("value").value_or(false);
  toggle.onChanged = optionalFunction(fields, "onChanged");
  Component component;
  component.node = std::move(toggle);
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

template <typename Node, const char* Name>
int newOnOff(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, Name);
  fields.allow({"text", "value", "onChanged"}, COMMON_FIELDS);
  Node node;
  node.text = textOf(fields, "text", 200U);
  node.value = fields.boolean("value").value_or(false);
  node.onChanged = optionalFunction(fields, "onChanged");
  Component component;
  component.node = std::move(node);
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

constexpr char CHECKBOX_NAME[] = "Checkbox";
constexpr char SWITCH_NAME[] = "Switch";

int newTextField(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "TextField");
  fields.allow({"value", "placeholder", "mono", "onChanged", "onEdit"},
               COMMON_FIELDS);
  TextField field;
  field.value = textOf(fields, "value");
  field.placeholder = textOf(fields, "placeholder", 200U);
  field.mono = fields.boolean("mono").value_or(false);
  field.onChanged = optionalFunction(fields, "onChanged");
  field.onEdit = optionalFunction(fields, "onEdit");
  Component component;
  component.node = std::move(field);
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

template <typename Node, const char* Name>
int newChoice(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, Name);
  fields.allow({"choices", "value", "onChanged"}, COMMON_FIELDS);
  Node node;
  if (fields.push("choices") == LUA_TNIL) {
    lua_pop(o_lua, 1);
    fail(std::format("{} needs choices", Name));
  }
  node.choices = choicesAt(o_lua, -1, Name);
  lua_pop(o_lua, 1);
  node.value = choiceValue(fields, node.choices);
  node.onChanged = optionalFunction(fields, "onChanged");
  Component component;
  component.node = std::move(node);
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

constexpr char DROPDOWN_NAME[] = "Dropdown";
constexpr char SEGMENTED_NAME[] = "SegmentedControl";

int newListRow(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "ListRow");
  fields.allow({"prefix", "text", "detail", "icon", "mono", "selected",
                "onPressed", "onDoublePressed"},
               COMMON_FIELDS, true);
  ListRow row;
  row.prefix = textOf(fields, "prefix");
  row.text = textOf(fields, "text");
  row.detail = textOf(fields, "detail");
  row.icon = iconOf(fields);
  row.mono = fields.boolean("mono").value_or(false);
  row.selected = fields.boolean("selected").value_or(false);
  row.onPressed = optionalFunction(fields, "onPressed");
  row.onDoublePressed = optionalFunction(fields, "onDoublePressed");
  Component component;
  component.node = std::move(row);
  readCommon(fields, component.common);
  const auto made = make(std::move(component));
  adoptArray(o_lua, fields.index(), made, "ListRow");
  pushBox(o_lua, made);
  return 1;
}

std::optional<double> progressAt(lua_State* const o_lua, const int32_t i_index,
                                 const char* const i_what) {
  if (lua_isnoneornil(o_lua, i_index)) {
    return std::nullopt;
  }
  if (lua_type(o_lua, i_index) != LUA_TNUMBER ||
      !std::isfinite(lua_tonumber(o_lua, i_index))) {
    fail(std::format("{}: the value is a number from 0 to 1, or nil", i_what));
  }
  return std::clamp(lua_tonumber(o_lua, i_index), 0.0, 1.0);
}

int newProgress(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Progress");
  fields.allow({"value"}, COMMON_FIELDS);
  Progress progress;
  fields.push("value");
  progress.value = progressAt(o_lua, -1, "Progress");
  lua_pop(o_lua, 1);
  Component component;
  component.node = progress;
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

int newDivider(lua_State* const o_lua) {
  Component component;
  component.node = Divider{};
  if (!lua_isnoneornil(o_lua, 1)) {
    const Fields fields(o_lua, 1, "Divider");
    fields.allow({}, COMMON_FIELDS);
    readCommon(fields, component.common);
  }
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

int newSpacer(lua_State* const o_lua) {
  Component component;
  component.node = Spacer{};
  if (!lua_isnoneornil(o_lua, 1)) {
    const Fields fields(o_lua, 1, "Spacer");
    fields.allow({"size"}, COMMON_FIELDS);
    std::get<Spacer>(component.node).size =
        sizeOf(fields, "size", MOST_WIDTH).value_or(Spacer{}.size);
    readCommon(fields, component.common);
  }
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

int newColumn(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Column");
  fields.allow({"gap"}, COMMON_FIELDS, true);
  Component component;
  component.node =
      Column{.gap = sizeOf(fields, "gap", MOST_GAP).value_or(Column{}.gap)};
  readCommon(fields, component.common);
  const auto made = make(std::move(component));
  adoptArray(o_lua, fields.index(), made, "Column");
  pushBox(o_lua, made);
  return 1;
}

int newRow(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Row");
  fields.allow({"gap", "align"}, COMMON_FIELDS, true);
  Row row;
  row.gap = sizeOf(fields, "gap", MOST_GAP).value_or(Row{}.gap);
  if (const auto align = fields.string("align")) {
    constexpr std::array<std::string_view, ROW_ALIGN_MAX> ALIGNS = {
        "start", "center", "end"};
    const auto found = std::ranges::find(ALIGNS, *align);
    if (found == ALIGNS.end()) {
      fail(std::format("Row: the align \"{}\" is not start, center or end",
                       *align));
    }
    row.align = static_cast<RowAlign>(found - ALIGNS.begin());
  }
  Component component;
  component.node = row;
  readCommon(fields, component.common);
  const auto made = make(std::move(component));
  adoptArray(o_lua, fields.index(), made, "Row");
  pushBox(o_lua, made);
  return 1;
}

int newSection(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Section");
  fields.allow({"title", "icon"}, COMMON_FIELDS, true);
  Component component;
  component.node =
      Section{.title = textOf(fields, "title", 200U), .icon = iconOf(fields)};
  readCommon(fields, component.common);
  const auto made = make(std::move(component));
  adoptArray(o_lua, fields.index(), made, "Section");
  pushBox(o_lua, made);
  return 1;
}

int newTabs(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Tabs");
  fields.allow({"value", "onChanged"}, COMMON_FIELDS, true);
  Tabs tabs;
  tabs.onChanged = optionalFunction(fields, "onChanged");
  const auto value = fields.integer("value");
  Component component;
  component.node = std::move(tabs);
  readCommon(fields, component.common);
  const auto made = make(std::move(component));
  adoptArray(o_lua, fields.index(), made, "Tabs");
  if (value) {
    if (*value < 1 || static_cast<size_t>(*value) > made->children.size()) {
      fail(std::format("Tabs: the value is a tab, from 1 to {}",
                       made->children.size()));
    }
    std::get<Tabs>(made->node).value = static_cast<uint32_t>(*value - 1);
  }
  pushBox(o_lua, made);
  return 1;
}

// ui.Slider{ min, max, step, value, onChanged }: in a card and on a page.
int newSlider(lua_State* const o_lua) {
  const Fields fields(o_lua, 1, "Slider");
  fields.allow({"min", "max", "step", "value", "onChanged"}, COMMON_FIELDS);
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
  Component component;
  component.node = slider;
  readCommon(fields, component.common);
  pushBox(o_lua, make(std::move(component)));
  return 1;
}

// ---- Methods

Component& selfAt(lua_State* const o_lua, const char* const i_method) {
  return *boxAt(o_lua, 1, i_method).component;
}

[[noreturn]] void notFor(const Component& i_component,
                         const char* const i_method) {
  fail(std::format("{} has no method {}",
                   ComponentKinds::nameOf(i_component.kind()), i_method));
}

bool booleanAt(lua_State* const o_lua, const int32_t i_index,
               const char* const i_method) {
  if (lua_type(o_lua, i_index) != LUA_TBOOLEAN) {
    fail(std::format("{} needs true or false", i_method));
  }
  return lua_toboolean(o_lua, i_index) != 0;
}

std::string textAt(lua_State* const o_lua, const int32_t i_index,
                   const char* const i_method) {
  const std::string_view text = stringAt(o_lua, i_index, i_method);
  if (text.size() > MOST_TEXT_BYTES) {
    fail(std::format("{}: the text is longer than {} bytes", i_method,
                     MOST_TEXT_BYTES));
  }
  return std::string(text);
}

int setEnabled(lua_State* const o_lua) {
  selfAt(o_lua, "setEnabled").common.enabled =
      booleanAt(o_lua, 2, "setEnabled");
  return 0;
}

int isEnabled(lua_State* const o_lua) {
  lua_pushboolean(o_lua, selfAt(o_lua, "isEnabled").common.enabled ? 1 : 0);
  return 1;
}

int setVisible(lua_State* const o_lua) {
  selfAt(o_lua, "setVisible").common.visible =
      booleanAt(o_lua, 2, "setVisible");
  return 0;
}

int isVisible(lua_State* const o_lua) {
  lua_pushboolean(o_lua, selfAt(o_lua, "isVisible").common.visible ? 1 : 0);
  return 1;
}

int setTooltip(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setTooltip");
  self.common.tooltip = lua_isnoneornil(o_lua, 2)
                            ? std::string()
                            : textAt(o_lua, 2, "setTooltip");
  return 0;
}

int parentOf(lua_State* const o_lua) {
  const auto parent = selfAt(o_lua, "parent").parent.lock();
  if (!parent) {
    lua_pushnil(o_lua);
  } else {
    pushBox(o_lua, parent);
  }
  return 1;
}

// The text of the kinds that have one.
std::string* textField(Component& o_component) {
  return std::visit(
      [](auto& o_node) -> std::string* {
        using Node = std::decay_t<decltype(o_node)>;
        if constexpr (std::is_same_v<Node, Text> ||
                      std::is_same_v<Node, Button> ||
                      std::is_same_v<Node, IconButton> ||
                      std::is_same_v<Node, ToggleButton> ||
                      std::is_same_v<Node, Checkbox> ||
                      std::is_same_v<Node, Switch> ||
                      std::is_same_v<Node, ListRow>) {
          return &o_node.text;
        } else {
          return nullptr;
        }
      },
      o_component.node);
}

int setText(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setText");
  std::string* const text = textField(self);
  if (text == nullptr) {
    notFor(self, "setText");
  }
  *text = textAt(o_lua, 2, "setText");
  return 0;
}

int getText(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "getText");
  const std::string* const text = textField(self);
  if (text == nullptr) {
    notFor(self, "getText");
  }
  lua_pushlstring(o_lua, text->data(), text->size());
  return 1;
}

int setDetail(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setDetail");
  auto* const row = std::get_if<ListRow>(&self.node);
  if (row == nullptr) {
    notFor(self, "setDetail");
  }
  row->detail = textAt(o_lua, 2, "setDetail");
  return 0;
}

int setSelected(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setSelected");
  auto* const row = std::get_if<ListRow>(&self.node);
  if (row == nullptr) {
    notFor(self, "setSelected");
  }
  row->selected = booleanAt(o_lua, 2, "setSelected");
  return 0;
}

int setTitle(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setTitle");
  auto* const section = std::get_if<Section>(&self.node);
  if (section == nullptr) {
    notFor(self, "setTitle");
  }
  section->title = textAt(o_lua, 2, "setTitle");
  return 0;
}

int setChoices(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setChoices");
  const auto apply = [o_lua](auto& o_node) {
    o_node.choices = choicesAt(o_lua, 2, "setChoices");
    if (!hasChoice(o_node.choices, o_node.value)) {
      o_node.value = o_node.choices.front().value;
    }
  };
  if (auto* const dropdown = std::get_if<Dropdown>(&self.node)) {
    apply(*dropdown);
  } else if (auto* const segments = std::get_if<SegmentedControl>(&self.node)) {
    apply(*segments);
  } else {
    notFor(self, "setChoices");
  }
  return 0;
}

// ---- The value API

void pushSliderValue(lua_State* const o_lua, const Slider& i_slider) {
  if (i_slider.whole) {
    lua_pushinteger(o_lua,
                    static_cast<lua_Integer>(std::llround(i_slider.value)));
  } else {
    lua_pushnumber(o_lua, i_slider.value);
  }
}

void pushValueOf(lua_State* const o_lua, const Component& i_self) {
  std::visit(
      [o_lua, &i_self](const auto& i_node) {
        using Node = std::decay_t<decltype(i_node)>;
        if constexpr (std::is_same_v<Node, ToggleButton> ||
                      std::is_same_v<Node, Checkbox> ||
                      std::is_same_v<Node, Switch>) {
          lua_pushboolean(o_lua, i_node.value ? 1 : 0);
        } else if constexpr (std::is_same_v<Node, Slider>) {
          pushSliderValue(o_lua, i_node);
        } else if constexpr (std::is_same_v<Node, TextField> ||
                             std::is_same_v<Node, Dropdown> ||
                             std::is_same_v<Node, SegmentedControl>) {
          lua_pushlstring(o_lua, i_node.value.data(), i_node.value.size());
        } else if constexpr (std::is_same_v<Node, Progress>) {
          if (i_node.value) {
            lua_pushnumber(o_lua, *i_node.value);
          } else {
            lua_pushnil(o_lua);
          }
        } else if constexpr (std::is_same_v<Node, Tabs>) {
          lua_pushinteger(o_lua, static_cast<lua_Integer>(i_node.value) + 1);
        } else {
          notFor(i_self, "getValue");
        }
      },
      i_self.node);
}

int getValue(lua_State* const o_lua) {
  pushValueOf(o_lua, selfAt(o_lua, "getValue"));
  return 1;
}

// setValue(value): keeps the value, made to fit, and gives it back. It does
// not call onChanged: only the user's changes do.
int setValue(lua_State* const o_lua) {
  Component& self = selfAt(o_lua, "setValue");
  std::visit(
      [o_lua, &self](auto& o_node) {
        using Node = std::decay_t<decltype(o_node)>;
        if constexpr (std::is_same_v<Node, ToggleButton> ||
                      std::is_same_v<Node, Checkbox> ||
                      std::is_same_v<Node, Switch>) {
          o_node.value = booleanAt(o_lua, 2, "setValue");
        } else if constexpr (std::is_same_v<Node, Slider>) {
          if (lua_type(o_lua, 2) != LUA_TNUMBER) {
            fail("setValue: the value must be a number");
          }
          const double raw = lua_tonumber(o_lua, 2);
          if (!std::isfinite(raw)) {
            fail("setValue: the value must be a finite number");
          }
          o_node.value = SliderGeometry::snap(o_node, raw);
        } else if constexpr (std::is_same_v<Node, TextField>) {
          o_node.value = textAt(o_lua, 2, "setValue");
        } else if constexpr (std::is_same_v<Node, Dropdown> ||
                             std::is_same_v<Node, SegmentedControl>) {
          const std::string_view value = stringAt(o_lua, 2, "setValue");
          if (!hasChoice(o_node.choices, value)) {
            fail(std::format("setValue: \"{}\" is not one of the choices",
                             value));
          }
          o_node.value = std::string(value);
        } else if constexpr (std::is_same_v<Node, Progress>) {
          o_node.value = progressAt(o_lua, 2, "setValue");
        } else if constexpr (std::is_same_v<Node, Tabs>) {
          const double tab =
              lua_type(o_lua, 2) == LUA_TNUMBER ? lua_tonumber(o_lua, 2) : 0.0;
          if (std::floor(tab) != tab || tab < 1.0 ||
              tab > static_cast<double>(self.children.size())) {
            fail(std::format("setValue: the value is a tab, from 1 to {}",
                             self.children.size()));
          }
          o_node.value = static_cast<uint32_t>(tab) - 1U;
        } else {
          notFor(self, "setValue");
        }
      },
      self.node);
  pushValueOf(o_lua, self);
  return 1;
}

// ---- Containers

// The container of a method: a component that takes children, or a page.
struct Holder {
  std::shared_ptr<Component> node;
  bool root = false;
};

Holder holderAt(lua_State* const o_lua, const char* const i_method) {
  if (const auto* const page =
          static_cast<const PageHandle*>(luaL_testudata(o_lua, 1, PAGE_TYPE))) {
    return {.node = page->root, .root = true};
  }
  const Box& box = boxAt(o_lua, 1, i_method);
  if (!ComponentKinds::isContainer(box.component->kind())) {
    notFor(*box.component, i_method);
  }
  return {.node = box.component, .root = false};
}

// Puts the argument at i_index in the holder at i_at: a component, or a tab
// for Tabs.
void insertAt(lua_State* const o_lua, const Holder& i_holder,
              const int32_t i_index, const size_t i_at,
              const char* const i_method) {
  if (auto* const tabs = std::get_if<Tabs>(&i_holder.node->node);
      tabs != nullptr && !i_holder.root) {
    auto [title, content] = tabAt(o_lua, i_index, i_method);
    adopt(o_lua, i_holder.node, false, std::move(content), i_at, i_method);
    tabs->titles.insert(tabs->titles.begin() + static_cast<ptrdiff_t>(i_at),
                        std::move(title));
    return;
  }
  adopt(o_lua, i_holder.node, i_holder.root,
        boxAt(o_lua, i_index, i_method).component, i_at, i_method);
}

// add(component): at the end. For Tabs: add{ title, content }.
int containerAdd(lua_State* const o_lua) {
  const Holder holder = holderAt(o_lua, "add");
  insertAt(o_lua, holder, 2, holder.node->children.size(), "add");
  return 0;
}

// insert(index, component): at index, from 1.
int containerInsert(lua_State* const o_lua) {
  const Holder holder = holderAt(o_lua, "insert");
  const size_t count = holder.node->children.size();
  const double index =
      lua_type(o_lua, 2) == LUA_TNUMBER ? lua_tonumber(o_lua, 2) : 0.0;
  if (std::floor(index) != index || index < 1.0 ||
      index > static_cast<double>(count + 1U)) {
    fail(std::format("insert: the index is from 1 to {}", count + 1U));
  }
  insertAt(o_lua, holder, 3, static_cast<size_t>(index) - 1U, "insert");
  return 0;
}

// remove(component): it may be placed again.
int containerRemove(lua_State* const o_lua) {
  const Holder holder = holderAt(o_lua, "remove");
  const Box& box = boxAt(o_lua, 2, "remove");
  auto& children = holder.node->children;
  const auto found = std::ranges::find(children, box.component);
  if (found == children.end()) {
    fail("remove: the component is not in it");
  }
  if (auto* const tabs = std::get_if<Tabs>(&holder.node->node);
      tabs != nullptr && !holder.root) {
    const auto at = found - children.begin();
    tabs->titles.erase(tabs->titles.begin() + at);
    if (tabs->value >= tabs->titles.size() && tabs->value > 0U) {
      tabs->value = static_cast<uint32_t>(tabs->titles.size()) - 1U;
    }
  }
  release(**found);
  children.erase(found);
  return 0;
}

int containerClear(lua_State* const o_lua) {
  const Holder holder = holderAt(o_lua, "clear");
  for (const auto& child : holder.node->children) {
    release(*child);
  }
  holder.node->children.clear();
  if (auto* const tabs = std::get_if<Tabs>(&holder.node->node);
      tabs != nullptr && !holder.root) {
    tabs->titles.clear();
    tabs->value = 0U;
  }
  return 0;
}

// children(): a list of the components, in order.
int containerChildren(lua_State* const o_lua) {
  const Holder holder = holderAt(o_lua, "children");
  const auto& children = holder.node->children;
  lua_createtable(o_lua, static_cast<int>(children.size()), 0);
  for (size_t each = 0U; each < children.size(); ++each) {
    pushBox(o_lua, children[each]);
    lua_rawseti(o_lua, -2, static_cast<lua_Integer>(each) + 1);
  }
  return 1;
}

// ---- Pages

PageHandle& pageAt(lua_State* const o_lua, const char* const i_method) {
  auto* const page =
      static_cast<PageHandle*>(luaL_testudata(o_lua, 1, PAGE_TYPE));
  if (page == nullptr || !page->root) {
    fail(std::format("{} works on a page", i_method));
  }
  return *page;
}

int pageIsShown(lua_State* const o_lua) {
  const PageHandle& page = pageAt(o_lua, "isShown");
  const PluginContext& context = Sandbox::contextOf(o_lua);
  lua_pushboolean(o_lua, context.pageAt(page.index).shown ? 1 : 0);
  return 1;
}

// page.id, then the methods of the upvalue. A logcat panel has no id.
int pageIndex(lua_State* const o_lua) {
  const PageHandle& page = pageAt(o_lua, "a field");
  if (page.index != PluginContext::LOGCAT_PANEL &&
      lua_type(o_lua, 2) == LUA_TSTRING &&
      std::string_view(lua_tostring(o_lua, 2)) == "id") {
    const std::string& id =
        Sandbox::contextOf(o_lua).registry.railPages.at(page.index).id;
    lua_pushlstring(o_lua, id.data(), id.size());
    return 1;
  }
  lua_pushvalue(o_lua, 2);
  lua_rawget(o_lua, lua_upvalueindex(1));
  return 1;
}

int collectPage(lua_State* const o_lua) {
  static_cast<PageHandle*>(lua_touserdata(o_lua, 1))->~PageHandle();
  return 0;
}

// plugin.registerRailPage{ id, title, icon, build, onShow, onHide }
int registerRailPage(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail("plugin.registerRailPage works while the plugin loads only");
  }
  const Fields fields(o_lua, 1, "registerRailPage");
  fields.allow({"id", "title", "icon", "build", "onShow", "onHide"});
  if (context.registry.railPages.size() >= ComponentBindings::MOST_PAGES) {
    fail(std::format("a plugin has at most {} rail pages",
                     ComponentBindings::MOST_PAGES));
  }
  RailPageSpec spec;
  spec.id = std::string(fields.string("id").value_or(""));
  if (!options::OptionRules::isKey(spec.id)) {
    fail(std::format(
        "registerRailPage: the id \"{}\" must be 1 to {} letters, digits, "
        "\"-\" or \"_\"",
        spec.id, options::OptionRules::MOST_KEY_BYTES));
  }
  if (std::ranges::find(context.registry.railPages, spec.id,
                        &RailPageSpec::id) !=
      context.registry.railPages.end()) {
    fail(
        std::format("registerRailPage: the id \"{}\" is there twice", spec.id));
  }
  spec.title = textOf(fields, "title", 100U);
  if (spec.title.empty()) {
    fail("registerRailPage: a page needs a title");
  }
  spec.icon = iconOf(fields);
  if (spec.icon.empty()) {
    fail("registerRailPage: a page needs an icon");
  }
  const auto build = optionalFunction(fields, "build");
  if (!build) {
    fail("registerRailPage: build must be a function");
  }
  spec.build = *build;
  spec.onShow = optionalFunction(fields, "onShow");
  spec.onHide = optionalFunction(fields, "onHide");
  context.registry.railPages.push_back(std::move(spec));
  context.pages.emplace_back();
  return 0;
}

// plugin.showRailPage(id): the window takes it after the tick.
int showRailPage(lua_State* const o_lua) {
  runningTask(o_lua, "plugin.showRailPage");
  const std::string_view id = stringAt(o_lua, 1, "plugin.showRailPage: the id");
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (std::ranges::find(context.registry.railPages, id, &RailPageSpec::id) ==
      context.registry.railPages.end()) {
    fail(std::format("plugin.showRailPage: no page has the id \"{}\"", id));
  }
  context.wantedPage = std::string(id);
  return 0;
}

// plugin.registerLogcatPanel{ build, onOpen }
int registerLogcatPanel(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  if (!context.loading) {
    fail("plugin.registerLogcatPanel works while the plugin loads only");
  }
  if (context.registry.logcatPanel) {
    fail("plugin.registerLogcatPanel works once in a plugin");
  }
  const Fields fields(o_lua, 1, "registerLogcatPanel");
  fields.allow({"build", "onOpen"});
  const auto build = optionalFunction(fields, "build");
  if (!build) {
    fail("registerLogcatPanel: build must be a function");
  }
  context.registry.logcatPanel = LogcatPanelSpec{
      .build = *build, .onOpen = optionalFunction(fields, "onOpen")};
  return 0;
}

}  // namespace

void ComponentBindings::install(lua_State* const o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  lua_newtable(o_lua);
  lua_newtable(o_lua);
  lua_pushstring(o_lua, "v");
  lua_setfield(o_lua, -2, "__mode");
  lua_setmetatable(o_lua, -2);
  context.boxesRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);

  luaL_newmetatable(o_lua, PAGE_TYPE);
  lua_pushcfunction(o_lua, collectPage);
  lua_setfield(o_lua, -2, "__gc");
  const luaL_Reg pageMethods[] = {entry<containerAdd>("add"),
                                  entry<containerInsert>("insert"),
                                  entry<containerRemove>("remove"),
                                  entry<containerClear>("clear"),
                                  entry<containerChildren>("children"),
                                  entry<pageIsShown>("isShown"),
                                  {nullptr, nullptr}};
  lua_newtable(o_lua);
  luaL_setfuncs(o_lua, pageMethods, 0);
  lua_pushcclosure(o_lua, guarded<pageIndex>, 1);
  lua_setfield(o_lua, -2, "__index");
  lua_pop(o_lua, 1);
}

void ComponentBindings::addMethods(lua_State* const o_lua,
                                   const int32_t i_methods) {
  const int32_t methods = lua_absindex(o_lua, i_methods);
  const luaL_Reg all[] = {entry<setEnabled>("setEnabled"),
                          entry<isEnabled>("isEnabled"),
                          entry<setVisible>("setVisible"),
                          entry<isVisible>("isVisible"),
                          entry<setTooltip>("setTooltip"),
                          entry<parentOf>("parent"),
                          entry<setText>("setText"),
                          entry<getText>("getText"),
                          entry<setDetail>("setDetail"),
                          entry<setSelected>("setSelected"),
                          entry<setTitle>("setTitle"),
                          entry<setChoices>("setChoices"),
                          entry<getValue>("getValue"),
                          entry<setValue>("setValue"),
                          entry<containerAdd>("add"),
                          entry<containerInsert>("insert"),
                          entry<containerRemove>("remove"),
                          entry<containerClear>("clear"),
                          entry<containerChildren>("children"),
                          {nullptr, nullptr}};
  lua_pushvalue(o_lua, methods);
  luaL_setfuncs(o_lua, all, 0);
  lua_pop(o_lua, 1);
}

void ComponentBindings::addConstructors(lua_State* const o_lua,
                                        const int32_t i_ui) {
  const int32_t ui = lua_absindex(o_lua, i_ui);
  const luaL_Reg all[] = {
      entry<newText>("Text"),
      entry<newButton>("Button"),
      entry<newToggleButton>("ToggleButton"),
      entry<newOnOff<Checkbox, CHECKBOX_NAME>>("Checkbox"),
      entry<newOnOff<Switch, SWITCH_NAME>>("Switch"),
      entry<newTextField>("TextField"),
      entry<newSlider>("Slider"),
      entry<newChoice<Dropdown, DROPDOWN_NAME>>("Dropdown"),
      entry<newChoice<SegmentedControl, SEGMENTED_NAME>>("SegmentedControl"),
      entry<newListRow>("ListRow"),
      entry<newProgress>("Progress"),
      entry<newDivider>("Divider"),
      entry<newSpacer>("Spacer"),
      entry<newColumn>("Column"),
      entry<newRow>("Row"),
      entry<newSection>("Section"),
      entry<newTabs>("Tabs"),
      {nullptr, nullptr}};
  lua_pushvalue(o_lua, ui);
  luaL_setfuncs(o_lua, all, 0);
  lua_pop(o_lua, 1);
}

void ComponentBindings::addRegister(lua_State* const o_lua,
                                    const int32_t i_plugin) {
  const int32_t plugin = lua_absindex(o_lua, i_plugin);
  lua_pushcfunction(o_lua, guarded<registerRailPage>);
  lua_setfield(o_lua, plugin, "registerRailPage");
  lua_pushcfunction(o_lua, guarded<showRailPage>);
  lua_setfield(o_lua, plugin, "showRailPage");
  lua_pushcfunction(o_lua, guarded<registerLogcatPanel>);
  lua_setfield(o_lua, plugin, "registerLogcatPanel");
}

void ComponentBindings::pushPage(lua_State* const o_lua, const size_t i_page) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  PluginContext::PageState& page = context.pageAt(i_page);
  if (page.handleRef == PluginContext::NO_REF) {
    void* const memory = lua_newuserdatauv(o_lua, sizeof(PageHandle), 0);
    auto* const handle = new (memory) PageHandle{};
    luaL_setmetatable(o_lua, PAGE_TYPE);
    handle->index = i_page;
    handle->root = page.root;
    page.handleRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
  }
  lua_rawgeti(o_lua, LUA_REGISTRYINDEX, page.handleRef);
}

int32_t ComponentBindings::pushValue(lua_State* const o_lua,
                                     const ComponentValue& i_value) {
  return std::visit(
      [o_lua](const auto& i_held) -> int32_t {
        using Held = std::decay_t<decltype(i_held)>;
        // One return: MSVC refuses code after a return that always runs.
        int32_t pushed = 1;
        if constexpr (std::is_same_v<Held, std::monostate>) {
          pushed = 0;
        } else if constexpr (std::is_same_v<Held, bool>) {
          lua_pushboolean(o_lua, i_held ? 1 : 0);
        } else if constexpr (std::is_same_v<Held, int64_t>) {
          lua_pushinteger(o_lua, static_cast<lua_Integer>(i_held));
        } else if constexpr (std::is_same_v<Held, double>) {
          lua_pushnumber(o_lua, i_held);
        } else {
          lua_pushlstring(o_lua, i_held.data(), i_held.size());
        }
        return pushed;
      },
      i_value);
}

}  // namespace iv::plugin
