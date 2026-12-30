#include <array>
#include <optional>
#include <type_traits>
#include <variant>

#include "iv/plugin/core/Component.h"

namespace iv::plugin {
namespace {

constexpr std::array<const char*, COMPONENT_KIND_MAX> NAMES = {
    "IconButton", "RotaryControl", "GridLayout",       "Custom",   "Slider",
    "Text",       "Button",        "ToggleButton",     "Checkbox", "Switch",
    "TextField",  "Dropdown",      "SegmentedControl", "ListRow",  "Progress",
    "Divider",    "Spacer",        "Column",           "Row",      "Section",
    "Tabs"};

}  // namespace

bool ComponentKinds::isFlow(const ComponentKind i_kind) {
  return i_kind == COMPONENT_KIND_SLIDER ||
         (i_kind >= COMPONENT_KIND_TEXT && i_kind < COMPONENT_KIND_MAX);
}

bool ComponentKinds::isCard(const ComponentKind i_kind) {
  return i_kind <= COMPONENT_KIND_SLIDER;
}

bool ComponentKinds::isContainer(const ComponentKind i_kind) {
  return i_kind == COMPONENT_KIND_COLUMN || i_kind == COMPONENT_KIND_ROW ||
         i_kind == COMPONENT_KIND_SECTION || i_kind == COMPONENT_KIND_TABS ||
         i_kind == COMPONENT_KIND_LIST_ROW;
}

std::optional<FunctionRef> ComponentKinds::handlerOf(
    const Component& i_component, const ComponentEventKind i_event) {
  return std::visit(
      [i_event](const auto& i_node) -> std::optional<FunctionRef> {
        using Node = std::decay_t<decltype(i_node)>;
        if constexpr (std::is_same_v<Node, Button>) {
          if (i_event == COMPONENT_EVENT_KIND_PRESSED) {
            return i_node.onPressed;
          }
          if (i_event == COMPONENT_EVENT_KIND_RELEASED) {
            return i_node.onReleased;
          }
        } else if constexpr (std::is_same_v<Node, ListRow>) {
          if (i_event == COMPONENT_EVENT_KIND_PRESSED) {
            return i_node.onPressed;
          }
          if (i_event == COMPONENT_EVENT_KIND_DOUBLE_PRESSED) {
            return i_node.onDoublePressed;
          }
        } else if constexpr (std::is_same_v<Node, TextField>) {
          if (i_event == COMPONENT_EVENT_KIND_CHANGED) {
            return i_node.onChanged;
          }
          if (i_event == COMPONENT_EVENT_KIND_EDITED) {
            return i_node.onEdit;
          }
        } else if constexpr (std::is_same_v<Node, ToggleButton> ||
                             std::is_same_v<Node, Checkbox> ||
                             std::is_same_v<Node, Switch> ||
                             std::is_same_v<Node, Slider> ||
                             std::is_same_v<Node, Dropdown> ||
                             std::is_same_v<Node, SegmentedControl> ||
                             std::is_same_v<Node, Tabs>) {
          if (i_event == COMPONENT_EVENT_KIND_CHANGED) {
            return i_node.onChanged;
          }
        }
        return std::nullopt;
      },
      i_component.node);
}

const char* ComponentKinds::nameOf(const ComponentKind i_kind) {
  return i_kind < COMPONENT_KIND_MAX ? NAMES.at(i_kind) : "?";
}

}  // namespace iv::plugin
