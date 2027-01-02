#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/api/Mirror.h"
#include "iv/scrcpy/shared/SharedMirrorUpdate.h"

namespace iv::scrcpy {

// The Mirror port of the app for the mirror that a backend shares with many
// viewers, through the helper of a mirror source. Nothing is started on the
// device. No call waits. Desktop only: the web has BrowserSharedMirror.
class SharedMirror final : public Mirror {
 public:
  // Adds its feature to the router. Make it before the loop starts: it outlives
  // the loop's run, as does the decoder, which is used on the CPU pool.
  // i_decoder may be null: a start then ends with an error. i_wake is called
  // when events are waiting, on any thread. It must not throw.
  SharedMirror(io::Router& o_router, ports::VideoSink* i_decoder,
               std::function<void()> i_wake,
               const SharedMirrorLimits& i_limits = {});
  SharedMirror(const SharedMirror&) = delete;
  SharedMirror& operator=(const SharedMirror&) = delete;
  SharedMirror(SharedMirror&&) = delete;
  SharedMirror& operator=(SharedMirror&&) = delete;
  ~SharedMirror() override = default;

  void start(const MirrorRequest& i_request) override;
  void stop() override;
  void send(ControlMessage i_message) override;
  void listDisplays(const std::string& i_serial,
                    const uint64_t i_ticket) override;
  std::vector<MirrorEvent> drain() override;

 private:
  io::Router& m_router;
  io::Outbox<MirrorEvent> m_events;
  io::FeatureHandle<SharedMirrorUpdate> m_feature;
};

}  // namespace iv::scrcpy
