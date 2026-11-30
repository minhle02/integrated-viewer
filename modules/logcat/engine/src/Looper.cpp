#include "iv/logcat/engine/Looper.h"

#include <utility>

namespace iv::logcat {

void Looper::post(Message i_message) {
  {
    const std::lock_guard lock(m_mutex);
    if (!m_messages) {
      return;
    }
    m_messages->push_back(std::move(i_message));
  }
  m_wake.notify_one();
}

void Looper::loop(Handler& i_handler) {
  while (true) {
    std::optional<Message> message;
    {
      std::unique_lock lock(m_mutex);
      m_wake.wait(lock, [this] { return !m_messages || !m_messages->empty(); });
      message = takeMessage();
    }
    if (!message) {
      return;  // quit
    }
    i_handler.handle(std::move(*message));
  }
}

bool Looper::loopOnce(Handler& i_handler) {
  std::optional<Message> message;
  {
    const std::lock_guard lock(m_mutex);
    message = takeMessage();
  }
  if (!message) {
    return false;
  }
  i_handler.handle(std::move(*message));
  return true;
}

void Looper::quit() {
  std::optional<Messages> dropped;
  {
    const std::lock_guard lock(m_mutex);
    dropped.swap(m_messages);
  }
  m_wake.notify_all();
  // The dropped messages are destroyed here, outside the lock.
}

std::optional<Message> Looper::takeMessage() {
  if (!m_messages || m_messages->empty()) {
    return std::nullopt;
  }
  std::optional<Message> message(std::move(m_messages->front()));
  m_messages->pop_front();
  return message;
}

}  // namespace iv::logcat
