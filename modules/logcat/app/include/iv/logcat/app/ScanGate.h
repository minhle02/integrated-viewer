#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <unordered_map>
#include <vector>

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/Event.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/RequestError.h"

namespace iv::logcat {

// An engine, with the answers of its scans given to those who asked for them.
// They are not state of the app, so its messages do not carry them. All calls
// are on the UI thread.
class ScanGate final : public Engine {
 public:
  using Done = std::function<void(ScanDone)>;

  // i_engine must outlive this object.
  explicit ScanGate(Engine& i_engine);

  std::expected<void, RequestError> post(Request i_request) override;

  // The events of the engine, without the answers of scans. Those who asked
  // get them during the call.
  std::vector<Event> drain() override;

  // Asks the engine, which answers with a call of i_done. The result is the
  // ticket, which the gate sets in the request, or why the request is wrong.
  std::expected<uint64_t, RequestError> count(CountLinesByTag i_count,
                                              Done i_done);
  std::expected<uint64_t, RequestError> find(FindLines i_find, Done i_done);

  // The lines of a load that are read, as the events said last.
  struct Loaded {
    uint64_t run = 0U;
    uint64_t lineCount = 0U;
  };
  const Loaded& loaded() const { return m_loaded; }

  // The scan goes on, but nobody is told of its answer.
  void forget(const uint64_t i_ticket);

 private:
  std::expected<uint64_t, RequestError> ask(Request i_request,
                                            const uint64_t i_ticket,
                                            Done i_done);

  Engine& m_engine;
  Loaded m_loaded;
  uint64_t m_lastTicket = 0U;
  std::unordered_map<uint64_t, Done> m_asked;
};

}  // namespace iv::logcat
