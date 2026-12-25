#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <vector>

#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"
#include "iv/scrcpy/mirror/MirrorTimes.h"

namespace iv::scrcpy {

class MirrorService;

// The mirrors of a program on its device loop: it adds MirrorHubUpdate to the
// router, and gives the hub's news to the mirror services. Make it before the
// services and before the loop starts: it outlives both.
//
//   auto loop = platform::ProgramLoop::make();
//   scrcpy::MirrorHub hub((*loop)->router(), server);
//   scrcpy::MirrorService mirror(hub, decoder, wake);
//   const auto running = (*loop)->start();  // last, so that it ends first
class MirrorHub {
 public:
  // i_server is the file of the scrcpy server.
  MirrorHub(io::Router& o_router, std::vector<std::byte> i_server,
            const MirrorTimes& i_times = {});
  MirrorHub(const MirrorHub&) = delete;
  MirrorHub& operator=(const MirrorHub&) = delete;
  MirrorHub(MirrorHub&&) = delete;
  MirrorHub& operator=(MirrorHub&&) = delete;
  ~MirrorHub() = default;

  // For MirrorService. Any thread.
  uint32_t join(MirrorService& o_service, ports::VideoSink* i_decoder);
  // After it returns, the service gets no more news. Its work ends.
  void leave(uint32_t i_mirror);
  void post(MirrorHubMsg i_msg);

 private:
  // Gives the news to the services. On the loop's thread.
  void publish();

  io::Router& m_router;
  io::Outbox<MirrorHubNews> m_news;
  io::FeatureHandle<MirrorHubUpdate> m_hub;

  std::mutex m_mutex;  // of the members: held while one takes news
  std::map<uint32_t, MirrorService*> m_members;
  uint32_t m_next = 1U;
};

}  // namespace iv::scrcpy
