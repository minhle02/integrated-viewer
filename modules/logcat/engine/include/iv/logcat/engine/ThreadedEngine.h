#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <vector>

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"

namespace iv::logcat {

// An engine that runs on a thread of its own. Creating it starts the thread,
// and destroying it stops the thread.
class ThreadedEngine final : public Engine {
 public:
  // What i_ports refers to must outlive this object, and the tasks it posts.
  // i_wake is called when events are waiting. It must not throw.
  ThreadedEngine(const Ports i_ports, const EngineSettings& i_settings,
                 std::function<void()> i_wake);
  // Stops the thread, then the session. It waits for a log that is still being
  // opened.
  ~ThreadedEngine() override;

  std::expected<void, RequestError> post(Request i_request) override;
  std::vector<Event> drain() override;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::logcat
