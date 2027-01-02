#include "WebDrop.h"

#include <utility>

#include "iv/ports/FileRefs.h"

namespace iv::web {

WebDrop::WebDrop(platform::PickedFiles& o_files,
                 std::function<void(logcat::AppMsg)> i_send,
                 std::function<void()> i_showFilesTab,
                 std::function<void()> i_wake)
    // It asks for the drag only while it draws, when m_browser is made.
    : m_drop({.dragAt = [this]() -> std::optional<logcat::DropPoint> {
                if (const auto at = m_browser.dragAt()) {
                  return logcat::DropPoint{at->x, at->y};
                }
                return std::nullopt;
              },
              .send = std::move(i_send),
              .showFilesTab = std::move(i_showFilesTab)}),
      m_browser(
          o_files,
          [this](const platform::BrowserPlace i_at) {
            return m_drop.accepts({i_at.x, i_at.y});
          },
          [this](platform::BrowserDrop i_dropped) {
            m_drop.dropped(
                {ports::FileRefs::of(ports::VOLUME_ID_FILES, i_dropped.files),
                 std::move(i_dropped.folders)});
          },
          std::move(i_wake)) {}

}  // namespace iv::web
