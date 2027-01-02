#include "iv/scrcpy/shared/SharedMirror.h"

#include <utility>

#include "iv/base/Log.h"

namespace iv::scrcpy {

SharedMirror::SharedMirror(io::Router& o_router,
                           ports::VideoSink* const i_decoder,
                           std::function<void()> i_wake,
                           const SharedMirrorLimits& i_limits)
    : m_router(o_router),
      m_events(std::move(i_wake)),
      m_feature(o_router.add<SharedMirrorUpdate>(
          m_events,
          [i_decoder, &i_limits](io::Reply<SharedMirrorMsg>&& i_self) {
            return SharedMirrorUpdate::initial(std::move(i_self), i_decoder,
                                               i_limits);
          })) {}

void SharedMirror::start(const MirrorRequest& i_request) {
  IV_LOG_INFO("joining the mirror of device {}, display {}", i_request.serial,
              i_request.displayId);
  m_router.post(m_feature, SharedStart{i_request});
}

void SharedMirror::stop() {
  IV_LOG_INFO("leaving the shared mirror");
  m_router.post(m_feature, SharedStop{});
}

void SharedMirror::send(ControlMessage i_message) {
  m_router.post(m_feature, SharedControl{std::move(i_message)});
}

void SharedMirror::listDisplays(const std::string& i_serial,
                                const uint64_t i_ticket) {
  m_router.post(m_feature, SharedListDisplays{i_serial, i_ticket});
}

std::vector<MirrorEvent> SharedMirror::drain() { return m_events.drain(); }

}  // namespace iv::scrcpy
