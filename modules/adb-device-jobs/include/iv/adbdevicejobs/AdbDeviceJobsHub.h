#pragma once

#include <cstdint>
#include <map>
#include <mutex>

#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"

namespace iv::adbdevicejobs {

class AdbDeviceJobsClient;

// The device jobs of a program on its device loop: it adds
// AdbDeviceJobsUpdate to the router, and gives the news to the clients. Make
// it before the clients and before the loop starts: it outlives both.
//
//   auto loop = platform::ProgramLoop::make();
//   adbdevicejobs::AdbDeviceJobsHub jobs((*loop)->router());
//   adbdevicejobs::AdbDeviceJobsClient client(jobs, wake);
//   const auto running = (*loop)->start();  // last, so that it ends first
class AdbDeviceJobsHub {
 public:
  explicit AdbDeviceJobsHub(io::Router& o_router, const JobTimes& i_times = {});
  AdbDeviceJobsHub(const AdbDeviceJobsHub&) = delete;
  AdbDeviceJobsHub& operator=(const AdbDeviceJobsHub&) = delete;
  AdbDeviceJobsHub(AdbDeviceJobsHub&&) = delete;
  AdbDeviceJobsHub& operator=(AdbDeviceJobsHub&&) = delete;
  ~AdbDeviceJobsHub() = default;

  // For AdbDeviceJobsClient. Any thread.
  uint32_t join(AdbDeviceJobsClient& o_client);
  // After it returns, the client gets no more news. Its work ends.
  void leave(uint32_t i_client);
  void post(AdbDeviceJobsMsg i_msg);

 private:
  // Gives the news to the clients. On the loop's thread.
  void publish();

  io::Router& m_router;
  io::Outbox<AdbDeviceJobsNews> m_news;
  io::FeatureHandle<AdbDeviceJobsUpdate> m_jobs;

  std::mutex m_mutex;  // of the members: held while one takes news
  std::map<uint32_t, AdbDeviceJobsClient*> m_members;
  uint32_t m_next = 1U;
};

}  // namespace iv::adbdevicejobs
