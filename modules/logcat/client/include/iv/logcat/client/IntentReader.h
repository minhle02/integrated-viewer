#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "iv/logcat/api/Panel.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/copy/CopyAs.h"
#include "iv/logcat/client/TableControl.h"

namespace iv::logcat {

// Messages for the app as they are, to be sent in order.
struct AppMessages {
  std::vector<AppMsg> msgs;
};
// Something done to a table.
struct TableAsked {
  Panel panel = PANEL_LOG;
  TableGesture gesture;
};
// These need the app's state to become a message.
struct CopyAsked {
  Panel panel = PANEL_LOG;
  CopyAs as;
};
struct BookmarkRowAsked {
  Panel panel = PANEL_LOG;
  uint64_t row = 0U;
};
struct StreamSaveAsked {};

using ReadIntent = std::variant<AppMessages, TableAsked, CopyAsked,
                                BookmarkRowAsked, StreamSaveAsked>;

// The intents of schema/view.fbs.
class IntentReader {
 public:
  // Nothing for bytes that are not an intent, or hold a value this side does
  // not take, such as a filter that would match every line.
  static std::optional<ReadIntent> read(std::span<const std::byte> i_bytes);
};

}  // namespace iv::logcat
