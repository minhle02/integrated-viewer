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

  // Where the app's connections to the adb server go: to this machine, or to a
  // remote source. Each open one ends. Remote, with no helper from serveAdb,
  // none opens.
  virtual void useAdb(bool /*i_remote*/) {}
  // The helper of i_stream, a stream that spawn gave, serves the remote
  // source. Its output is no longer the stream's: the caller reads only its
  // errors and its end. False: no helper of i_stream runs.
  virtual bool serveAdb(const DeviceStream& /*i_stream*/) { return false; }
  // The same for the mirrors of the window. One helper can serve both.
  virtual bool serveMirrors(const DeviceStream& /*i_stream*/) { return false; }
  // No helper serves the mirrors, until the next serveMirrors.
  virtual void dropMirrors() {}
  // The helper of i_stream, which serves, last said that it reaches its
  // source. False until it says so.
  virtual bool adbConnected(const DeviceStream& /*i_stream*/) const {
    return false;
  }
};

// A script that a plugin starts as its helper in a Worker of the page.
struct WorkerRequest {
  // The path of the asset, for the messages, and its bytes.
  std::string script;
  std::string bytes;
  std::vector<std::string> args;
  // The plugin's folder and the paths of its assets: the page gives the Worker
  // a URL for each asset of a plugin that a site offers.
  std::string folder;
  std::vector<std::string> assets;
};

// Starts the helpers of the plugins as Workers of the page: the port of
// helper.spawnWorker, on the web. Used on the UI thread.
class WorkerHelpers {
 public:
  static constexpr size_t MOST_RUNNING = ProcessHelpers::MOST_RUNNING;
  static constexpr size_t MOST_WAITING = ProcessHelpers::MOST_WAITING;

  WorkerHelpers() = default;
  WorkerHelpers(const WorkerHelpers&) = delete;
  WorkerHelpers& operator=(const WorkerHelpers&) = delete;
  virtual ~WorkerHelpers() = default;

  // Starts the script. What it posts comes on STREAM_CHANNEL_STDOUT, and its
  // console.error lines on STREAM_CHANNEL_STDERR. A close() of the Worker
  // ends the stream with the code 0; an error that it does not catch ends it
  // with the reason. None: MOST_RUNNING run already.
  virtual std::shared_ptr<DeviceStream> spawn(WorkerRequest i_request) = 0;
};

// The helpers that a window gives to its plugins. A null one: the call of its
// platform gives "failed".
struct PluginHelpers {
  ProcessHelpers* processes = nullptr;  // desktop
  WorkerHelpers* workers = nullptr;     // the web
};

}  // namespace iv::plugin
