#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"

#include <utility>
#include <variant>

#include "iv/adbdevicejobs/AdbDeviceJobsClient.h"

namespace iv::adbdevicejobs {

AdbDeviceJobsHub::AdbDeviceJobsHub(io::Router& o_router,
                                   const JobTimes& i_times)
    : m_router(o_router),
      m_news([this] { publish(); }),
      m_jobs(o_router.add<AdbDeviceJobsUpdate>(
          m_news, [&i_times](io::Reply<AdbDeviceJobsMsg> i_self) {
            return AdbDeviceJobsUpdate::initial(std::move(i_self), i_times);
          })) {}

uint32_t AdbDeviceJobsHub::join(AdbDeviceJobsClient& o_client) {
  uint32_t client = 0U;
  {
    const std::lock_guard lock(m_mutex);
    client = m_next++;
    m_members[client] = &o_client;
  }
  post(JobsJoin{client});
  return client;
}

void AdbDeviceJobsHub::leave(const uint32_t i_client) {
  {
    const std::lock_guard lock(m_mutex);
    m_members.erase(i_client);
  }
  post(JobsLeave{i_client});
}

void AdbDeviceJobsHub::post(AdbDeviceJobsMsg i_msg) {
  m_router.post(m_jobs, std::move(i_msg));
}

void AdbDeviceJobsHub::publish() {
  for (AdbDeviceJobsNews& news : m_news.drain()) {
    const uint32_t client = std::visit(
        [](const auto& i_one) -> uint32_t { return i_one.client; }, news);
    const std::lock_guard lock(m_mutex);
    const auto found = m_members.find(client);
    if (found != m_members.end()) {
      found->second->take(news);
    }
  }
}

}  // namespace iv::adbdevicejobs
