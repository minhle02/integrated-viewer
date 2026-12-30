#include "iv/plugin/ui/ComponentPainter.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "PanelPaint.h"
#include "iv/plugin/core/SliderGeometry.h"
#include "iv/ui/Button.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/Progress.h"
#include "iv/ui/SegmentedControl.h"
#include "iv/ui/Switch.h"
#include "iv/ui/TabBar.h"
#include "iv/ui/TextField.h"
#include "iv/ui/Theme.h"
#include "iv/ui/ToggleButton.h"
#include "iv/ui/Tokens.h"
#include "iv/ui/Tooltip.h"

namespace iv::plugin {
namespace {

// The widths of controls with no width of their own, in a Row or alone.
constexpr float FIELD_WIDTH = 240.0F;
constexpr float DROPDOWN_WIDTH = 200.0F;
constexpr float PROGRESS_WIDTH = 200.0F;
constexpr float SLIDER_WIDTH = 240.0F;
// The most children of a Row that are drawn: a table has a column for each.
constexpr int32_t MOST_ROW_CELLS = 64;
constexpr float TITLE_SCALE = 1.3F;
constexpr float SMALL_SCALE = 0.85F;
constexpr float DIVIDER_ROOM = 8.0F;

class Painter {
 public:
  Painter(const ui::Look& i_look, ComponentPainterMemory& o_memory,
          const bool i_enabled)
      : m_look(i_look), m_memory(o_memory), m_disabled(i_enabled ? 0U : 1U) {}

  std::vector<ComponentEvent> take() { return std::move(m_events); }

  void column(const Component& i_column, const float i_gap) {
    bool first = true;
    for (const auto& child : i_column.children) {
      if (!child->common.visible) {
        continue;
      }
      if (!first && i_gap > 0.0F) {
        ImGui::Dummy(ImVec2(0.0F, i_gap));
      }
      first = false;
      node(child);
    }
  }

  // One component, with its id, its grey look and its tooltip.
  void node(const std::shared_ptr<Component>& i_component) {
    const Component& component = *i_component;
    ImGui::PushID(&component);
    const bool disabled = !component.common.enabled;
    if (disabled) {
      ImGui::BeginDisabled();
      ++m_disabled;
    }
    ImGui::BeginGroup();
    std::visit([this, &i_component](
                   const auto& i_node) { paint(i_component, i_node); },
               component.node);
    ImGui::EndGroup();
    m_memory.heights[&component] = ImGui::GetItemRectSize().y;
    if (!component.common.tooltip.empty()) {
      ui::Tooltip::show(component.common.tooltip);
    }
    if (disabled) {
      ImGui::EndDisabled();
      --m_disabled;
    }
    ImGui::PopID();
  }

 private:
  void add(const std::shared_ptr<Component>& i_component,
           const ComponentEventKind i_kind, ComponentValue i_value = {}) {
    m_events.push_back({.component = i_component,
                        .kind = i_kind,
                        .value = std::move(i_value)});
  }

  float widthOr(const Component& i_component, const float i_fallback) const {
    if (i_component.common.width) {
      return *i_component.common.width;
    }
    // A child that grows in a Row has the width of its cell.
    return i_component.common.grow ? ImGui::GetContentRegionAvail().x
                                   : i_fallback;
  }

  ui::FontRef fontOf(const Text& i_text) const {
    ui::FontRef font = i_text.mono ? m_look.fonts.log : m_look.fonts.text;
    if (i_text.size == TEXT_SIZE_TITLE) {
      font = {m_look.fonts.header.font, m_look.fonts.text.size * TITLE_SCALE};
    } else if (i_text.size == TEXT_SIZE_SMALL) {
      font.size *= SMALL_SCALE;
    }
    return font;
  }

  uint32_t colorOf(const PaintColor i_color) const {
    return PanelPaint::paint({.list = nullptr, .look = m_look, .alpha = 1.0F},
                             i_color);
  }

  // ---- Each kind

  void paint(const std::shared_ptr<Component>& /*i_self*/, const Text& i_text) {
    const ui::FontRef font = fontOf(i_text);
    ImGui::PushFont(font.font, font.size);
    ImGui::PushStyleColor(ImGuiCol_Text, colorOf(i_text.color));
    // In a cell of a table that fits its content, wrapping would make the
    // cell as narrow as one letter.
    ImGui::PushTextWrapPos(m_fittedCells > 0U ? -1.0F : 0.0F);
    ImGui::TextUnformatted(i_text.text.data(),
                           i_text.text.data() + i_text.text.size());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }

  void paint(const std::shared_ptr<Component>& i_self, const Button& i_button) {
    ui::Button::draw(
        {.id = "button",
         .icon = i_button.icon,
         .label = i_button.text,
         .kind = i_button.look == BUTTON_LOOK_MAIN ? ui::BUTTON_KIND_PRIMARY
                                                   : ui::BUTTON_KIND_NORMAL,
         .disabled = m_disabled > 0U,
         .width = widthOr(*i_self, 0.0F)},
        m_look);
    if (ImGui::IsItemActivated()) {
      add(i_self, COMPONENT_EVENT_KIND_PRESSED);
    }
    if (ImGui::IsItemDeactivated()) {
      add(i_self, COMPONENT_EVENT_KIND_RELEASED);
    }
  }

  static std::string labelOf(const std::string& i_icon,
                             const std::string& i_text) {
    if (i_icon.empty()) {
      return i_text;
    }
    return i_text.empty() ? i_icon : i_icon + " " + i_text;
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const ToggleButton& i_toggle) {
    const std::string label = labelOf(i_toggle.icon, i_toggle.text);
    if (ui::ToggleButton::draw({.id = "toggle",
                                .label = label,
                                .on = i_toggle.value,
                                .disabled = m_disabled > 0U},
                               m_look)) {
      i_toggle.value = !i_toggle.value;
      add(i_self, COMPONENT_EVENT_KIND_CHANGED, i_toggle.value);
    }
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const Checkbox& i_check) {
    if (ui::Checkbox::draw(
            {.id = "check", .label = i_check.text, .checked = i_check.value},
            m_look)) {
      i_check.value = !i_check.value;
      add(i_self, COMPONENT_EVENT_KIND_CHANGED, i_check.value);
    }
  }

  void paint(const std::shared_ptr<Component>& i_self, const Switch& i_switch) {
    if (ui::Switch::draw(
            {.id = "switch", .label = i_switch.text, .on = i_switch.value},
            m_look)) {
      i_switch.value = !i_switch.value;
      add(i_self, COMPONENT_EVENT_KIND_CHANGED, i_switch.value);
    }
  }

  void paint(const std::shared_ptr<Component>& i_self, const Slider& i_slider) {
    ImGui::SetNextItemWidth(widthOr(*i_self, SLIDER_WIDTH));
    double value = i_slider.value;
    const char* const format = i_slider.whole ? "%.0f" : "%.3g";
    if (ImGui::SliderScalar("##slider", ImGuiDataType_Double, &value,
                            &i_slider.min, &i_slider.max, format)) {
      const double snapped = SliderGeometry::snap(i_slider, value);
      if (snapped != i_slider.value) {
        i_slider.value = snapped;
        if (i_slider.whole) {
          add(i_self, COMPONENT_EVENT_KIND_CHANGED,
              static_cast<int64_t>(std::llround(snapped)));
        } else {
          add(i_self, COMPONENT_EVENT_KIND_CHANGED, snapped);
        }
      }
    }
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const TextField& i_field) {
    const Component* const key = i_self.get();
    const auto draft = m_memory.drafts.find(key);
    const std::string& shown =
        draft != m_memory.drafts.end() ? draft->second : i_field.value;
    const ui::TextFieldResult result =
        ui::TextField::draw({.id = "field",
                             .value = shown,
                             .hint = i_field.placeholder,
                             .width = widthOr(*i_self, FIELD_WIDTH),
                             .monospace = i_field.mono},
                            m_look);
    if (result.changed) {
      m_memory.drafts[key] = *result.changed;
      add(i_self, COMPONENT_EVENT_KIND_EDITED, *result.changed);
    }
    if (result.left) {
      const auto kept = m_memory.drafts.find(key);
      if (kept != m_memory.drafts.end()) {
        if (kept->second != i_field.value) {
          i_field.value = kept->second;
          add(i_self, COMPONENT_EVENT_KIND_CHANGED, i_field.value);
        }
        m_memory.drafts.erase(kept);
      }
    }
  }

  template <typename Choices>
  std::optional<size_t> chosenOf(const Choices& i_node) const {
    for (size_t each = 0U; each < i_node.choices.size(); ++each) {
      if (i_node.choices[each].value == i_node.value) {
        return each;
      }
    }
    return std::nullopt;
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const Dropdown& i_dropdown) {
    std::vector<ui::DropdownOption> options;
    options.reserve(i_dropdown.choices.size());
    for (const auto& choice : i_dropdown.choices) {
      options.push_back({.label = choice.label});
    }
    const std::optional<size_t> chosen = chosenOf(i_dropdown);
    const std::string_view label =
        chosen ? std::string_view(i_dropdown.choices[*chosen].label)
               : std::string_view(i_dropdown.value);
    const float width = widthOr(*i_self, DROPDOWN_WIDTH);
    if (const auto picked = ui::Dropdown::draw({.id = "dropdown",
                                                .label = label,
                                                .options = options,
                                                .chosen = chosen,
                                                .width = width,
                                                .listWidth = width,
                                                .disabled = m_disabled > 0U},
                                               m_look);
        picked && picked != chosen) {
      i_dropdown.value = i_dropdown.choices[*picked].value;
      add(i_self, COMPONENT_EVENT_KIND_CHANGED, i_dropdown.value);
    }
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const SegmentedControl& i_segments) {
    std::vector<std::string_view> labels;
    labels.reserve(i_segments.choices.size());
    for (const auto& choice : i_segments.choices) {
      labels.emplace_back(choice.label);
    }
    const auto chosen =
        static_cast<uint32_t>(chosenOf(i_segments).value_or(0U));
    if (const auto picked = ui::SegmentedControl::draw(
            {.id = "segments", .labels = labels, .chosen = chosen}, m_look)) {
      i_segments.value = i_segments.choices[*picked].value;
      add(i_self, COMPONENT_EVENT_KIND_CHANGED, i_segments.value);
    }
  }

  void paint(const std::shared_ptr<Component>& i_self, const ListRow& i_row) {
    const bool cells = std::ranges::any_of(
        i_self->children,
        [](const auto& i_child) { return i_child->common.visible; });
    if (!cells) {
      listRow(i_self, i_row);
      return;
    }
    // The row takes the free width, its children their own at its right.
    if (!ImGui::BeginTable("row", 2, ImGuiTableFlags_NoPadOuterX)) {
      return;
    }
    ImGui::TableSetupColumn("row", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("cells", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableNextColumn();
    listRow(i_self, i_row);
    ImGui::TableNextColumn();
    ++m_fittedCells;
    rowCells(*i_self, ui::SPACING_4, ROW_ALIGN_CENTER);
    --m_fittedCells;
    ImGui::EndTable();
  }

  void listRow(const std::shared_ptr<Component>& i_self, const ListRow& i_row) {
    const ui::ListRowResult result =
        ui::ListRow::draw({.id = "list-row",
                           .label = i_row.text,
                           .sign = i_row.icon,
                           .prefix = i_row.prefix,
                           .note = i_row.detail,
                           .selected = i_row.selected,
                           .monospace = i_row.mono,
                           .disabled = m_disabled > 0U},
                          m_look);
    if (result.clicked) {
      add(i_self, COMPONENT_EVENT_KIND_PRESSED);
    }
    if (result.opened) {
      add(i_self, COMPONENT_EVENT_KIND_DOUBLE_PRESSED);
    }
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const Progress& i_progress) {
    // None: busy, a bar that fills again and again.
    const double done =
        i_progress.value ? *i_progress.value : std::fmod(ImGui::GetTime(), 1.0);
    ui::Progress::draw(
        {.done = done, .width = widthOr(*i_self, PROGRESS_WIDTH)}, m_look);
  }

  void paint(const std::shared_ptr<Component>& /*i_self*/,
             const Divider& /*i_divider*/) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
    const float y = std::floor(at.y + (DIVIDER_ROOM * 0.5F));
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(at.x, y), ImVec2(at.x + width, y + 1.0F),
        ui::Theme::packed(
            ui::Theme::color(m_look.theme, ui::COLOR_TOKEN_LINE)));
    ImGui::Dummy(ImVec2(width, DIVIDER_ROOM));
  }

  void paint(const std::shared_ptr<Component>& i_self, const Spacer& i_spacer) {
    const float size = std::max(1.0F, i_spacer.size);
    ImGui::Dummy(ImVec2(i_self->common.grow ? 1.0F : size, size));
  }

  void paint(const std::shared_ptr<Component>& i_self, const Column& i_column) {
    column(*i_self, i_column.gap);
  }

  void paint(const std::shared_ptr<Component>& i_self, const Row& i_row) {
    rowCells(*i_self, i_row.gap, i_row.align);
  }

  // The children across, in a table of one row: a column for each, so that
  // Dear ImGui measures them and a child that grows takes the free width.
  void rowCells(const Component& i_row, const float i_gap,
                const RowAlign i_align) {
    std::vector<const std::shared_ptr<Component>*> cells;
    for (const auto& child : i_row.children) {
      if (child->common.visible &&
          std::cmp_less(cells.size(), MOST_ROW_CELLS)) {
        cells.push_back(&child);
      }
    }
    if (cells.empty()) {
      return;
    }
    // The tallest cell of the last frame: the others go in its middle or at
    // its end.
    float tallest = 0.0F;
    for (const auto* const cell : cells) {
      const auto found = m_memory.heights.find(cell->get());
      if (found != m_memory.heights.end()) {
        tallest = std::max(tallest, found->second);
      }
    }
    const auto shiftOf = [&](const Component& i_cell) {
      const auto found = m_memory.heights.find(&i_cell);
      if (i_align == ROW_ALIGN_START || found == m_memory.heights.end()) {
        return 0.0F;
      }
      const float free = tallest - found->second;
      return std::floor(i_align == ROW_ALIGN_CENTER ? free * 0.5F : free);
    };
    // With no child that grows, each takes its own width, one after another.
    // A table in a cell that fits its content would take all the width.
    const bool grows = std::ranges::any_of(
        cells, [](const auto* const i_cell) { return (*i_cell)->common.grow; });
    if (!grows) {
      const float top = ImGui::GetCursorPosY();
      for (size_t each = 0U; each < cells.size(); ++each) {
        if (each > 0U) {
          ImGui::SameLine(0.0F, i_gap);
        }
        ImGui::SetCursorPosY(top + shiftOf(**cells[each]));
        node(*cells[each]);
      }
      return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(i_gap * 0.5F, 0.0F));
    if (ImGui::BeginTable("cells", static_cast<int32_t>(cells.size()),
                          ImGuiTableFlags_NoPadOuterX)) {
      for (size_t each = 0U; each < cells.size(); ++each) {
        const Component& cell = **cells[each];
        ImGui::PushID(static_cast<int32_t>(each));
        if (cell.common.grow) {
          ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        } else if (cell.common.width) {
          ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed,
                                  *cell.common.width);
        } else {
          ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
        }
        ImGui::PopID();
      }
      for (const auto* const cell : cells) {
        ImGui::TableNextColumn();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + shiftOf(**cell));
        const bool fitted = !(*cell)->common.grow;
        m_fittedCells += fitted ? 1U : 0U;
        node(*cell);
        m_fittedCells -= fitted ? 1U : 0U;
      }
      ImGui::EndTable();
    }
    ImGui::PopStyleVar();
  }

  void paint(const std::shared_ptr<Component>& i_self,
             const Section& i_section) {
    const std::string title = labelOf(i_section.icon, i_section.title);
    if (!title.empty()) {
      ImGui::PushFont(m_look.fonts.header.font, m_look.fonts.text.size);
      ImGui::TextUnformatted(title.data(), title.data() + title.size());
      ImGui::PopFont();
      ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
    }
    column(*i_self, ui::SPACING_8);
  }

  void paint(const std::shared_ptr<Component>& i_self, const Tabs& i_tabs) {
    if (i_self->children.empty()) {
      return;
    }
    std::vector<std::string_view> labels(i_tabs.titles.begin(),
                                         i_tabs.titles.end());
    i_tabs.value =
        std::min(i_tabs.value, static_cast<uint32_t>(labels.size()) - 1U);
    if (const auto picked = ui::TabBar::draw(
            {.id = "tabs", .labels = labels, .chosen = i_tabs.value}, m_look)) {
      i_tabs.value = *picked;
      add(i_self, COMPONENT_EVENT_KIND_CHANGED,
          static_cast<int64_t>(*picked) + 1);
    }
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
    const auto& shown = i_self->children.at(i_tabs.value);
    if (shown->common.visible) {
      node(shown);
    }
  }

  // The kinds of a card: a page refuses them, so a tree has none.
  template <typename Node>
  void paint(const std::shared_ptr<Component>& /*i_self*/,
             const Node& /*i_node*/) {}

  const ui::Look& m_look;
  ComponentPainterMemory& m_memory;
  std::vector<ComponentEvent> m_events;
  // How deep the painter is in cells that fit their content.
  uint32_t m_fittedCells = 0U;
  // How deep it is in components that are not enabled. The kit's controls
  // that can say so are drawn grey.
  uint32_t m_disabled = 0U;
};

}  // namespace

std::vector<ComponentEvent> ComponentPainter::draw(
    const Component& i_root, const ui::Look& i_look, const bool i_enabled,
    ComponentPainterMemory& o_memory) {
  Painter painter(i_look, o_memory, i_enabled);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  if (!i_enabled) {
    ImGui::BeginDisabled();
  }
  const auto* const column = std::get_if<Column>(&i_root.node);
  painter.column(i_root, column != nullptr ? column->gap : ui::SPACING_8);
  if (!i_enabled) {
    ImGui::EndDisabled();
  }
  ImGui::PopStyleVar();
  return painter.take();
}

}  // namespace iv::plugin
