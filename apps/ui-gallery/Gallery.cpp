#include "Gallery.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <memory>
#include <utility>

#include "iv/ui/Icons.h"
#include "iv/ui/Look.h"
#include "iv/ui/TableSelect.h"
#include "iv/ui/TableSource.h"
#include "iv/ui/Theme.h"

namespace iv::gallery {
namespace {

constexpr std::array<const char*, ui::COLOR_TOKEN_MAX> TOKEN_NAMES = {
    "table",  "panel",     "bar", "raised",  "line",     "strong",
    "hover",  "text",      "dim", "faint",   "selected", "focus",
    "accent", "on accent", "hit", "hit text"};
constexpr std::array<const char*, ui::MARK_COLOR_MAX> MARK_NAMES = {
    "red",  "orange", "yellow", "olive", "green",
    "teal", "blue",   "violet", "pink",  "brown"};

constexpr uint32_t COLORS_PER_ROW = 8U;
constexpr float SWATCH = 28.0F;
constexpr float MARK_WIDTH = 112.0F;
constexpr float FIELD_WIDTH = 420.0F;
// A longer pause, such as the window sitting idle, counts as this, in seconds.
constexpr float LONGEST_STEP = 0.1F;

constexpr float GO_TO_WIDTH = 120.0F;
// As many as the engine reads in one request.
constexpr uint64_t COPY_LIMIT = 10'000U;

constexpr std::array<ui::TableColumn, 7> LOG_COLUMNS = {
    ui::TableColumn{"Time", 132.0F, ui::TEXT_ALIGN_LEFT, true, false},
    ui::TableColumn{"Line", 64.0F, ui::TEXT_ALIGN_RIGHT, true, false},
    ui::TableColumn{"PID", 40.0F, ui::TEXT_ALIGN_RIGHT, true, false},
    ui::TableColumn{"TID", 40.0F, ui::TEXT_ALIGN_RIGHT, true, false},
    ui::TableColumn{"L", 10.0F, ui::TEXT_ALIGN_LEFT, false, true},
    ui::TableColumn{"Tag", 120.0F},
    ui::TableColumn{"Message"}};

// Named, so that a swatch's two colors cannot be swapped unnoticed.
struct Paint {
  ui::Color fill;
  ui::Color border;
};

void swatch(const ImVec2& i_at, const ImVec2& i_size, const Paint& i_paint) {
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 end(i_at.x + i_size.x, i_at.y + i_size.y);
  draw.AddRectFilled(i_at, end, ui::Theme::packed(i_paint.fill));
  draw.AddRect(i_at, end, ui::Theme::packed(i_paint.border));
}

void text(const ImVec2& i_at, const ui::Color i_color, const char* i_text) {
  ImGui::GetWindowDrawList()->AddText(i_at, ui::Theme::packed(i_color), i_text);
}

std::string hex(const ui::Color i_color) {
  return std::format("#{:02x}{:02x}{:02x}", i_color.red, i_color.green,
                     i_color.blue);
}

}  // namespace

Gallery::Gallery(const ui::FontSet& i_fonts, const ThemeChoice i_choice,
                 const GalleryPage i_page)
    : m_fonts(i_fonts),
      m_choice(i_choice),
      m_page(i_page),
      m_columns(LOG_COLUMNS) {}

void Gallery::draw(const bool i_systemPrefersDark) {
  const bool dark = m_choice == THEME_CHOICE_DARK ||
                    (m_choice == THEME_CHOICE_SYSTEM && i_systemPrefersDark);
  const ui::ThemeMode mode = dark ? ui::THEME_MODE_DARK : ui::THEME_MODE_LIGHT;
  ui::Theme::apply(mode);

  const ImGuiViewport& viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport.WorkPos);
  ImGui::SetNextWindowSize(viewport.WorkSize);
  ImGui::Begin("Gallery", nullptr, ImGuiWindowFlags_NoDecoration);

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("UI kit gallery");
  const std::array<std::pair<ThemeChoice, std::string>, THEME_CHOICE_MAX>
      choices = {{
          {THEME_CHOICE_SYSTEM, std::format("{} System", ui::ICON_MONITOR)},
          {THEME_CHOICE_DARK, std::format("{} Dark", ui::ICON_MOON)},
          {THEME_CHOICE_LIGHT, std::format("{} Light", ui::ICON_SUN)},
      }};
  for (const auto& [choice, label] : choices) {
    ImGui::SameLine();
    if (ImGui::RadioButton(label.c_str(), m_choice == choice)) {
      m_choice = choice;
    }
  }

  if (ImGui::RadioButton("Tokens", m_page == GALLERY_PAGE_TOKENS)) {
    m_page = GALLERY_PAGE_TOKENS;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Table", m_page == GALLERY_PAGE_TABLE)) {
    m_page = GALLERY_PAGE_TABLE;
  }

  if (m_page == GALLERY_PAGE_TABLE) {
    drawTable(mode);
  } else {
    drawBaseColors(mode);
    drawMarks(mode);
    drawFonts();
    drawSizes(mode);
    drawInput();
  }
  ImGui::End();
}

bool Gallery::animating() const {
  return m_page == GALLERY_PAGE_TABLE &&
         (m_grow || m_rows.waiting() || m_tableAnimating);
}

void Gallery::drawTableControls() {
  ImGui::Checkbox("Rows arrive after 300 ms", &m_delay);
  ImGui::SameLine();
  ImGui::Checkbox("Add 500 rows a second", &m_grow);
  ImGui::SameLine();
  ImGui::Checkbox("Highlight timeout and failed", &m_highlight);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(GO_TO_WIDTH);
  if (ImGui::InputText("Go to row", &m_goTo,
                       ImGuiInputTextFlags_EnterReturnsTrue)) {
    uint64_t number = 0U;
    const char* const end = std::to_address(m_goTo.cend());
    const auto parsed =
        std::from_chars(std::to_address(m_goTo.cbegin()), end, number);
    if (parsed.ec == std::errc() && number > 0U && m_rows.rowCount() > 0U) {
      const uint64_t row = std::min(number, m_rows.rowCount()) - 1U;
      m_jump = row;
      m_selection = ui::TableSelection{row, row};
    }
  }
}

void Gallery::drawTable(const ui::ThemeMode i_mode) {
  drawTableControls();
  m_rows.highlight(m_highlight);
  m_rows.advance({ImGui::GetTime(),
                  std::min(ImGui::GetIO().DeltaTime, LONGEST_STEP), m_visible,
                  m_scroll.following, m_delay, m_grow});

  const std::string status = std::format(
      "{} rows. Row {} at the top. {} {} selected. {}", m_rows.rowCount(),
      m_scroll.position.row + 1U,
      m_scroll.following ? "Following the newest row." : "Not following.",
      m_selection ? ui::TableSelect::rows(*m_selection).count : 0U, m_note);
  ImGui::TextUnformatted(status.c_str());

  ui::TableSpec spec;
  spec.id = "log";
  spec.columns = m_columns;
  spec.scroll = m_scroll;
  spec.selection = m_selection;
  spec.jumpTo = m_jump;
  const ui::TableResult result = ui::VirtualTable::draw(
      spec, m_rows, ui::Look{i_mode, m_fonts}, m_tableMemory);

  m_jump.reset();
  m_scroll = result.scroll;
  m_visible = result.visible;
  m_tableAnimating = result.animating;
  m_selection = result.selection;
  if (result.resize) {
    m_columns.at(result.resize->column).width = result.resize->width;
  }
  if (result.copy) {
    copyRows(*result.copy);
  }
}

void Gallery::copyRows(const ui::RowRange& i_rows) {
  if (i_rows.count > COPY_LIMIT) {
    m_note = "More than 10,000 rows selected: nothing copied.";
    return;
  }
  std::string text;
  for (uint64_t row = i_rows.first; row < i_rows.first + i_rows.count; ++row) {
    for (uint32_t column = 0U; column < m_columns.size(); ++column) {
      text += m_rows.cell({row, column}).text;
      text += column + 1U < m_columns.size() ? ' ' : '\n';
    }
  }
  ImGui::SetClipboardText(text.c_str());
  m_note = std::format("Copied {} rows.", i_rows.count);
}

void Gallery::heading(const char* const i_text) const {
  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
  ImGui::PushFont(m_fonts.header.font, m_fonts.header.size);
  ImGui::TextDisabled("%s", i_text);
  ImGui::PopFont();
}

void Gallery::drawBaseColors(const ui::ThemeMode i_mode) const {
  heading("Base tokens");
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float column = ImGui::GetContentRegionAvail().x / COLORS_PER_ROW;
  const float line = SWATCH + ui::SPACING_8;
  const ui::Color border = ui::Theme::color(i_mode, ui::COLOR_TOKEN_STRONG);
  const ui::Color ink = ui::Theme::color(i_mode, ui::COLOR_TOKEN_TEXT);
  const ui::Color dim = ui::Theme::color(i_mode, ui::COLOR_TOKEN_DIM);

  for (uint32_t i = 0U; i < ui::COLOR_TOKEN_MAX; ++i) {
    const ui::Color color =
        ui::Theme::color(i_mode, static_cast<ui::ColorToken>(i));
    const uint32_t across = i % COLORS_PER_ROW;
    const uint32_t down = i / COLORS_PER_ROW;
    const ImVec2 at(origin.x + static_cast<float>(across) * column,
                    origin.y + static_cast<float>(down) * line);
    swatch(at, ImVec2(SWATCH, SWATCH), {color, border});
    const float x = at.x + SWATCH + ui::SPACING_8;
    text(ImVec2(x, at.y), ink, TOKEN_NAMES.at(i));
    text(ImVec2(x, at.y + SWATCH / 2.0F), dim, hex(color).c_str());
  }
  const uint32_t rows =
      (ui::COLOR_TOKEN_MAX + COLORS_PER_ROW - 1U) / COLORS_PER_ROW;
  ImGui::Dummy(
      ImVec2(column * COLORS_PER_ROW, line * static_cast<float>(rows)));
}

void Gallery::drawMarks(const ui::ThemeMode i_mode) const {
  heading("Marks: a row, a selected row, and found text");
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ui::Color selected = ui::Theme::color(i_mode, ui::COLOR_TOKEN_SELECTED);
  const ui::Color hit = ui::Theme::color(i_mode, ui::COLOR_TOKEN_HIT);
  const ui::Color hitText = ui::Theme::color(i_mode, ui::COLOR_TOKEN_HIT_TEXT);

  ImGui::PushFont(m_fonts.log.font, m_fonts.log.size);
  for (uint32_t i = 0U; i < ui::MARK_COLOR_MAX; ++i) {
    const ui::Color mark =
        ui::Theme::mark(i_mode, static_cast<ui::MarkColor>(i));
    const float x =
        origin.x + static_cast<float>(i) * (MARK_WIDTH + ui::SPACING_8);
    float y = origin.y;
    swatch(ImVec2(x, y), ImVec2(MARK_WIDTH, ui::SPACING_8), {mark, mark});
    y += ui::SPACING_12;
    text(ImVec2(x + ui::SPACING_4, y), mark, MARK_NAMES.at(i));
    y += ui::ROW_HEIGHT;
    swatch(ImVec2(x, y - ui::SPACING_2), ImVec2(MARK_WIDTH, ui::ROW_HEIGHT),
           {selected, selected});
    text(ImVec2(x + ui::SPACING_4, y), mark, "selected");
    y += ui::ROW_HEIGHT;
    const ImVec2 found = ImGui::CalcTextSize("found");
    swatch(ImVec2(x + ui::SPACING_4, y), found, {hit, hit});
    text(ImVec2(x + ui::SPACING_4, y), hitText, "found");
  }
  ImGui::PopFont();
  ImGui::Dummy(ImVec2(
      static_cast<float>(ui::MARK_COLOR_MAX) * (MARK_WIDTH + ui::SPACING_8),
      ui::SPACING_12 + ui::ROW_HEIGHT * 3.0F));
}

void Gallery::drawFonts() const {
  heading("Fonts and icons");
  ImGui::TextUnformatted(
      "Interface text: Open file, Apply, 3 files, 4,318 lines. 한글 확인");
  ImGui::PushFont(m_fonts.header.font, m_fonts.header.size);
  ImGui::TextUnformatted("Header: Time  Line  PID  TID  Tag  Message");
  ImGui::PopFont();
  ImGui::PushFont(m_fonts.log.font, m_fonts.log.size);
  ImGui::TextUnformatted(
      "09:21:04.311  1320  1388 W NetworkAgent: 0O 1lI {} [] => 화면 초기화");
  ImGui::PopFont();
  ImGui::PushFont(m_fonts.logStrong.font, m_fonts.logStrong.size);
  ImGui::TextUnformatted("Bold log: V D I W E F S");
  ImGui::PopFont();

  const std::array<std::pair<const char*, const char*>, 15> icons = {{
      {ui::ICON_FOLDER_OPEN, "folder"},
      {ui::ICON_PLUS, "plus"},
      {ui::ICON_X, "x"},
      {ui::ICON_PENCIL, "pencil"},
      {ui::ICON_SEARCH, "search"},
      {ui::ICON_LIST_FILTER, "filter"},
      {ui::ICON_CASE_SENSITIVE, "case"},
      {ui::ICON_CHECK, "check"},
      {ui::ICON_CIRCLE_ALERT, "alert"},
      {ui::ICON_GRIP_VERTICAL, "grip"},
      {ui::ICON_CHEVRON_UP, "up"},
      {ui::ICON_CHEVRON_DOWN, "down"},
      {ui::ICON_MONITOR, "system"},
      {ui::ICON_MOON, "dark"},
      {ui::ICON_SUN, "light"},
  }};
  for (const auto& [icon, name] : icons) {
    ImGui::TextUnformatted(std::format("{} {}", icon, name).c_str());
    ImGui::SameLine(0.0F, ui::SPACING_16);
  }
  ImGui::NewLine();
}

void Gallery::drawSizes(const ui::ThemeMode i_mode) const {
  heading("Spacing 2 4 8 12 16 24; control height 24; row height 20");
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ui::Color accent = ui::Theme::color(i_mode, ui::COLOR_TOKEN_ACCENT);
  float x = origin.x;
  for (const float size : {ui::SPACING_2, ui::SPACING_4, ui::SPACING_8,
                           ui::SPACING_12, ui::SPACING_16, ui::SPACING_24}) {
    swatch(ImVec2(x, origin.y), ImVec2(size, size), {accent, accent});
    x += size + ui::SPACING_12;
  }
  ImGui::Dummy(ImVec2(x - origin.x, ui::SPACING_24));
}

void Gallery::drawInput() {
  heading("Korean input check");
  ImGui::SetNextItemWidth(FIELD_WIDTH);
  if (ImGui::InputText("first field", &m_first,
                       ImGuiInputTextFlags_EnterReturnsTrue)) {
    m_entered = m_first;
    ++m_enterCount;
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(FIELD_WIDTH);
  ImGui::InputText("second field", &m_second);
  const std::string entered = std::format(
      "Enter pressed {} times, last with: {}", m_enterCount, m_entered);
  ImGui::TextUnformatted(entered.c_str());
}

}  // namespace iv::gallery
