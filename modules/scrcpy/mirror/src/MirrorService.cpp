#include "iv/scrcpy/mirror/MirrorService.h"

#include <ctime>
#include <random>
#include <utility>
#include <vector>

#include "iv/base/Log.h"

namespace iv::scrcpy {
namespace {

// The time of a copied file, in seconds since 1970.
uint32_t now() { return static_cast<uint32_t>(std::time(nullptr)); }

}  // namespace

MirrorService::MirrorService(MirrorHub& o_hub,
                             ports::VideoSink* const i_decoder,
                             std::function<void()> i_wake)
    : m_hub(o_hub), m_wake(std::move(i_wake)) {
  m_mirror = m_hub.join(*this, i_decoder);
}

MirrorService::~MirrorService() {
  m_hub.leave(m_mirror);  // no news comes after this
}

void MirrorService::start(const MirrorRequest& i_request) {
  IV_LOG_INFO("starting the mirror of device {}, display {}", i_request.serial,
              i_request.displayId);
  // A scid keeps the sockets of two mirrors on one device apart. 31 bits, as
  // scrcpy has it.
  std::random_device random;
  m_hub.post(HubStart{m_mirror, i_request, random() & 0x7FFFFFFFU, now()});
}

void MirrorService::stop() {
  IV_LOG_INFO("stopping the mirror");
  m_hub.post(HubStop{m_mirror});
}

void MirrorService::send(ControlMessage i_message) {
  m_hub.post(HubControl{m_mirror, std::move(i_message)});
}

void MirrorService::listDisplays(const std::string& i_serial,
                                 const uint64_t i_ticket) {
  m_hub.post(HubListDisplays{m_mirror, i_serial, i_ticket});
}

std::vector<MirrorEvent> MirrorService::drain() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_events, {});
}

void MirrorService::take(MirrorHubNews& i_news) {
  HubEvent& news = std::get<HubEvent>(i_news);
  {
    const std::lock_guard lock(m_mutex);
    m_events.push_back(std::move(news.event));
  }
  m_wake();
}

}  // namespace iv::scrcpy
