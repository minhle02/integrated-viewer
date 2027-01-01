#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/Event.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/core/Filter.h"

namespace iv::bridge {

// Shows the app one engine, while the files that it opens choose the one that
// reads them: those of the HOST volume the remote engine, all others the local
// one. An open that changes the engine closes what the other one had open.
//
// Each engine numbers its loads, and keeps its layers of filters. So the switch
// gives the events the numbers that the app counts, and gives the layers that
// outlive an open to the engine that it changes to.
//
// All calls are on the UI thread.
class EngineSwitch final : public logcat::Engine {
 public:
  // i_local must outlive this object. i_wake is called when the switch itself
  // has events. It must not throw.
  EngineSwitch(logcat::Engine& i_local, std::function<void()> i_wake);

  // The files of HOST that are opened from now on are read by i_remote, which
  // must stay until it is removed. What is open stays open.
  void setRemote(logcat::Engine& i_remote);

  // i_remote goes: after this call it is not touched again. If it reads what is
  // open, the app gets the events that it gave, then why it went, as an
  // EngineError of the load: until the next open there is no engine, and what
  // is asked of it meanwhile gets no answer.
  void removeRemote(logcat::Engine& i_remote, const std::string& i_why);

  // Refuses only what is wrong in itself, and files of HOST together with
  // others. That an engine is missing or lost is told with an event.
  std::expected<void, logcat::RequestError> post(
      logcat::Request i_request) override;

  // The events of the engine that reads what is open. Those of others are
  // dropped, and those of its earlier loads.
  std::vector<logcat::Event> drain() override;

 private:
  // A request that starts a load: OpenFiles or CloseSession.
  std::expected<void, logcat::RequestError> start(logcat::Request i_request);
  // Makes i_target the active engine.
  void change(logcat::Engine& i_target);
  void closeActive();
  // Moves the events that the active engine gave since the last call to the end
  // of o_events, with the numbers that the app counts.
  void take(std::vector<logcat::Event>& o_events);
  // Each scan that waits gets an answer, as its engine gives none any more.
  void endScans(const std::string& i_why);
  void endScan(uint64_t i_ticket, const std::string& i_why);
  void fail(base::Error i_error);

  logcat::Engine* m_local;
  logcat::Engine* m_remote = nullptr;  // for the next files of HOST
  logcat::Engine* m_active;            // null: the one that read was removed
  // The loads that were asked of each engine, which is how it counts them.
  std::unordered_map<logcat::Engine*, uint64_t> m_loads;
  // The newest load, as the app counts them.
  uint64_t m_run = 0U;
  // The last of each layer that an open does not empty.
  std::array<std::optional<logcat::SetLayer>, logcat::LAYER_MAX> m_layers;
  std::set<uint64_t> m_scans;        // the tickets of scans with no answer
  std::vector<logcat::Event> m_own;  // the events of the switch itself
  std::function<void()> m_wake;
};

}  // namespace iv::bridge
