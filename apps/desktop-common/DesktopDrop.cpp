#include "DesktopDrop.h"

#include <memory>
#include <system_error>
#include <utility>

#include "WindowTask.h"

namespace iv::desktop {

DesktopDrop::DesktopDrop(ui::Window& o_window, ports::Executor& i_pool,
                         std::function<void(logcat::AppMsg)> i_send,
                         std::function<void()> i_showFilesTab)
    : m_window(o_window),
      m_drop({.dragAt = [&o_window]() -> std::optional<logcat::DropPoint> {
                if (const auto at = o_window.dragAt()) {
                  return logcat::DropPoint{at->x, at->y};
                }
                return std::nullopt;
              },
              .send = std::move(i_send),
              .showFilesTab = std::move(i_showFilesTab)}) {
  m_window.onDrop([this, &i_pool](ui::WindowDrop i_drop) {
    if (!m_drop.accepts({i_drop.at.x, i_drop.at.y})) {
      return;
    }
    i_pool.post(std::make_unique<apps::WindowTask>(
        [this, paths = std::move(i_drop.paths)]() mutable {
          return [this, items = sorted(std::move(paths))]() mutable {
            m_drop.dropped(std::move(items));
          };
        },
        m_window.poster()));
  });
}

DesktopDrop::~DesktopDrop() { m_window.onDrop({}); }

logcat::DroppedItems DesktopDrop::sorted(
    std::vector<std::filesystem::path> i_paths) {
  logcat::DroppedItems items;
  for (std::filesystem::path& path : i_paths) {
    std::error_code ignored;
    if (std::filesystem::is_directory(path, ignored)) {
      items.folders.push_back(std::move(path));
    } else {
      items.files.push_back({ports::VOLUME_ID_FILES, std::move(path)});
    }
  }
  return items;
}

}  // namespace iv::desktop
