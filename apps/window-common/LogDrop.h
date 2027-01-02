#pragma once

#include <functional>
#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/ui/DropZone.h"
#include "iv/ui/Look.h"

namespace iv::apps {

// Files and folders dropped on the log: the sign during the drag, whether a
// place accepts the drop, and what the log is told of it. The platform says
// where the drag is and what was dropped. UI thread only.
class LogDrop {
 public:
  struct Links {
    // Where the drag over the window is, or nothing while there is none.
    std::function<std::optional<logcat::DropPoint>()> dragAt;
    std::function<void(logcat::AppMsg)> send;
    // Shows the Files tab of the side panel of the Logcat page.
    std::function<void()> showFilesTab;
  };

  explicit LogDrop(Links i_links);

  // At the end of each frame, outside any window of Dear ImGui, with the drop
  // zone of this frame (see AppViewResult).
  void draw(const std::optional<logcat::DropZone>& i_zone,
            const ui::Look& i_look);

  // Whether a drop there counts: what the last frame showed decides.
  bool accepts(logcat::DropPoint i_at) const;

  // What a drop that was accepted brought. It may come some frames later, and
  // is dropped if the log no longer accepts any.
  void dropped(logcat::DroppedItems i_items);

 private:
  Links m_links;
  std::optional<logcat::DropZone> m_zone;  // of the last frame
};

}  // namespace iv::apps
