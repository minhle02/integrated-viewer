#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/api/Mirror.h"
#include "iv/scrcpy/mirror/MirrorHub.h"

namespace iv::scrcpy {

// One mirror of the program: the Mirror port of the app, on the hub. It posts
// the app's calls to the hub, and takes the hub's news for its events. No call
// waits.
//
// One run of the mirror is at a time: a start ends the run before it.
class MirrorService final : public Mirror {
 public:
  // Joins the hub, which must outlive this object. i_decoder may be null,
  // where there is no decoder: a start then ends with an error. The decoder
  // is used on the CPU pool: it must be made before the loop starts, and end
  // after the loop stops. i_wake is called when events are waiting, on any
  // thread. It must not throw.
  MirrorService(MirrorHub& o_hub, ports::VideoSink* i_decoder,
                std::function<void()> i_wake);
  MirrorService(const MirrorService&) = delete;
  MirrorService& operator=(const MirrorService&) = delete;
  MirrorService(MirrorService&&) = delete;
  MirrorService& operator=(MirrorService&&) = delete;
  // Leaves the hub.
  ~MirrorService() override;

  void start(const MirrorRequest& i_request) override;
  void stop() override;
  void send(ControlMessage i_message) override;
  void listDisplays(const std::string& i_serial,
                    const uint64_t i_ticket) override;
  std::vector<MirrorEvent> drain() override;

 private:
  friend class MirrorHub;

  // The hub's news of this mirror. On the loop's thread.
  void take(MirrorHubNews& i_news);

  MirrorHub& m_hub;
  std::function<void()> m_wake;
  uint32_t m_mirror = 0U;

  std::mutex m_mutex;  // of what follows
  std::vector<MirrorEvent> m_events;
};

}  // namespace iv::scrcpy
