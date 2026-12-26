#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "iv/plugin/core/DeviceStream.h"

namespace iv::plugin {

// A program that a plugin starts as its helper, found already.
struct ProcessRequest {
  // A full path.
  std::filesystem::path program;
  std::vector<std::string> args;
  // Where it starts.
  std::filesystem::path folder;
  // Names and values that it gets on top of the app's environment.
  std::vector<std::pair<std::string, std::string>> environment;
};

// Starts the helpers of the plugins as processes of this machine: the port of
// helper.spawnProcess, on desktop. Used on the UI thread.
class ProcessHelpers {
 public:
  // The most helpers that run at once, of all plugins.
  static constexpr size_t MOST_RUNNING = 16U;
  // The most bytes that wait in each direction of a helper.
  static constexpr size_t MOST_WAITING = size_t{16} << 20U;

  ProcessHelpers() = default;
  ProcessHelpers(const ProcessHelpers&) = delete;
  ProcessHelpers& operator=(const ProcessHelpers&) = delete;
  virtual ~ProcessHelpers() = default;

  // Starts the program. Its output comes on STREAM_CHANNEL_STDOUT and its
  // errors on STREAM_CHANNEL_STDERR, with its exit code at the end. The stream
  // opens, or ends with the reason. Its close ends the programs that it
  // started too. None: MOST_RUNNING run already.
  virtual std::shared_ptr<DeviceStream> spawn(ProcessRequest i_request) = 0;
};

// The helpers that a window gives to its plugins. A null one: the call of its
// platform gives "failed".
struct PluginHelpers {
  ProcessHelpers* processes = nullptr;
};

}  // namespace iv::plugin
