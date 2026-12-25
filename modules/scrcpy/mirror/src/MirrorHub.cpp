#include "iv/scrcpy/mirror/MirrorHub.h"

#include <utility>
#include <variant>

#include "iv/scrcpy/mirror/MirrorService.h"

namespace iv::scrcpy {

MirrorHub::MirrorHub(io::Router& o_router, std::vector<std::byte> i_server,
                     const MirrorTimes& i_times)
    : m_router(o_router),
      m_news([this] { publish(); }),
      m_hub(o_router.add<MirrorHubUpdate>(
          m_news, [&i_server, &i_times](io::Reply<MirrorHubMsg> i_self) {
            return MirrorHubUpdate::initial(std::move(i_self),
                                            std::move(i_server), i_times);
          })) {}

uint32_t MirrorHub::join(MirrorService& o_service,
                         ports::VideoSink* const i_decoder) {
  uint32_t mirror = 0U;
  {
    const std::lock_guard lock(m_mutex);
    mirror = m_next++;
    m_members[mirror] = &o_service;
  }
  post(HubJoin{mirror, i_decoder});
  return mirror;
}

void MirrorHub::leave(const uint32_t i_mirror) {
  {
    const std::lock_guard lock(m_mutex);
    m_members.erase(i_mirror);
  }
  post(HubLeave{i_mirror});
}

void MirrorHub::post(MirrorHubMsg i_msg) {
  m_router.post(m_hub, std::move(i_msg));
}

void MirrorHub::publish() {
  for (MirrorHubNews& news : m_news.drain()) {
    const uint32_t mirror = std::visit(
        [](const auto& i_one) -> uint32_t { return i_one.mirror; }, news);
    const std::lock_guard lock(m_mutex);
    const auto found = m_members.find(mirror);
    if (found != m_members.end()) {
      found->second->take(news);
    }
  }
}

}  // namespace iv::scrcpy
