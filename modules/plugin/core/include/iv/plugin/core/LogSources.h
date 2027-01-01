#pragma once

// The sources of logs that plugins add, as the plugins get them: a port. The
// window gives it. A source is a list of files, and the engine that reads them.

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "iv/plugin/core/DeviceStream.h"

namespace iv::plugin {

// A source that a plugin adds.
struct LogSourceSpec {
  std::string plugin{};  // who adds it
  std::string title{};   // the name that the user sees
  // In time order, oldest first. With no engine: paths, as tempFiles.create
  // gives them, and on desktop any full path. With one: names that it knows.
  std::vector<std::string> files{};
  // The helper that carries the messages of an engine, which reads the files:
  // in its input and output, each message after its length, 4 bytes with the
  // least first. Null: the engine of the app reads them.
  std::shared_ptr<DeviceStream> engine{};
  // Takes each line of the error output of the helper. Not called after the
  // source is removed.
  std::function<void(std::string_view)> log{};
};

// Why the log of a source no longer shows.
enum LogSourceEnd : uint8_t {
  LOG_SOURCE_END_REPLACED = 0,  // another log shows, or none: it can open again
  LOG_SOURCE_END_LOST,          // its engine is gone, and the source with it
  LOG_SOURCE_END_MAX,
};

struct LogSourceClosed {
  uint64_t source = 0U;
  LogSourceEnd end = LOG_SOURCE_END_REPLACED;
};

// Calls come on the UI thread and return at once. How a source ends comes in a
// later frame, with PluginHost::logSourceClosed.
class LogSources {
 public:
  // The reasons that a plugin tells apart.
  static constexpr std::string_view NOT_OWN =
      "a file is not a temporary file of this plugin";
  static constexpr std::string_view LOST = "lost";

  LogSources() = default;
  LogSources(const LogSources&) = delete;
  LogSources& operator=(const LogSources&) = delete;
  virtual ~LogSources() = default;

  // Adds a source, and shows nothing yet. Gives its number, which no other
  // source gets, or the reason.
  virtual std::expected<uint64_t, std::string> add(LogSourceSpec i_spec) = 0;
  // Shows the log of the source, in place of what shows. The reason if the
  // source is gone.
  virtual std::expected<void, std::string> open(uint64_t i_source) = 0;
  // Ends the source, with its helper. Its log closes if it shows. Nothing if
  // the source is gone.
  virtual void remove(uint64_t i_source) = 0;
};

}  // namespace iv::plugin
