#include "iv/logcat/engine/ThreadedEngine.h"

#include <memory>
#include <utility>

#include "InputManager.h"
#include "Looper.h"
#include "LooperThread.h"
#include "Session.h"

namespace iv::logcat {

struct ThreadedEngine::Impl {
  // Declared in this order: built top to bottom and destroyed bottom to top, so
  // that the thread stops before the session it calls is destroyed.
  std::shared_ptr<Looper> looper = std::make_shared<Looper>();
  Session session;
  InputManager input{*looper};
  LooperThread thread{*looper, session};

  Impl(const Ports i_ports, const EngineSettings& i_settings,
       std::function<void()> i_wake)
      : session(i_ports, looper, i_settings, std::move(i_wake)) {
    thread.start();
  }

  // Stops the thread before any member is destroyed.
  ~Impl() { thread.shutdown(); }
};

ThreadedEngine::ThreadedEngine(const Ports i_ports,
                               const EngineSettings& i_settings,
                               std::function<void()> i_wake)
    : m_impl(std::make_unique<Impl>(i_ports, i_settings, std::move(i_wake))) {}

ThreadedEngine::~ThreadedEngine() = default;

std::expected<void, RequestError> ThreadedEngine::post(Request i_request) {
  return m_impl->input.post(std::move(i_request));
}

std::vector<Event> ThreadedEngine::drain() { return m_impl->session.drain(); }

}  // namespace iv::logcat
