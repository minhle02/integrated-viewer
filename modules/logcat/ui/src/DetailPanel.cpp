#include "iv/logcat/ui/DetailPanel.h"

#include <imgui.h>

#include <format>
#include <string>
#include <string_view>

#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/EmptyState.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

constexpr float LABEL_WIDTH = 48.0F;

// Named, so that the two cannot be swapped unnoticed.
struct Field {
  std::string_view label;
  std::string_view value;
};

// A label and its value, starting at i_at from the left.
void field(const float i_at, const Field& i_field, const ui::Look& i_look) {
  ImGui::SetCursorPosX(i_at);
  ui::Text::draw({.text = i_field.label, .kind = ui::TEXT_KIND_DIM}, i_look);
  ImGui::SameLine(i_at + LABEL_WIDTH);
  ui::Text::draw({.text = i_field.value, .monospace = true}, i_look);
}

}  // namespace

void DetailPanel::draw(const LogState& i_log,
                       const std::span<const std::filesystem::path> i_files,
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
  const float left = ImGui::GetCursorPosX();
  const float right = left + ImGui::GetContentRegionAvail().x / 2.0F;
  const std::string file = row.id.segment < i_files.size()
                               ? Format::fileName(i_files[row.id.segment])
                               : std::string();

  field(left, {"Time", RowText::of(row, row.time)}, i_look);
  ImGui::SameLine();
  field(right, {"Level", RowText::of(row, row.levelText)}, i_look);
  field(left, {"PID", RowText::of(row, row.pid)}, i_look);
  ImGui::SameLine();
  field(right, {"TID", RowText::of(row, row.tid)}, i_look);
  field(left, {"Tag", RowText::of(row, row.tag)}, i_look);
  ImGui::SameLine();
  field(right, {"File", file}, i_look);

  ImGui::Dummy(ImVec2(0.0F, ui::SPACING_8));
  ui::Text::draw(
      {.text = RowText::of(row, row.message), .monospace = true, .wrap = true},
      i_look);
  ImGui::EndChild();
  ImGui::PopStyleVar();
}

}  // namespace iv::logcat
