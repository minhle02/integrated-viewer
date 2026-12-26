#include "iv/logcat/ui/CacheCheckDialog.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>

#include "iv/logcat/ui/Format.h"
#include "iv/ui/Dialog.h"
#include "iv/ui/Progress.h"
#include "iv/ui/Text.h"

namespace iv::logcat {
namespace {

// A check quicker than this shows nothing.
constexpr double SHOWN_AFTER = 0.3;
constexpr float DIALOG_WIDTH = 360.0F;

}  // namespace

std::optional<double> CacheCheckDialog::draw(const FilesState& i_files,
                                             const ui::Look& i_look,
                                             CacheCheckMemory& o_memory) {
  const std::optional<FilesCheck>& checking = i_files.checking;
  if (!checking) {
    o_memory.since.reset();
  } else if (!o_memory.since) {
    o_memory.since = ImGui::GetTime();
  }
  const double waited =
      o_memory.since ? ImGui::GetTime() - *o_memory.since : 0.0;
  const bool open = checking && waited >= SHOWN_AFTER;
  const ui::DialogResult dialog = ui::Dialog::begin({.id = "cache-check",
                                                     .title = "Opening files",
                                                     .open = open,
                                                     .width = DIALOG_WIDTH},
                                                    i_look);
  if (dialog.visible) {
    const uint32_t count = std::max(checking ? checking->fileCount : 1U, 1U);
    const uint32_t index =
        std::min(checking ? checking->fileIndex : 0U, count - 1U);
    const std::string name = index < i_files.open.size()
                                 ? Format::fileName(i_files.open[index].path)
                                 : std::string("the files");
    ui::Text::draw({.text = std::format("Checking the cache of {}", name),
                    .kind = ui::TEXT_KIND_DIM},
                   i_look);
    ui::Progress::draw({.done = static_cast<double>(index) / count,
                        .width = ImGui::GetContentRegionAvail().x},
                       i_look);
    ui::Text::draw({.text = std::format("{} of {} files", index + 1U, count),
                    .kind = ui::TEXT_KIND_DIM},
                   i_look);
    ui::Dialog::end();
  }
  if (checking && !open) {
    return SHOWN_AFTER - waited;
  }
  return std::nullopt;
}

}  // namespace iv::logcat
