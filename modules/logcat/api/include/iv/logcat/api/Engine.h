#pragma once

#include <expected>
#include <vector>

#include "iv/logcat/api/Event.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/RequestError.h"

namespace iv::logcat {

// The app's view of an engine, wherever it runs.
class Engine {
 public:
  Engine() = default;
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;
  virtual ~Engine() = default;

  // Queues a request, or says why it is wrong in itself. Does not wait for the
  // engine to handle it.
  virtual std::expected<void, RequestError> post(Request i_request) = 0;

  // Takes the waiting events, oldest first. Any thread may call it.
  virtual std::vector<Event> drain() = 0;
};

}  // namespace iv::logcat
