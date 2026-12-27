#include "ComponentsPage.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string_view>
#include <utility>

#include "iv/ui/Button.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/ColorPicker.h"
#include "iv/ui/ColorPreview.h"
#include "iv/ui/ContextMenu.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/Icons.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/MarkColor.h"
#include "iv/ui/MenuButton.h"
#include "iv/ui/Progress.h"
#include "iv/ui/SegmentedControl.h"
#include "iv/ui/SelectableText.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/StatusBar.h"
#include "iv/ui/Switch.h"
#include "iv/ui/TabBar.h"
#include "iv/ui/Text.h"
#include "iv/ui/TextField.h"
#include "iv/ui/ToggleButton.h"
#include "iv/ui/Toolbar.h"
#include "iv/ui/TreeRow.h"

namespace iv::gallery {
namespace {

constexpr std::array<std::string_view, 2> TABS = {"File Explorer",
                                                  "Filter & Bookmark"};
constexpr std::array<std::string_view, 3> KINDS = {"Positive", "Negative",
                                                   "Color"};
constexpr float FIELD_WIDTH = 260.0F;
constexpr float NARROWEST_PANEL = 180.0F;
constexpr float WIDEST_PANEL = 420.0F;
constexpr float LOWEST_RESULTS = 80.0F;
constexpr float HIGHEST_RESULTS = 320.0F;

struct Level {
  const char* name;
  std::optional<ui::MarkColor> mark;
};

// In the Graphite look only warnings and worse have a color of their own.
constexpr std::array<Level, 7> LEVELS = {{{"V", std::nullopt},
                                          {"D", std::nullopt},
                                          {"I", std::nullopt},
                                          {"W", ui::MARK_COLOR_YELLOW},
                                          {"E", ui::MARK_COLOR_RED},
                                          {"F", ui::MARK_COLOR_RED},
                                          {"S", std::nullopt}}};

// Whether every parenthesis is closed, to show a field's error.
bool balanced(const std::string_view i_pattern) {
  return std::ranges::count(i_pattern, '(') ==
         std::ranges::count(i_pattern, ')');
}

void heading(const char* const i_text, const ui::Look& i_look) {
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_4));
  ImGui::PushFont(i_look.fonts.header.font, i_look.fonts.header.size);
  ImGui::TextDisabled("%s", i_text);
  ImGui::PopFont();
}

}  // namespace

ComponentsPage::ComponentsPage()
    : m_filters{{"Gps lines", true,
                 ui::UserLook{{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE}}},
                {"tag: ^chatty$", true, std::nullopt},
                {"message: heartbeat", false, std::nullopt},
                {"pid: ^1277$ with a long summary of its conditions", true,
                 ui::UserLook{{ui::USER_HUE_PURPLE, ui::USER_SHADE_LIGHTER},
                              ui::USER_COLOR_STYLE_HIGHLIGHT}}},
      m_files{"main_000.log", "main_001.log", "main_002.log"},
      m_nodes{{"logs", 0U, true, true, false, ""},
              {".iv_cache", 1U, true, false, false, ""},
              {"2026-12", 1U, true, true, false, ""},
              {"main_000.log", 2U, false, false, true, "12 MB"},
              {"main_001.log", 2U, false, false, true, "10 MB"},
              {"notes.txt", 2U, false, false, false, "1 KB"},
              {"logcat-1733650000.log", 2U, false, false, false, "in use"},
              {"past-streaming-data", 0U, true, false, false, ""}} {
  m_levels.fill(true);
}

void ComponentsPage::draw(const ui::Look& i_look) {
  drawToolbar(i_look);

  const float middle = ImGui::GetContentRegionAvail().y - ui::STATUS_BAR_HEIGHT;
  ui::SidePanel::begin({.id = "side", .width = m_panelWidth, .height = middle},
                       i_look);
  m_tab =
      ui::TabBar::draw({.id = "tabs", .labels = TABS, .chosen = m_tab}, i_look)
          .value_or(m_tab);
  if (m_tab == 0U) {
    drawExplorer(i_look);
  } else {
    drawFilters(i_look);
    drawBookmarks(i_look);
  }
  ui::SidePanel::end();

  ImGui::SameLine(0.0F, 0.0F);
  ImGui::BeginChild("split", ImVec2(0.0F, middle));
  m_panelWidth = ui::Splitter::draw({.id = "panel",
                                     .size = m_panelWidth,
                                     .smallest = NARROWEST_PANEL,
                                     .largest = WIDEST_PANEL},
                                    i_look, m_panelSplitter)
                     .value_or(m_panelWidth);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ImGui::BeginGroup();
  const float upper =
      ImGui::GetContentRegionAvail().y - m_resultsHeight - ui::SPACING_16;
  ImGui::BeginChild("controls", ImVec2(0.0F, upper));
  drawControls(i_look);
  ImGui::EndChild();
  m_resultsHeight = ui::Splitter::draw({.id = "results",
                                        .kind = ui::SPLITTER_KIND_STACKED,
                                        .size = m_resultsHeight,
                                        .smallest = LOWEST_RESULTS,
                                        .largest = HIGHEST_RESULTS,
                                        .sizesNext = true},
                                       i_look, m_resultsSplitter)
                        .value_or(m_resultsHeight);
  ImGui::BeginChild("empty", ImVec2(0.0F, 0.0F));
  ui::EmptyState::draw({.message = "No search yet", .action = "Search"},
                       i_look);
  ImGui::EndChild();
  ImGui::EndGroup();
  ImGui::EndChild();

  drawStatus(i_look);
  drawDialog(i_look);
  drawMenu(i_look);
}

void ComponentsPage::drawExplorer(const ui::Look& i_look) {
  const float right = ImGui::GetCursorScreenPos().x +
                      ImGui::GetContentRegionAvail().x - ui::SPACING_8;
  ui::SidePanel::header("", i_look, [&] {
    const float top = ImGui::GetCursorScreenPos().y;
    ui::Button::draw({.id = "folder",
                      .icon = ui::ICON_FOLDER_OPEN,
                      .tooltip = "Open folder"},
                     i_look);
    ImGui::SameLine(0.0F, ui::SPACING_8);
    ui::Button::draw(
        {.id = "open", .label = "Open 2", .kind = ui::BUTTON_KIND_PRIMARY},
        i_look);
    ImGui::SameLine(0.0F, ui::SPACING_8);
    ui::Button::draw({.id = "save", .icon = ui::ICON_SAVE}, i_look);
    ImGui::SetCursorScreenPos(ImVec2(right - 56.0F, top));
    ui::Button::draw({.id = "delete",
                      .icon = ui::ICON_TRASH_2,
                      .label = "2",
                      .width = 56.0F},
                     i_look);
  });
  const float files =
      ui::CONTROL_HEIGHT * (static_cast<float>(m_files.size()) + 1.0F) +
      ui::SPACING_8;
  ImGui::BeginChild("tree",
                    ImVec2(0.0F, ImGui::GetContentRegionAvail().y - files));
  // Children of a folder that is closed are not drawn.
  uint32_t hiddenBelow = UINT32_MAX;
  for (size_t i = 0U; i < m_nodes.size(); ++i) {
    Node& node = m_nodes[i];
    if (node.depth > hiddenBelow) {
      continue;
    }
    hiddenBelow = node.folder && !node.expanded ? node.depth : UINT32_MAX;
    const std::string id = std::format("node{}", i);
    const ui::TreeRowResult result =
        ui::TreeRow::draw({.id = id.c_str(),
                           .label = node.name,
                           .kind = node.folder ? ui::TREE_ROW_KIND_FOLDER
                                               : ui::TREE_ROW_KIND_FILE,
                           .depth = node.depth,
                           .expanded = node.expanded,
                           .checked = node.checked,
                           .note = node.size,
                           .selected = i == m_selected,
                           .disabled = node.size == "in use"},
                          i_look);
    m_selected = result.clicked ? i : m_selected;
    if (result.expandToggled || (result.opened && node.folder)) {
      node.expanded = !node.expanded;
    }
    if (result.toggled) {
      node.checked = !node.checked;
    }
  }
  ImGui::EndChild();
  drawFiles(i_look);
}

void ComponentsPage::drawToolbar(const ui::Look& i_look) {
  ui::Toolbar::begin("toolbar", i_look);
  ui::Button::draw(
      {.id = "open", .icon = ui::ICON_FOLDER_OPEN, .label = "Open file"},
      i_look);
  ImGui::SameLine();
  if (ui::Button::draw(
          {.id = "add", .icon = ui::ICON_PLUS, .label = "Add filter"},
          i_look)) {
    m_dialog = true;
  }
  ImGui::SameLine();
  ui::Button::draw(
      {.id = "apply", .label = "Apply", .kind = ui::BUTTON_KIND_PRIMARY},
      i_look);
  ImGui::SameLine();
  ui::Button::draw({.id = "find",
                    .icon = ui::ICON_SEARCH,
                    .tooltip = "Search the shown lines"},
                   i_look);
  ImGui::SameLine();
  ui::Button::draw({.id = "save", .label = "Save", .disabled = true}, i_look);
  ui::Toolbar::end();
}

void ComponentsPage::drawFilters(const ui::Look& i_look) {
  const bool all = std::ranges::all_of(m_filters, &Filter::on);
  ui::SidePanel::header("Filters", i_look, [this, all, &i_look] {
    if (ui::Checkbox::draw({.id = "all", .label = "all", .checked = all},
                           i_look)) {
      for (Filter& filter : m_filters) {
        filter.on = !all;
      }
    }
    ImGui::SameLine();
    ui::Button::draw({.id = "apply-filters",
                      .label = "Apply",
                      .kind = ui::BUTTON_KIND_PRIMARY},
                     i_look);
  });

  std::optional<size_t> removed;
  for (size_t i = 0U; i < m_filters.size(); ++i) {
    Filter& filter = m_filters[i];
    const std::string id = std::format("filter{}", i);
    const ui::ListRowResult result =
        ui::ListRow::draw({.id = id.c_str(),
                           .label = filter.name,
                           .checked = filter.on,
                           .sign = filter.look ? "+" : "-",
                           .look = filter.look,
                           .selected = i == m_selected,
                           .removable = i == m_selected,
                           .editable = i == m_selected},
                          i_look);
    if (result.toggled) {
      filter.on = !filter.on;
    }
    if (result.clicked) {
      m_selected = i;
    }
    if (result.opened || result.edited) {
      m_dialog = true;
    }
    if (result.removed) {
      removed = i;
    }
  }
  if (removed) {
    m_filters.erase(m_filters.begin() + static_cast<std::ptrdiff_t>(*removed));
  }
}

void ComponentsPage::drawFiles(const ui::Look& i_look) {
  ui::SidePanel::header("Files, in time order", i_look);
  for (size_t i = 0U; i < m_files.size(); ++i) {
    const std::string id = std::format("file{}", i);
    const ui::ListRowResult result =
        ui::ListRow::draw({.id = id.c_str(),
                           .label = m_files[i],
                           .note = i == 1U ? "could not be read" : "",
                           .noteWrong = i == 1U,
                           .movable = true},
                          i_look);
    if (result.movedUp && i > 0U) {
      std::swap(m_files[i], m_files[i - 1U]);
    }
    if (result.movedDown && i + 1U < m_files.size()) {
      std::swap(m_files[i], m_files[i + 1U]);
    }
  }
}

void ComponentsPage::drawBookmarks(const ui::Look& i_look) {
  ui::SidePanel::header("Bookmarks", i_look);
  ui::ListRow::draw({.id = "shown",
                     .label = "MNLD: sample warning message",
                     .prefix = "4,007",
                     .monospace = true,
                     .removable = true},
                    i_look);
  ui::ListRow::draw({.id = "hidden",
                     .label = "HeatmapThread: one the filters hide",
                     .prefix = "3,112",
                     .monospace = true,
                     .disabled = true,
                     .removable = true},
                    i_look);
}

void ComponentsPage::drawControls(const ui::Look& i_look) {
  heading("Level buttons and match case", i_look);
  for (size_t i = 0U; i < LEVELS.size(); ++i) {
    const Level& level = LEVELS.at(i);
    if (ui::ToggleButton::draw({.id = level.name,
                                .label = level.name,
                                .on = m_levels.at(i),
                                .mark = level.mark},
                               i_look)) {
      m_levels.at(i) = !m_levels.at(i);
    }
    ImGui::SameLine(0.0F, ui::SPACING_2);
  }
  ImGui::SameLine(0.0F, ui::SPACING_16);
  if (ui::ToggleButton::draw({.id = "case",
                              .label = ui::ICON_CASE_SENSITIVE,
                              .on = m_matchCase,
                              .tooltip = "Match case"},
                             i_look)) {
    m_matchCase = !m_matchCase;
  }
  ImGui::SameLine(0.0F, ui::SPACING_16);
  if (ui::Switch::draw({.id = "plugin-on",
                        .label = "Plugin on",
                        .on = m_pluginOn,
                        .tooltip = "Turns the plugin on or off"},
                       i_look)) {
    m_pluginOn = !m_pluginOn;
  }

  drawDevices(i_look);

  heading("Text: ordinary, dim, wrong, and in the log's font", i_look);
  ui::Text::draw({.text = "A label"}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::Text::draw({.text = "a note", .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::Text::draw({.text = "what went wrong", .kind = ui::TEXT_KIND_ERROR},
                 i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::Text::draw({.text = "mnld_main_thread: n=2", .monospace = true}, i_look);

  heading("Filter kind, color and style, with the Text box", i_look);
  m_kind = ui::SegmentedControl::draw(
               {.id = "kind", .labels = KINDS, .chosen = m_kind}, i_look)
               .value_or(m_kind);
  ImGui::SameLine(0.0F, ui::SPACING_24);
  m_color = ui::ColorPicker::draw({.id = "color", .chosen = m_color}, i_look)
                .value_or(m_color);
  constexpr std::array<std::string_view, ui::USER_COLOR_STYLE_MAX> STYLES = {
      "Color", "Highlight"};
  m_style = ui::SegmentedControl::draw(
                {.id = "style", .labels = STYLES, .chosen = m_style}, i_look)
                .value_or(m_style);
  ImGui::SameLine(0.0F, ui::SPACING_12);
  ui::ColorPreview::draw(
      {.look = ui::UserLook{m_color, static_cast<ui::UserColorStyle>(m_style)}},
      i_look);
  drawFields(i_look);
}

void ComponentsPage::drawDevices(const ui::Look& i_look) {
  heading("Dropdown with a prefix, and a toggle that cannot be pressed",
          i_look);
  constexpr std::array<ui::DropdownOption, 3> DEVICES = {
      ui::DropdownOption{.label = "R5CT4021ABC"},
      ui::DropdownOption{.label = "emulator-5554"},
      ui::DropdownOption{.label = "HT7A1C902112",
                         .note = "allow this computer on the device",
                         .disabled = true}};
  m_device = ui::Dropdown::draw({.id = "device",
                                 .prefix = "Device:",
                                 .label = DEVICES.at(m_device).label,
                                 .options = DEVICES,
                                 .chosen = m_device,
                                 .monospace = true},
                                i_look)
                 .value_or(m_device);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Dropdown::draw({.id = "none",
                      .prefix = "Device:",
                      .label = "adb not reachable",
                      .empty = "No devices connected",
                      .wrong = true},
                     i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Button::draw(
      {.id = "start", .icon = ui::ICON_PLAY, .label = "Start", .width = 72.0F},
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::Button::draw(
      {.id = "stop", .icon = ui::ICON_SQUARE, .label = "Stop", .width = 72.0F},
      i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::ToggleButton::draw(
      {.id = "pause", .label = ui::ICON_PAUSE, .disabled = true}, i_look);

  heading("A title to select, in a mark color, and a menu with a panel",
          i_look);
  ui::SelectableText::draw({.id = "title",
                            .text = "AAOS-48213",
                            .width = 160.0F,
                            .oneLine = true,
                            .strong = true,
                            .mark = ui::MARK_COLOR_BLUE},
                           i_look);
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::MenuButton::draw({.id = "view", .label = "View"}, i_look, [&i_look] {
    ui::Text::draw({.text = "Settings", .kind = ui::TEXT_KIND_HEADER}, i_look);
    return ui::Button::draw({.id = "done", .label = "Done"}, i_look);
  });
  ImGui::SameLine(0.0F, ui::SPACING_8);
  ui::MenuButton::draw({.id = "view-off",
                        .label = "View",
                        .disabled = true,
                        .tooltip = "This page has no view settings"},
                       i_look, {});
}

void ComponentsPage::drawFields(const ui::Look& i_look) {
  heading("Text fields: a quick filter, and a pattern with an error", i_look);
  m_tag = ui::TextField::draw({.id = "tag",
                               .value = m_tag,
                               .hint = "Tag",
                               .width = FIELD_WIDTH,
                               .monospace = true},
                              i_look)
              .changed.value_or(m_tag);
  ImGui::SameLine();
  const std::string_view error =
      balanced(m_pattern) ? "" : "Invalid pattern: missing )";
  m_pattern = ui::TextField::draw({.id = "pattern",
                                   .value = m_pattern,
                                   .hint = "Search",
                                   .error = error,
                                   .width = FIELD_WIDTH,
                                   .monospace = true},
                                  i_look)
                  .changed.value_or(m_pattern);

  heading("Dialog and progress", i_look);
  if (ui::Button::draw(
          {.id = "edit", .icon = ui::ICON_PENCIL, .label = "Edit filter"},
          i_look)) {
    m_dialog = true;
  }
  ImGui::SameLine(0.0F, ui::SPACING_16);
  if (ui::Button::draw({.id = "menu", .label = "Menu"}, i_look)) {
    m_menu = true;
  }
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::Progress::draw({.done = 0.62}, i_look);
}

void ComponentsPage::drawMenu(const ui::Look& i_look) {
  constexpr std::array<ui::MenuItem, 3> ITEMS = {
      ui::MenuItem{.label = "Copy 1 line", .shortcut = "⌘C"},
      ui::MenuItem{.label = "Bookmark line", .separated = true},
      ui::MenuItem{.label = "Already bookmarked", .disabled = true}};
  ui::ContextMenu::draw(
      {.id = "menu", .open = std::exchange(m_menu, false), .items = ITEMS},
      i_look);
}

void ComponentsPage::drawStatus(const ui::Look& i_look) const {
  ui::StatusBar::begin("status", i_look);
  ui::StatusBar::dot(ui::MARK_COLOR_GREEN, i_look);
  ui::StatusBar::text("Streaming", i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::StatusBar::marked("View paused", ui::MARK_COLOR_YELLOW, i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::StatusBar::text(std::format("{} files", m_files.size()), i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::StatusBar::text("4,318 lines", i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::StatusBar::text("4,062 shown", i_look);
  ImGui::SameLine(0.0F, ui::SPACING_16);
  ui::StatusBar::text("Loading 62%", i_look);
  ImGui::SameLine();
  ui::Progress::draw(
      {.done = 0.62, .width = 120.0F, .height = ImGui::GetFontSize()}, i_look);
  ui::StatusBar::end();
}

void ComponentsPage::drawDialog(const ui::Look& i_look) {
  const ui::DialogResult dialog = ui::Dialog::begin(
      {.id = "filter", .title = "Edit filter", .open = m_dialog}, i_look);
  if (!dialog.visible) {
    return;
  }
  m_name = ui::TextField::draw({.id = "name",
                                .value = m_name,
                                .hint = "Name, or leave empty for a summary"},
                               i_look)
               .changed.value_or(m_name);
  m_tag = ui::TextField::draw(
              {.id = "dtag", .value = m_tag, .hint = "Tag", .monospace = true},
              i_look)
              .changed.value_or(m_tag);
  m_message = ui::TextField::draw({.id = "dmessage",
                                   .value = m_message,
                                   .hint = "Message",
                                   .monospace = true},
                                  i_look)
                  .changed.value_or(m_message);
  m_kind = ui::SegmentedControl::draw(
               {.id = "dkind", .labels = KINDS, .chosen = m_kind}, i_look)
               .value_or(m_kind);
  m_color = ui::ColorPicker::draw({.id = "dcolor", .chosen = m_color}, i_look)
                .value_or(m_color);
  bool close = dialog.dismissed;
  close =
      ui::Button::draw({.id = "cancel", .label = "Cancel"}, i_look) || close;
  ImGui::SameLine();
  close = ui::Button::draw(
              {.id = "ok", .label = "Save", .kind = ui::BUTTON_KIND_PRIMARY},
              i_look) ||
          close;
  if (close) {
    m_dialog = false;
  }
  ui::Dialog::end();
}

}  // namespace iv::gallery
