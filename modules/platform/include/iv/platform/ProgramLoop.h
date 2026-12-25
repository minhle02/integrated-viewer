#pragma once

#include <expected>
#include <memory>
#include <utility>

#include "iv/base/Error.h"
#include "iv/io/DeviceLoop.h"
#include "iv/io/Router.h"
#include "iv/platform/InlineExecutor.h"
#include "iv/platform/ThreadPool.h"

namespace iv::platform {

// The device loop of a program, with the executors that its tasks go to.
// Desktop: an io::ThreadLoop on a PollReactor that reaches the local adb
// server, and a CPU pool for the video decoders. Web: a BrowserLoop, made on
// the main thread. Its CPU tasks run inline: the browser decodes the video.
//
//   auto loop = ProgramLoop::make();
//   device::AdbDeviceService devices(loop->router(), ...);  // the features
//   const auto running = loop->start();  // after them, so it ends first
class ProgramLoop {
 public:
  // Stops the loop when it ends, before the features that were made before it.
  class Running {
   public:
    explicit Running(ProgramLoop& o_loop) : m_loop(&o_loop) {}
    Running(const Running&) = delete;
    Running& operator=(const Running&) = delete;
    Running(Running&& o_other) noexcept
        : m_loop(std::exchange(o_other.m_loop, nullptr)) {}
    Running& operator=(Running&&) = delete;
    ~Running() {
      if (m_loop != nullptr) {
        m_loop->shutdown();
      }
    }

   private:
    ProgramLoop* m_loop;
  };

  static std::expected<std::unique_ptr<ProgramLoop>, base::Error> make();

  ProgramLoop(const ProgramLoop&) = delete;
  ProgramLoop& operator=(const ProgramLoop&) = delete;
  ProgramLoop(ProgramLoop&&) = delete;
  ProgramLoop& operator=(ProgramLoop&&) = delete;
  ~ProgramLoop();

  io::Router& router() { return m_loop->router(); }
  // For an owner that starts and stops the loop itself. Its shutdown leaves
  // the worker running until this object's own.
  io::DeviceLoop& deviceLoop() { return *m_loop; }
  // Call once, after the features are added.
  [[nodiscard]] Running start();
  // Stops the loop, then the executors: no task runs after it returns. Safe to
  // call again.
  void shutdown();

 private:
  // The threads of the CPU pool on desktop: one decoder each, for the two
  // mirrors of the integrated app.
  static constexpr uint32_t CPU_THREADS = 2U;

  ProgramLoop();

  // The file worker: the start of the adb server, and the files of the logs.
  ThreadPool m_worker;
  std::unique_ptr<ThreadPool> m_cpu;       // desktop only
  InlineExecutor m_inline;                 // the CPU of the web
  std::unique_ptr<io::DeviceLoop> m_loop;  // uses the executors
};

}  // namespace iv::platform
