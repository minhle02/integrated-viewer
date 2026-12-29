#pragma once

// The log of the window, as the plugins read it: the port to its scans and to
// the quick filter. The window makes the values: the plugins know nothing of
// logcat.

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/plugin/core/LogFields.h"

namespace iv::plugin {

// A load of a log, and the lines of it that are read. It changes when a line
// comes, and when another log opens.
struct LogMark {
  uint64_t run = 0U;
  uint64_t lines = 0U;
  bool operator==(const LogMark&) const = default;
};

enum LogIdKind : uint8_t {
  LOG_ID_KIND_PID = 0,
  LOG_ID_KIND_TID,
  LOG_ID_KIND_MAX,
};

// An RE2 pattern, which matches a part of a field.
struct LogPattern {
  std::string pattern;
  bool ignoreCase = false;
};

// Which lines to find: those that match all of these.
struct LogFind {
  // By QuickSlot.
  std::array<std::optional<LogPattern>, QUICK_SLOT_MAX> patterns;
  std::string levels;  // their letters, such as "WE". Empty: any
  uint32_t limit = 0U;
};

// How many lines each PID or TID wrote with a tag. The one with the most lines
// is first.
struct LogTagCount {
  std::string tag;
  uint64_t lines = 0U;
  std::vector<uint32_t> ids;
  std::vector<uint64_t> idLines;  // of each of ids
};

struct LogFoundLine {
  std::string time;
  std::optional<int64_t> pid;
  std::optional<int64_t> tid;
  std::string level;  // "I", or empty
  std::string tag;
  std::string message;
  std::string text;  // the search line
};

// Why there is no answer: "no log", "closed" or "failed", as the plugins get
// it, and what the engine said, if anything.
struct LogScanFailure {
  std::string reason;
  std::string message;
};

using LogScanResult = std::variant<LogScanFailure, std::vector<LogTagCount>,
                                   std::vector<LogFoundLine>>;

struct LogScanDone {
  uint64_t ticket = 0U;
  LogMark mark;  // the lines that it covers
  bool cut = false;
  LogScanResult result;
};

// The patterns of the quick filter, by QuickSlot. In an answer, none is an
// empty field. In a change, none is a field that stays, and "" clears one.
using QuickTexts = std::array<std::optional<std::string>, QUICK_SLOT_MAX>;

// Calls come on the UI thread and return at once. The answer of a scan comes in
// a later frame, to PluginHost::finishScan.
class LogAccess {
 public:
  LogAccess() = default;
  LogAccess(const LogAccess&) = delete;
  LogAccess& operator=(const LogAccess&) = delete;
  virtual ~LogAccess() = default;

  // Counts the lines of each tag by PID or by TID. Gives the ticket.
  virtual std::expected<uint64_t, LogScanFailure> count(LogIdKind i_kind) = 0;
  virtual std::expected<uint64_t, LogScanFailure> find(
      const LogFind& i_find) = 0;
  // Nobody waits for the answer any more.
  virtual void forget(uint64_t i_ticket) = 0;

  // The log now.
  virtual LogMark mark() const = 0;

  virtual QuickTexts quickFilter() const = 0;
  // Applies at once.
  virtual void setQuickFilter(const QuickTexts& i_texts) = 0;
};

}  // namespace iv::plugin
