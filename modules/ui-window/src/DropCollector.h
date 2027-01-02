#pragma once

#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

#include "iv/ui/Window.h"

namespace iv::ui {

// Joins the events of one drag over a window, which come one for each place and
// for each thing dropped, into one drop. Private to the window.
class DropCollector {
 public:
  void begin() {
    m_paths.clear();
    m_at.reset();
  }

  void move(const WindowPlace i_at) { m_at = i_at; }

  void add(std::filesystem::path i_path) {
    m_paths.push_back(std::move(i_path));
  }

  // The drag is over: the user dropped, or left the window, which gives no
  // path.
  WindowDrop complete() {
    WindowDrop drop{m_at.value_or(WindowPlace{}), std::move(m_paths)};
    begin();
    return drop;
  }

  // Where the drag is, or nothing while there is none.
  std::optional<WindowPlace> dragAt() const { return m_at; }

 private:
  std::vector<std::filesystem::path> m_paths;
  std::optional<WindowPlace> m_at;
};

}  // namespace iv::ui
