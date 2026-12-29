#include "iv/ui/Suggestions.h"

#include <imgui.h>
#include <imgui_internal.h>  // BringWindowToDisplayFront

#include <algorithm>
#include <vector>

#include "Draw.h"
#include "iv/ui/TextCut.h"

namespace iv::ui {
namespace {

constexpr float LIST_PADDING = 2.0F;
constexpr float MIN_WIDTH = 240.0F;
constexpr float MAX_WIDTH = 480.0F;
constexpr float CHIP_HEIGHT = 16.0F;
constexpr float CHIP_PADDING = 6.0F;
constexpr float INDENT = 16.0F;
constexpr const char* CHIP_TEXT = "Did you mean";

// A part of a value that is marked, or is not.
struct Run {
  std::string_view text;
  bool marked = false;
};

// The value in parts, each all marked or all not marked.
std::vector<Run> runsOf(const SuggestionRow& i_row) {
  std::vector<Run> runs;
  size_t mark = 0U;
  size_t start = 0U;
  while (start < i_row.text.size()) {
    const bool marked = mark < i_row.marks.size() && i_row.marks[mark] == start;
    size_t end = start;
    while (end < i_row.text.size() &&
           (mark < i_row.marks.size() && i_row.marks[mark] == end) == marked) {
      if (marked) {
        ++mark;
      }
      ++end;
    }
    runs.push_back({i_row.text.substr(start, end - start), marked});
    start = end;
  }
  return runs;
}

FontRef fontOf(const Look& i_look, const bool i_marked) {
  return i_marked ? i_look.fonts.logStrong : i_look.fonts.log;
}

FontRef chipFont(const Look& i_look) {
  return {i_look.fonts.text.font, i_look.fonts.header.size};
}

float chipWidth(const Look& i_look) {
  return Draw::width(chipFont(i_look), CHIP_TEXT) + CHIP_PADDING * 2.0F;
}

// The details, the headings and the note are smaller than the values.
FontRef smallFont(const Look& i_look) { return chipFont(i_look); }

// What a row has at the right of its value: the detail and the chip, with the
// space before each.
float sideWidth(const SuggestionRow& i_row, const Look& i_look) {
  float width = 0.0F;
  if (i_row.guess) {
    width += SPACING_8 + chipWidth(i_look);
  }
  if (!i_row.detail.empty()) {
    width += SPACING_8 + Draw::width(smallFont(i_look), i_row.detail);
  }
  return width;
}

// The width that a row wants, with its padding.
float rowWidth(const SuggestionRow& i_row, const Look& i_look) {
  float width = SPACING_8 * 2.0F + sideWidth(i_row, i_look) +
                (i_row.indent ? INDENT : 0.0F);
  for (const Run& run : runsOf(i_row)) {
    width += Draw::width(fontOf(i_look, run.marked), run.text);
  }
  return width;
}

// The value, with its marked characters in blue and bold, cut with "…" if it
// does not fit.
void drawValue(const SuggestionRow& i_row, const Rect& i_area,
               const Look& i_look) {
  const std::vector<Run> runs = runsOf(i_row);
  const uint32_t plain = Draw::color(i_look, COLOR_TOKEN_TEXT);
  const uint32_t marked = Draw::mark(i_look, MARK_COLOR_BLUE);
  float x = i_area.min.x;
  for (size_t at = 0U; at < runs.size(); ++at) {
    const Run& run = runs[at];
    const FontRef font = fontOf(i_look, run.marked);
    const uint32_t color = run.marked ? marked : plain;
    const float width = Draw::width(font, run.text);
    const bool last = at + 1U == runs.size();
    const float dots = Draw::width(i_look.fonts.log, TextCut::DOTS);
    if (x + width <= i_area.max.x - (last ? 0.0F : dots)) {
      Draw::text(
          {ImVec2(x, i_area.min.y), ImVec2(x + width + 1.0F, i_area.max.y)},
          {run.text, font, color});
      x += width;
      continue;
    }
    // The rest does not fit. What of this part fits is drawn, then the dots.
    Draw::text({ImVec2(x, i_area.min.y), i_area.max}, {run.text, font, color});
    return;
  }
}

// With its right end at that of i_row.
void drawChip(const Rect& i_row, const Look& i_look) {
  const float width = chipWidth(i_look);
  const float top =
      i_row.min.y + (i_row.max.y - i_row.min.y - CHIP_HEIGHT) / 2.0F;
  const Rect chip{ImVec2(i_row.max.x - width, top),
                  ImVec2(i_row.max.x, top + CHIP_HEIGHT)};
  Draw::fill(chip, Draw::color(i_look, COLOR_TOKEN_LINE), Draw::corner(i_look));
  Draw::text(
      {ImVec2(chip.min.x + CHIP_PADDING, chip.min.y),
       ImVec2(chip.max.x - CHIP_PADDING, chip.max.y)},
      {CHIP_TEXT, chipFont(i_look), Draw::color(i_look, COLOR_TOKEN_DIM)});
}

// One dimmed line of words, which is not a row.
void drawWords(const char* const i_id, const std::string_view i_words,
               const FontRef& i_font, const float i_width, const Look& i_look) {
  const Press space =
      Draw::press(i_id, ImVec2(i_width, Suggestions::LINE_HEIGHT));
  Draw::text({ImVec2(space.area.min.x + SPACING_8, space.area.min.y),
              ImVec2(space.area.max.x - SPACING_8, space.area.max.y)},
             {i_words, i_font, Draw::color(i_look, COLOR_TOKEN_DIM)});
}

// Whether it was clicked.
bool drawRow(const SuggestionRow& i_row, const bool i_selected,
             const float i_width, const Look& i_look) {
  const Press press =
      Draw::press("row", ImVec2(i_width, Suggestions::LINE_HEIGHT));
  if (i_selected) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  } else if (press.hovered) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER));
  }
  const float left =
      press.area.min.x + SPACING_8 + (i_row.indent ? INDENT : 0.0F);
  float right = press.area.max.x - SPACING_8;
  drawValue(i_row,
            {ImVec2(left, press.area.min.y),
             ImVec2(right - sideWidth(i_row, i_look), press.area.max.y)},
            i_look);
  if (!i_row.detail.empty()) {
    const FontRef font = smallFont(i_look);
    const float width = Draw::width(font, i_row.detail);
    Draw::text({ImVec2(right - width, press.area.min.y),
                ImVec2(right + 1.0F, press.area.max.y)},
               {i_row.detail, font, Draw::color(i_look, COLOR_TOKEN_DIM)});
    right -= width + SPACING_8;
  }
  if (i_row.guess) {
    drawChip({press.area.min, ImVec2(right, press.area.max.y)}, i_look);
  }
  return press.clicked;
}

// The lines of the rows and of their headings.
size_t lineCount(const std::span<const SuggestionRow> i_rows) {
  return i_rows.size() + static_cast<size_t>(std::ranges::count_if(
                             i_rows,
                             [](const std::string_view i_heading) {
                               return !i_heading.empty();
                             },
                             &SuggestionRow::heading));
}

}  // namespace

float Suggestions::widthFor(const SuggestionsSpec& i_spec,
                            const float i_fieldWidth, const Look& i_look) {
  float wanted = i_fieldWidth;
  for (const SuggestionRow& row : i_spec.rows) {
    wanted = std::max(
        {wanted, rowWidth(row, i_look),
         Draw::width(smallFont(i_look), row.heading) + SPACING_8 * 2.0F});
  }
  wanted = std::max(
      wanted, Draw::width(smallFont(i_look), i_spec.note) + SPACING_8 * 2.0F);
  if (static_cast<float>(lineCount(i_spec.rows)) > MAX_LINES) {
    wanted += ImGui::GetStyle().ScrollbarSize;
  }
  if (i_spec.rows.empty() && i_spec.note.empty()) {
    wanted = std::max(wanted, Draw::width(i_look.fonts.text, i_spec.empty) +
                                  SPACING_8 * 2.0F);
  }
  return std::clamp(wanted, MIN_WIDTH, MAX_WIDTH);
}

SuggestionsResult Suggestions::draw(const SuggestionsSpec& i_spec,
                                    const Look& i_look) {
  const ImVec2 field = ImGui::GetItemRectMin();
  const ImVec2 fieldEnd = ImGui::GetItemRectMax();
  const float width = widthFor(i_spec, fieldEnd.x - field.x, i_look);
  const bool isBlank = i_spec.rows.empty() && i_spec.note.empty();
  const float lines =
      isBlank ? 1.0F : static_cast<float>(lineCount(i_spec.rows));
  const float list = LINE_HEIGHT * std::min(lines, MAX_LINES);
  const float height =
      list + (i_spec.note.empty() ? 0.0F : LINE_HEIGHT) + LIST_PADDING * 2.0F;
  // Inside the window, as far to the right as the field allows.
  const float left =
      std::max(0.0F, std::min(field.x, ImGui::GetIO().DisplaySize.x - width));

  ImGui::SetNextWindowPos(ImVec2(left, fieldEnd.y + SPACING_2));
  ImGui::SetNextWindowSize(ImVec2(width, height));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, LIST_PADDING));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, Draw::popupCorner(i_look));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0F);
  ImGui::PushStyleColor(ImGuiCol_WindowBg,
                        Draw::color(i_look, COLOR_TOKEN_PANEL));
  ImGui::PushStyleColor(ImGuiCol_Border, Draw::color(i_look, COLOR_TOKEN_LINE));
  // It must not take the keyboard from the field. Its rows scroll in a child.
  const auto flags = static_cast<ImGuiWindowFlags>(
      static_cast<uint32_t>(ImGuiWindowFlags_NoTitleBar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoResize) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoMove) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollbar) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoScrollWithMouse) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoSavedSettings) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoFocusOnAppearing) |
      static_cast<uint32_t>(ImGuiWindowFlags_NoNav));
  const bool shown = ImGui::Begin(i_spec.id, nullptr, flags);
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);

  SuggestionsResult result;
  if (shown) {
    // Over the panels, also after one of them was clicked.
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
    if (isBlank) {
      drawWords("none", i_spec.empty, i_look.fonts.text, width - 2.0F, i_look);
    }
    if (!i_spec.rows.empty()) {
      ImGui::BeginChild("rows", ImVec2(0.0F, list));
      const float room = ImGui::GetContentRegionAvail().x;
      for (size_t index = 0U; index < i_spec.rows.size(); ++index) {
        const SuggestionRow& row = i_spec.rows[index];
        ImGui::PushID(static_cast<int>(index));
        if (!row.heading.empty()) {
          drawWords("heading", row.heading, smallFont(i_look), room, i_look);
        }
        const bool selected = i_spec.selected == index;
        if (drawRow(row, selected, room, i_look)) {
          result.picked = index;
        }
        if (selected && i_spec.reveal) {
          ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
        }
        ImGui::PopID();
      }
      ImGui::EndChild();
    }
    if (!i_spec.note.empty()) {
      const ImVec2 at = ImGui::GetCursorScreenPos();
      drawWords("note", i_spec.note, smallFont(i_look), width - 2.0F, i_look);
      if (!i_spec.rows.empty()) {
        Draw::fill({at, ImVec2(at.x + width - 2.0F, at.y + 1.0F)},
                   Draw::color(i_look, COLOR_TOKEN_LINE));
      }
    }
    // While an item is held, as one is from the frame of the press, the window
    // does not count as hovered unless that is asked for.
    result.pressed = !isBlank && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                     ImGui::IsWindowHovered(static_cast<ImGuiHoveredFlags>(
                         static_cast<uint32_t>(ImGuiHoveredFlags_ChildWindows) |
                         static_cast<uint32_t>(
                             ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)));
    ImGui::PopStyleVar();
  }
  ImGui::End();
  return result;
}

}  // namespace iv::ui
