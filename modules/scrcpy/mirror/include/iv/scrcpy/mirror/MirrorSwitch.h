#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/scrcpy/api/Mirror.h"

namespace iv::scrcpy {

// The mirror of the app where there are two: the built-in one, and one that a
// backend shares. The app sees one Mirror, and the events of both. On the UI
// thread only.
class MirrorSwitch final : public Mirror {
 public:
  // The mirrors must outlive this object. o_shared may be null, where nothing
  // offers one: a start of it then ends with an error. i_usesShared says which
  // one the user wants now. It is asked at each start and each list of
  // displays: a mirror that runs stays with the one that it started on. i_wake
  // is called when this object has an event of its own. i_fault says why the
  // shared one cannot start now, which ends a start of it at once. None: it
  // always can.
  MirrorSwitch(Mirror& o_builtIn, Mirror* o_shared,
               std::function<bool()> i_usesShared, std::function<void()> i_wake,
               std::function<std::optional<std::string>()> i_fault = {});

  void start(const MirrorRequest& i_request) override;
  void stop() override;
  void send(ControlMessage i_message) override;
  void listDisplays(const std::string& i_serial,
                    const uint64_t i_ticket) override;
  std::vector<MirrorEvent> drain() override;

 private:
  // The one that the user wants, or why it cannot start.
  std::expected<Mirror*, base::Error> wanted() const;
  void tell(MirrorEvent i_event);

  Mirror& m_builtIn;
  Mirror* m_shared;
  std::function<bool()> m_usesShared;
  std::function<void()> m_wake;
  std::function<std::optional<std::string>()> m_fault;
  Mirror* m_running = nullptr;  // got the last start, and no stop after it
  std::vector<MirrorEvent> m_events;  // of this object
};

}  // namespace iv::scrcpy
