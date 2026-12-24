#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "iv/logcat/api/Panel.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/rows/Highlighter.h"
#include "iv/logcat/client/TableControl.h"

namespace iv::logcat {

// The sections of the state, each sent on its own.
enum SectionKind : uint8_t {
  SECTION_KIND_FILES = 0,
  SECTION_KIND_FILTERS,
  SECTION_KIND_LOG,
  SECTION_KIND_SEARCH,
  SECTION_KIND_STREAM,
  SECTION_KIND_BOOKMARKS,
  SECTION_KIND_NOTICES,
  SECTION_KIND_USER_COLORS,
  SECTION_KIND_MAX,
};

// The app's state as a State of schema/view.fbs. The same state gives the same
// bytes, so whoever sends them can tell what has changed.
class StateWriter {
 public:
  // Whether there are devices to stream from.
  explicit StateWriter(const bool i_offersStreams);

  std::vector<std::byte> write(
      const SectionKind i_kind, const AppState& i_state,
      const std::array<TableControl, PANEL_MAX>& i_tables);

 private:
  bool m_offersStreams;
  // They keep their patterns compiled from one write to the next.
  std::array<Highlighter, PANEL_MAX> m_highlighters;
};

}  // namespace iv::logcat
