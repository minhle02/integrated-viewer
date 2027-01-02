#include "iv/settingspage/ui/SettingsPageView.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <ctime>
#include <format>
#include <optional>
#include <string_view>
#include <vector>

#include "iv/options/OptionRules.h"
#include "iv/options/OptionSearch.h"
#include "iv/ui/Button.h"
#include "iv/ui/Checkbox.h"
#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Switch.h"
#include "iv/ui/Text.h"
#include "iv/ui/TextField.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Tooltip.h"

namespace iv::settingspage {
namespace {

using options::OptionEntry;
using options::OptionId;
using options::OptionPart;
using options::OptionRules;
using options::OptionSpec;
using options::PartMatch;

constexpr const char* EXTENSIONS_ID = "extensions";
constexpr const char* CONFIGURATION_ID = "configuration";
constexpr std::string_view CONFIGURATION_TITLE = "Configuration";
// What the search finds the section by.
constexpr std::string_view CONFIGURATION_WORDS = "configuration export import";
constexpr float TREE_WIDTH = 220.0F;
constexpr float LIST_WIDTH = 820.0F;  // the most that the options take
constexpr float SEARCH_WIDTH = 420.0F;
constexpr float NUMBER_WIDTH = 140.0F;
constexpr float STRING_WIDTH = 420.0F;
constexpr float CHOICE_WIDTH = 240.0F;
constexpr float MARK_WIDTH = 2.0F;
constexpr float DOT_RADIUS = 4.0F;
constexpr float ROW_HEIGHT = 40.0F;
constexpr float NODE_HEIGHT = 26.0F;
constexpr float NODE_ARROW_WIDTH = 18.0F;
constexpr float LOG_HEIGHT = 180.0F;
// How far under the top of the list a part can start and still be the part at
// the top. A jump to a part leaves the space above the part in view.
constexpr float TOP_REACH = 40.0F;
// The columns of a plugin row: dot, title, name, then the state, which takes
// the rest but for the log button and the switch.
constexpr float TITLE_AT = 30.0F;
constexpr float NAME_AT = 250.0F;
constexpr float STATE_AT = 410.0F;
constexpr float LOG_BUTTON_WIDTH = 96.0F;

uint32_t packed(const ui::Look& i_look, const ui::ColorToken i_token) {
  return ui::Theme::packed(ui::Theme::color(i_look.theme, i_token));
}

uint32_t packedMark(const ui::Look& i_look, const ui::MarkColor i_mark) {
  return ui::Theme::packed(ui::Theme::mark(i_look.theme, i_mark));
}

std::string countText(const size_t i_count) {
  return std::format("{} option{}", i_count, i_count == 1U ? "" : "s");
}

// The range of a number as the field's neighbour says it.
std::string rangeText(const OptionSpec& i_spec) {
  if (i_spec.min && i_spec.max) {
    return std::format("{} to {}", *i_spec.min, *i_spec.max);
  }
  if (i_spec.min) {
    return std::format("at least {}", *i_spec.min);
  }
  if (i_spec.max) {
    return std::format("at most {}", *i_spec.max);
  }
  return {};
}

// What a field shows for a value: the label of a choice.
std::string shownText(const OptionSpec& i_spec,
                      const options::OptionValue& i_value) {
  const std::string text = OptionRules::text(i_value);
  return i_spec.kind == options::OPTION_KIND_CHOICE
             ? std::string(OptionRules::label(i_spec, text))
             : text;
}

// The wall clock time of a line of a log: "12:04:51.207".
std::string clockText(const std::chrono::system_clock::time_point i_time) {
  const std::time_t seconds = std::chrono::system_clock::to_time_t(i_time);
  std::tm parts{};
#if defined(_WIN32)
  localtime_s(&parts, &seconds);
#else
  localtime_r(&seconds, &parts);
#endif
  const auto milliseconds =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          i_time.time_since_epoch())
          .count() %
      1000;
  return std::format("{:02}:{:02}:{:02}.{:03}", parts.tm_hour, parts.tm_min,
                     parts.tm_sec, milliseconds);
}

// The id of the last part that starts at the top of the list or above it.
std::string partAtTop(const SettingsPageMemory& i_memory, const float i_scroll,
                      const std::vector<std::string>& i_order) {
  std::string found = i_order.empty() ? std::string() : i_order.front();
  for (const std::string& id : i_order) {
    const auto top = i_memory.partTops.find(id);
    if (top != i_memory.partTops.end() && top->second <= i_scroll + TOP_REACH) {
      found = id;
    }
  }
  return found;
}

class PageDraw {
 public:
  PageDraw(const SettingsPageInput& i_input, const ui::Look& i_look,
           SettingsPageMemory& o_memory,
           const mvu::Dispatch<SettingsPageMsg>& i_dispatch)
      : m_input(i_input),
        m_look(i_look),
        m_memory(o_memory),
        m_dispatch(i_dispatch),
        m_matches(
            options::OptionSearch::find(i_input.parts, i_input.state.search)) {}

  std::optional<ConfigurationRequest> request() const { return m_request; }

  void run() {
    drawTop();
    const float height = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("settings-tree", ImVec2(TREE_WIDTH, height));
    drawTree();
    ImGui::EndChild();
    ImGui::SameLine(0.0F, 0.0F);
    ImGui::BeginChild("settings-list", ImVec2(0.0F, height));
    followScroll();
    ImGui::Indent(ui::SPACING_24);
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_12));
    drawList();
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_24));
    ImGui::Unindent(ui::SPACING_24);
    ImGui::EndChild();
  }

 private:
  bool searching() const { return !m_input.state.search.empty(); }
  bool isAppPart(const size_t i_part) const {
    return i_part < m_input.appParts;
  }

  bool hasConfiguration() const {
    if (!m_input.configuration) {
      return false;
    }
    std::string search = m_input.state.search;
    std::ranges::transform(search, search.begin(), [](const char i_char) {
      return i_char >= 'A' && i_char <= 'Z'
                 ? static_cast<char>(i_char - 'A' + 'a')
                 : i_char;
    });
    return CONFIGURATION_WORDS.contains(search);
  }

  // Keeps the scroll for the tree. A scroll that is not the jump of a click
  // in the tree ends the mark of that click.
  void followScroll() {
    const float scroll = ImGui::GetScrollY();
    if (scroll != m_memory.listScroll && !m_memory.jumping) {
      m_memory.picked.reset();
    }
    m_memory.jumping = false;
    m_memory.listScroll = scroll;
  }

  // The part that the tree marks: the one that the user clicked, until the
  // list scrolls, else the one at the top of the list.
  std::string markedPart() const {
    const std::vector<std::string> order = partOrder();
    if (m_memory.picked && std::ranges::contains(order, *m_memory.picked)) {
      return *m_memory.picked;
    }
    return partAtTop(m_memory, m_memory.listScroll, order);
  }

  // The search field, and the count of what it found.
  void drawTop() {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + ui::SPACING_24,
                               ImGui::GetCursorPosY() + ui::SPACING_12));
    const ui::TextFieldResult search =
        ui::TextField::draw({.id = "settings-search",
                             .value = m_input.state.search,
                             .hint = "Search settings",
                             .width = SEARCH_WIDTH},
                            m_look);
    if (search.changed) {
      m_memory.picked.reset();
      m_dispatch.send(SearchEdited{*search.changed});
    }
    if (searching()) {
      ImGui::SameLine(0.0F, ui::SPACING_12);
      ui::Text::draw(
          {.text = countText(options::OptionSearch::count(m_matches)),
           .kind = ui::TEXT_KIND_DIM},
          m_look);
    }
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
    const float bottom = ImGui::GetCursorScreenPos().y;
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(at.x, bottom - 1.0F), ImVec2(at.x + width, bottom),
        packed(m_look, ui::COLOR_TOKEN_LINE));
  }

  // The parts in the order of the list.
  std::vector<std::string> partOrder() const {
    std::vector<std::string> order;
    for (const PartMatch& match : m_matches) {
      if (isAppPart(match.part)) {
        order.push_back(m_input.parts[match.part].id);
      }
    }
    if (hasConfiguration()) {
      order.emplace_back(CONFIGURATION_ID);
    }
    order.emplace_back(EXTENSIONS_ID);
    for (const PartMatch& match : m_matches) {
      if (!isAppPart(match.part)) {
        order.push_back(m_input.parts[match.part].id);
      }
    }
    return order;
  }

  void drawTree() {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float height = ImGui::GetContentRegionAvail().y;
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(at.x + TREE_WIDTH - 1.0F, at.y),
        ImVec2(at.x + TREE_WIDTH, at.y + height),
        packed(m_look, ui::COLOR_TOKEN_LINE));
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
    m_memory.marked = markedPart();
    const std::string& marked = m_memory.marked;
    size_t pluginCount = 0U;
    for (const PartMatch& match : m_matches) {
      if (!isAppPart(match.part)) {
        pluginCount += match.entries.size();
      }
    }
    for (const PartMatch& match : m_matches) {
      if (isAppPart(match.part)) {
        const OptionPart& part = m_input.parts[match.part];
        drawNode({.id = part.id,
                  .title = part.title,
                  .top = true,
                  .count = match.entries.size(),
                  .marked = part.id == marked});
      }
    }
    if (hasConfiguration()) {
      drawNode({.id = CONFIGURATION_ID,
                .title = CONFIGURATION_TITLE,
                .top = true,
                .count = 2U,
                .marked = marked == CONFIGURATION_ID});
    }
    drawNode({.id = EXTENSIONS_ID,
              .title = "Extensions",
              .top = true,
              .count = pluginCount,
              .marked = marked == EXTENSIONS_ID});
    for (const PartMatch& match : m_matches) {
      if (!isAppPart(match.part)) {
        const OptionPart& part = m_input.parts[match.part];
        drawNode({.id = part.id,
                  .title = part.title,
                  .top = false,
                  .count = match.entries.size(),
                  .marked = part.id == marked});
      }
    }
  }

  struct TreeNode {
    std::string_view id;
    std::string_view title;
    // A part of the app, or Extensions: it has an arrow and a strong title.
    // Else a plugin, under Extensions.
    bool top = false;
    size_t count = 0U;
    bool marked = false;
  };

  // One row of the tree. A click marks the part and scrolls the list to it.
  void drawNode(const TreeNode& i_node) {
    const std::string id(i_node.id);
    ImGui::PushID(id.c_str());
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size(TREE_WIDTH - 1.0F, NODE_HEIGHT);
    if (ImGui::InvisibleButton("node", size)) {
      m_memory.scrollTo = id;
      m_memory.picked = id;
    }
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* const list = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + size.x, at.y + size.y);
    if (i_node.marked) {
      list->AddRectFilled(at, end, packed(m_look, ui::COLOR_TOKEN_SELECTED));
      list->AddRectFilled(at, ImVec2(at.x + MARK_WIDTH, end.y),
                          packed(m_look, ui::COLOR_TOKEN_FOCUS));
    } else if (hovered) {
      list->AddRectFilled(at, end, packed(m_look, ui::COLOR_TOKEN_HOVER));
    }
    const ui::FontRef& font = m_look.fonts.text;
    const float textY = at.y + ((NODE_HEIGHT - font.size) * 0.5F);
    float left = at.x + ui::SPACING_8;
    if (i_node.top) {
      // Every part is open: the arrow points down, as in the mockup.
      list->AddText(font.font, font.size, ImVec2(left, textY),
                    packed(m_look, ui::COLOR_TOKEN_DIM), ui::ICON_CHEVRON_DOWN);
    }
    left += NODE_ARROW_WIDTH;
    const ui::FontRef& titleFont = i_node.top ? m_look.fonts.header : font;
    const bool strong = i_node.top || i_node.marked;
    const float titleY = at.y + ((NODE_HEIGHT - titleFont.size) * 0.5F);
    const std::string count =
        searching() ? std::format("{}", i_node.count) : "";
    const float countWidth =
        count.empty()
            ? 0.0F
            : font.font->CalcTextSizeA(font.size, FLT_MAX, 0.0F, count.c_str())
                  .x;
    const float right = end.x - ui::SPACING_8 - countWidth - ui::SPACING_4;
    const ImVec4 clip(left, at.y, right, end.y);
    list->AddText(
        titleFont.font, titleFont.size, ImVec2(left, titleY),
        packed(m_look, strong ? ui::COLOR_TOKEN_TEXT : ui::COLOR_TOKEN_DIM),
        i_node.title.data(), i_node.title.data() + i_node.title.size(), 0.0F,
        &clip);
    if (!count.empty()) {
      list->AddText(font.font, font.size,
                    ImVec2(end.x - ui::SPACING_8 - countWidth, textY),
                    packed(m_look, ui::COLOR_TOKEN_FAINT), count.c_str());
    }
    ImGui::PopID();
  }

  // Keeps where a part starts, and scrolls to it if the tree asked.
  void markPart(const std::string& i_id) {
    m_memory.partTops[i_id] = ImGui::GetCursorPosY();
    if (m_memory.scrollTo == i_id) {
      ImGui::SetScrollHereY(0.0F);
      m_memory.scrollTo.reset();
      m_memory.jumping = true;  // the next frame has the new scroll
    }
  }

  void drawList() {
    for (const PartMatch& match : m_matches) {
      if (isAppPart(match.part)) {
        const OptionPart& part = m_input.parts[match.part];
        markPart(part.id);
        ui::Text::draw({.text = part.title, .kind = ui::TEXT_KIND_HEADER},
                       m_look);
        drawOptions(part, match);
      }
    }
    drawConfiguration();
    drawExtensions();
    for (const PartMatch& match : m_matches) {
      if (!isAppPart(match.part)) {
        const OptionPart& part = m_input.parts[match.part];
        markPart(part.id);
        ui::Text::draw({.text = part.title, .kind = ui::TEXT_KIND_HEADER},
                       m_look);
        ImGui::SameLine(0.0F, ui::SPACING_8);
        ui::Text::draw(
            {.text = part.id, .kind = ui::TEXT_KIND_DIM, .monospace = true},
            m_look);
        drawOptions(part, match);
      }
    }
  }

  // Export and import of the configuration, each with a button.
  void drawConfiguration() {
    if (!hasConfiguration()) {
      return;
    }
    markPart(CONFIGURATION_ID);
    ui::Text::draw({.text = CONFIGURATION_TITLE, .kind = ui::TEXT_KIND_HEADER},
                   m_look);
    drawAction({.title = "Export",
                .text = "Write your configuration to a file, or copy it.",
                .button = "Export…",
                .request = CONFIGURATION_REQUEST_EXPORT});
    drawAction({.title = "Import",
                .text = "From a file, or from pasted text. You check it "
                        "before it is applied.",
                .button = "Import…",
                .request = CONFIGURATION_REQUEST_IMPORT});
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_16));
  }

  // A button of the Configuration section, with what it does.
  struct Action {
    const char* title = "";  // also its ID
    std::string_view text;
    std::string_view button;
    ConfigurationRequest request = CONFIGURATION_REQUEST_EXPORT;
  };

  void drawAction(const Action& i_action) {
    ImGui::PushID(i_action.title);
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
    ui::Text::draw({.text = i_action.title}, m_look);
    ui::Text::draw(
        {.text = i_action.text, .kind = ui::TEXT_KIND_DIM, .wrap = true},
        m_look);
    if (ui::Button::draw({.id = "action", .label = i_action.button}, m_look)) {
      m_request = i_action.request;
    }
    ImGui::PopID();
  }

  void drawOptions(const OptionPart& i_part, const PartMatch& i_match) {
    for (const size_t index : i_match.entries) {
      drawOption(i_part, i_part.entries[index]);
    }
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_16));
  }

  void drawOption(const OptionPart& i_part, const OptionEntry& i_entry) {
    const OptionSpec& spec = i_entry.spec;
    const OptionId id{.part = i_part.id, .key = spec.key};
    ImGui::PushID(i_part.id.c_str());
    ImGui::PushID(spec.key.c_str());
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = std::min(ImGui::GetContentRegionAvail().x, LIST_WIDTH);
    const auto height = m_memory.optionHeights.find(id);
    const bool hovered =
        height != m_memory.optionHeights.end() &&
        ImGui::IsWindowHovered(
            ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseHoveringRect(
            start, ImVec2(start.x + width, start.y + height->second));
    const options::OptionValue value = i_entry.read();
    const bool changed = value != spec.fallback;
    if (hovered) {
      ImGui::GetWindowDrawList()->AddRectFilled(
          ImVec2(start.x - ui::SPACING_12, start.y),
          ImVec2(start.x + width, start.y + height->second),
          packed(m_look, ui::COLOR_TOKEN_HOVER), 4.0F);
    }
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));

    // The title: "Part: Title", and Reset at the right while the mouse is
    // over an option that is not at its default.
    ui::Text::draw(
        {.text = std::format("{}:", i_part.title), .kind = ui::TEXT_KIND_DIM},
        m_look);
    ImGui::SameLine(0.0F, ui::SPACING_4);
    ui::Text::draw({.text = spec.title}, m_look);
    if (changed && hovered) {
      const std::string label =
          std::format("Reset to {}", shownText(spec, spec.fallback));
      const float resetWidth =
          ui::Text::width({.text = label}, m_look) + ui::SPACING_24 * 2.0F;
      ImGui::SameLine(std::max(0.0F, width - resetWidth));
      if (ui::Button::draw(
              {.id = "reset", .icon = ui::ICON_ROTATE_CCW, .label = label},
              m_look)) {
        m_dispatch.send(OptionReset{id});
      }
    }
    drawControl(id, spec, value);
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
    const float end = ImGui::GetCursorScreenPos().y;
    m_memory.optionHeights[id] = end - start.y;
    if (changed) {
      ImGui::GetWindowDrawList()->AddRectFilled(
          ImVec2(start.x - ui::SPACING_12, start.y),
          ImVec2(start.x - ui::SPACING_12 + MARK_WIDTH, end),
          packed(m_look, ui::COLOR_TOKEN_FOCUS));
    }
    ImGui::PopID();
    ImGui::PopID();
  }

  void drawControl(const OptionId& i_id, const OptionSpec& i_spec,
                   const options::OptionValue& i_value) {
    if (i_spec.kind == options::OPTION_KIND_BOOLEAN) {
      const bool on =
          std::get_if<bool>(&i_value) != nullptr && std::get<bool>(i_value);
      const std::string_view label = i_spec.description.empty()
                                         ? std::string_view(i_spec.title)
                                         : std::string_view(i_spec.description);
      if (ui::Checkbox::draw({.id = "check", .label = label, .checked = on},
                             m_look)) {
        m_dispatch.send(OptionEdited{
            .option = i_id, .spec = i_spec, .text = on ? "false" : "true"});
      }
      return;
    }
    if (!i_spec.description.empty()) {
      ui::Text::draw(
          {.text = i_spec.description, .kind = ui::TEXT_KIND_DIM, .wrap = true},
          m_look);
    }
    if (i_spec.kind == options::OPTION_KIND_CHOICE) {
      drawChoice(i_id, i_spec, i_value);
      return;
    }
    const bool number = i_spec.kind == options::OPTION_KIND_INTEGER ||
                        i_spec.kind == options::OPTION_KIND_NUMBER;
    drawField(i_id, i_spec, i_value, number ? NUMBER_WIDTH : STRING_WIDTH);
    if (number) {
      const std::string range = rangeText(i_spec);
      if (!range.empty()) {
        ImGui::SameLine(0.0F, ui::SPACING_8);
        ui::Text::draw({.text = range, .kind = ui::TEXT_KIND_DIM}, m_look);
      }
    }
  }

  void drawChoice(const OptionId& i_id, const OptionSpec& i_spec,
                  const options::OptionValue& i_value) {
    const std::string* const text = std::get_if<std::string>(&i_value);
    std::vector<ui::DropdownOption> choices;
    std::optional<size_t> chosen;
    for (const options::OptionChoice& choice : i_spec.choices) {
      if (text != nullptr && choice.value == *text) {
        chosen = choices.size();
      }
      choices.push_back({.label = choice.label});
    }
    const std::optional<size_t> picked = ui::Dropdown::draw(
        {.id = "choice",
         .label = chosen ? std::string_view(i_spec.choices[*chosen].label)
                         : std::string_view(),
         .options = choices,
         .chosen = chosen,
         .width = CHOICE_WIDTH,
         .listWidth = CHOICE_WIDTH},
        m_look);
    if (picked && picked != chosen) {
      m_dispatch.send(OptionEdited{.option = i_id,
                                   .spec = i_spec,
                                   .text = i_spec.choices[*picked].value});
    }
  }

  // A text field: it keeps its text while it has the keyboard, and sends it
  // when it loses the keyboard.
  void drawField(const OptionId& i_id, const OptionSpec& i_spec,
                 const options::OptionValue& i_value, const float i_width) {
    const std::string current = OptionRules::text(i_value);
    const auto refused = m_input.state.refused.find(i_id);
    const bool wasRefused = refused != m_input.state.refused.end();
    const bool editing = m_memory.editing == i_id;
    const std::string shown = editing      ? m_memory.draft
                              : wasRefused ? refused->second.text
                                           : current;
    const ui::TextFieldResult field = ui::TextField::draw(
        {.id = "field",
         .value = shown,
         .error = wasRefused ? std::string_view(refused->second.reason)
                             : std::string_view(),
         .width = i_width,
         .monospace = true},
        m_look);
    if (field.activated || (field.changed && !editing)) {
      m_memory.editing = i_id;
      m_memory.draft = shown;
    }
    if (field.changed) {
      m_memory.draft = *field.changed;
    }
    if (field.left && m_memory.editing == i_id) {
      std::string text = std::move(m_memory.draft);
      m_memory.editing.reset();
      m_memory.draft.clear();
      if (text != current || wasRefused) {
        m_dispatch.send(OptionEdited{
            .option = i_id, .spec = i_spec, .text = std::move(text)});
      }
    }
  }

  void drawExtensions() {
    markPart(EXTENSIONS_ID);
    ui::Text::draw({.text = "Extensions", .kind = ui::TEXT_KIND_HEADER},
                   m_look);
    if (searching()) {
      ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
      return;
    }
    ImGui::SameLine(0.0F, ui::SPACING_16);
    if (ui::Button::draw({.id = "reload",
                          .icon = ui::ICON_ROTATE_CW,
                          .label = "Reload",
                          .tooltip = "Reads all plugins again"},
                         m_look)) {
      m_dispatch.send(PluginsReloaded{});
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + LIST_WIDTH);
    ui::Text::draw(
        {.text = "The plugins of this window. A switch turns a plugin on or "
                 "off. Reload reads all plugins again. A plugin can start "
                 "programs with your rights: add only plugins that you trust.",
         .kind = ui::TEXT_KIND_DIM,
         .wrap = true},
        m_look);
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
    if (m_input.plugins.empty()) {
      ui::Text::draw({.text = "No plugins.", .kind = ui::TEXT_KIND_DIM},
                     m_look);
    }
    for (const PluginRow& row : m_input.plugins) {
      drawPluginRow(row);
    }
    ImGui::Dummy(ImVec2(0.0F, ui::SPACING_24));
  }

  void drawPluginRow(const PluginRow& i_row) {
    ImGui::PushID(i_row.name.c_str());
    const float width =
        std::min(ImGui::GetContentRegionAvail().x, LIST_WIDTH + 160.0F);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float startX = ImGui::GetCursorPosX();
    const float startY = ImGui::GetCursorPosY();
    ImDrawList& paint = *ImGui::GetWindowDrawList();
    paint.AddRectFilled(start, ImVec2(start.x + width, start.y + ROW_HEIGHT),
                        packed(m_look, ui::COLOR_TOKEN_TABLE));
    paint.AddRectFilled(ImVec2(start.x, start.y + ROW_HEIGHT - 1.0F),
                        ImVec2(start.x + width, start.y + ROW_HEIGHT),
                        packed(m_look, ui::COLOR_TOKEN_LINE));
    const uint32_t dot = i_row.state == PLUGIN_ROW_STATE_RUNNING
                             ? packedMark(m_look, ui::MARK_COLOR_GREEN)
                         : i_row.state == PLUGIN_ROW_STATE_FAILED
                             ? packedMark(m_look, ui::MARK_COLOR_RED)
                             : packed(m_look, ui::COLOR_TOKEN_FAINT);
    paint.AddCircleFilled(ImVec2(start.x + ui::SPACING_12 + DOT_RADIUS,
                                 start.y + ROW_HEIGHT / 2.0F),
                          DOT_RADIUS, dot);

    const float middle = startY + (ROW_HEIGHT - ui::CONTROL_HEIGHT) / 2.0F;
    const float stateWidth = std::max(
        0.0F, width - STATE_AT - LOG_BUTTON_WIDTH - ui::SPACING_16 * 4.0F);
    ImGui::SetCursorPos(ImVec2(startX + TITLE_AT, middle));
    ui::Text::draw({.text = i_row.title, .width = NAME_AT - TITLE_AT - 8.0F},
                   m_look);
    ImGui::SetCursorPos(ImVec2(startX + NAME_AT, middle));
    ui::Text::draw({.text = i_row.name,
                    .kind = ui::TEXT_KIND_DIM,
                    .monospace = true,
                    .width = STATE_AT - NAME_AT - 8.0F},
                   m_look);
    ImGui::SetCursorPos(ImVec2(startX + STATE_AT, middle));
    const bool failed = i_row.state == PLUGIN_ROW_STATE_FAILED;
    const std::string_view firstLine =
        std::string_view(i_row.error).substr(0U, i_row.error.find('\n'));
    const std::string stateText = failed ? std::string(firstLine)
                                  : i_row.state == PLUGIN_ROW_STATE_OFF
                                      ? std::format("{} · off", i_row.where)
                                      : i_row.where;
    ui::Text::draw({.text = stateText,
                    .kind = failed ? ui::TEXT_KIND_ERROR : ui::TEXT_KIND_DIM,
                    .width = stateWidth},
                   m_look);
    if (ImGui::IsItemHovered()) {
      ui::Tooltip::show(failed ? std::string_view(i_row.error)
                               : std::string_view(i_row.where));
    }
    const bool open = m_input.state.logOpen == i_row.name;
    ImGui::SetCursorPos(ImVec2(
        startX + width - LOG_BUTTON_WIDTH - ui::SPACING_16 * 2.0F - 28.0F,
        middle));
    if (ui::Button::draw({.id = "log",
                          .icon = ui::ICON_FILE_TEXT,
                          .label = open ? "Hide log" : "Log",
                          .width = LOG_BUTTON_WIDTH},
                         m_look)) {
      m_dispatch.send(LogToggled{i_row.name});
    }
    ImGui::SetCursorPos(
        ImVec2(startX + width - ui::SPACING_16 - 28.0F, middle));
    const bool on = i_row.state != PLUGIN_ROW_STATE_OFF;
    if (ui::Switch::draw(
            {.id = "on",
             .on = on,
             .tooltip = on ? "Turn the plugin off" : "Turn the plugin on"},
            m_look)) {
      m_dispatch.send(PluginSwitched{.name = i_row.name, .off = on});
    }
    ImGui::SetCursorPos(ImVec2(startX, startY + ROW_HEIGHT));
    if (open) {
      drawLog(i_row, width);
    }
    ImGui::PopID();
  }

  void drawLog(const PluginRow& i_row, const float i_width) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg,
                          packed(m_look, ui::COLOR_TOKEN_PANEL));
    ImGui::BeginChild("log", ImVec2(i_width, LOG_HEIGHT));
    ImGui::PushFont(m_look.fonts.log.font, m_look.fonts.log.size);
    if (i_row.log == nullptr || i_row.log->lines().empty()) {
      ImGui::TextUnformatted("The log is empty.");
    } else {
      const auto& lines = i_row.log->lines();
      const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0F;
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(lines.size()));
      while (clipper.Step()) {
        for (int each = clipper.DisplayStart; each < clipper.DisplayEnd;
             ++each) {
          const plugin::PluginLogLine& line = lines[static_cast<size_t>(each)];
          const ImU32 color = line.level == plugin::PLUGIN_LOG_LEVEL_ERROR
                                  ? packedMark(m_look, ui::MARK_COLOR_RED)
                              : line.level == plugin::PLUGIN_LOG_LEVEL_WARNING
                                  ? packedMark(m_look, ui::MARK_COLOR_YELLOW)
                                  : packed(m_look, ui::COLOR_TOKEN_DIM);
          ImGui::PushStyleColor(ImGuiCol_Text, color);
          const std::string text =
              std::format("{}  {}", clockText(line.time), line.text);
          ImGui::TextUnformatted(text.data(), text.data() + text.size());
          ImGui::PopStyleColor();
        }
      }
      // A new line keeps the end in view, if it was in view.
      if (i_row.log->added() != m_memory.logLines && atEnd) {
        ImGui::SetScrollHereY(1.0F);
      }
      m_memory.logLines = i_row.log->added();
    }
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::PopStyleColor();
  }

  const SettingsPageInput& m_input;
  const ui::Look& m_look;
  SettingsPageMemory& m_memory;
  const mvu::Dispatch<SettingsPageMsg>& m_dispatch;
  std::vector<PartMatch> m_matches;
  std::optional<ConfigurationRequest> m_request;
};

}  // namespace

std::optional<ConfigurationRequest> SettingsPageView::draw(
    const SettingsPageInput& i_input, const ui::Look& i_look,
    SettingsPageMemory& o_memory,
    const mvu::Dispatch<SettingsPageMsg>& i_dispatch) {
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                      ImVec2(ui::SPACING_8, ui::SPACING_4));
  PageDraw page(i_input, i_look, o_memory, i_dispatch);
  page.run();
  ImGui::PopStyleVar();
  return page.request();
}

}  // namespace iv::settingspage
