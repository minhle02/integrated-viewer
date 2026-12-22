#include "iv/logcat/ui/DetailPanel.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/SelectableText.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

constexpr float LABEL_WIDTH = 48.0F;
// Between the two columns.
constexpr float COLUMN_GAP = ui::SPACING_16;

// Named, so that the two cannot be swapped unnoticed.
struct Field {
  const char* label;
  std::string_view value;
};

// The fields above the message, in the order they are read: in pairs when two
// columns fit, else one under the other.
constexpr size_t FIELD_COUNT = 6U;
using Fields = std::array<Field, FIELD_COUNT>;

ui::SelectableTextSpec valueOf(const Field& i_field, const float i_width) {
  return {.id = i_field.label,
          .text = i_field.value,
          .monospace = true,
          .width = i_width};
}

// A label and its value, starting at i_at from the left, i_width wide in all.
void field(const float i_at, const float i_width, const Field& i_field,
           const ui::Look& i_look) {
  ImGui::SetCursorPosX(i_at);
  ui::Text::draw({.text = i_field.label, .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(i_at + LABEL_WIDTH);
  ui::SelectableText::draw(
      valueOf(i_field, std::max(1.0F, i_width - LABEL_WIDTH)), i_look);
}

// Whether every value fits on one line in a column i_column wide.
bool fitsInColumns(const Fields& i_fields, const float i_column,
                   const ui::Look& i_look) {
  return std::ranges::all_of(i_fields, [&](const Field& i_field) {
    return LABEL_WIDTH +
               ui::SelectableText::width(valueOf(i_field, 0.0F), i_look) <=
           i_column;
  });
}

void fields(const Fields& i_fields, const ui::Look& i_look) {
  const float left = ImGui::GetCursorPosX();
  const float width = ImGui::GetContentRegionAvail().x;
  const float column = (width - COLUMN_GAP) / 2.0F;
  if (!fitsInColumns(i_fields, column, i_look)) {
    // A value that is still too long goes on more lines.
    for (const Field& each : i_fields) {
      field(left, width, each, i_look);
    }
    return;
  }
  for (size_t index = 0U; index < i_fields.size(); index += 2U) {
    field(left, column, i_fields[index], i_look);
    ImGui::SameLine();
    field(left + column + COLUMN_GAP, column, i_fields[index + 1U], i_look);
  }
}

}  // namespace

void DetailPanel::draw(const LogState& i_log,
                       const std::span<const ports::FileRef> i_files,
                       const ui::Look& i_look) {
  if (!i_log.detail) {
    ui::SidePanel::header("Selected line", i_look);
    ui::EmptyState::draw({.message = "Click a line to see all of it"}, i_look);
    return;
  }
  const Row& row = i_log.detail->line;
  const std::string title =
      std::format("Selected line {}", Format::count(row.lineNumber + 1U));
  ui::SidePanel::header(title, i_look);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(ui::SPACING_8, ui::SPACING_4));
  ImGui::BeginChild("line", ImVec2(0.0F, 0.0F),
                    ImGuiChildFlags_AlwaysUseWindowPadding);
  const std::string file = row.id.segment < i_files.size()
                               ? Format::fileName(i_files[row.id.segment].path)
                               : std::string();
  fields({{{"Time", RowText::time(row)},
           {"Level", RowText::of(row, row.levelText)},
           {"PID", RowText::of(row, row.pid)},
           {"TID", RowText::of(row, row.tid)},
           {"Tag", RowText::of(row, row.tag)},
           {"File", file}}},
         i_look);

  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
  ui::SelectableText::draw({.id = "Message",
                            .text = RowText::of(row, row.message),
                            .monospace = true},
                           i_look);
  ImGui::EndChild();
  ImGui::PopStyleVar();
}

}  // namespace iv::logcat
