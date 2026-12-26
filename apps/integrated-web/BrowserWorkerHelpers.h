#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "iv/plugin/core/Helpers.h"

namespace iv::scrcpy {

// The helpers of the plugins as Workers of the page (BrowserWorker): the port
// of helper.spawnWorker. Each Worker gives a JobStream, which the plugins read
// as a stream. On the main thread, where the frames and the Workers' messages
// run.
class BrowserWorkerHelpers final : public plugin::WorkerHelpers {
 public:
  // i_wake asks the page for a frame when a Worker gave something.
  explicit BrowserWorkerHelpers(std::function<void()> i_wake);
  BrowserWorkerHelpers(const BrowserWorkerHelpers&) = delete;
  BrowserWorkerHelpers& operator=(const BrowserWorkerHelpers&) = delete;
  // Ends each Worker that runs.
  ~BrowserWorkerHelpers() override;

  std::shared_ptr<plugin::DeviceStream> spawn(
      plugin::WorkerRequest i_request) override;

 private:
  class Run;

  std::function<void()> m_wake;
  std::vector<std::unique_ptr<Run>> m_runs;
};

}  // namespace iv::scrcpy
