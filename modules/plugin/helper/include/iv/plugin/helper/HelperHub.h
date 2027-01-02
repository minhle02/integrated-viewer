#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>

#include "iv/adbdevicejobs/JobStream.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/plugin/core/Helpers.h"
#include "iv/plugin/helper/HelperProcessesUpdate.h"

namespace iv::plugin {

// The helpers of the plugins as processes of this machine: it adds
// HelperProcessesUpdate to the router of the loop, and gives each helper a
// stream that the plugins read on the UI thread. Make it before the loop
// starts: it outlives the loop's run.
class HelperHub final : public ProcessHelpers {
 public:
  // i_wake asks the UI for a frame, on any thread, when bytes of a helper
  // came. It must not throw.
  HelperHub(io::Router& o_router, std::function<void()> i_wake);
  HelperHub(const HelperHub&) = delete;
  HelperHub& operator=(const HelperHub&) = delete;
  HelperHub(HelperHub&&) = delete;
  HelperHub& operator=(HelperHub&&) = delete;
  // Ends each helper that runs.
  ~HelperHub() override;

  std::shared_ptr<DeviceStream> spawn(ProcessRequest i_request) override;
  void useAdb(bool i_remote) override;
  bool serveAdb(const DeviceStream& i_stream) override;
  bool serveMirrors(const DeviceStream& i_stream) override;
  void dropMirrors() override;
  bool adbConnected(const DeviceStream& i_stream) const override;

 private:
  // Gives the news to the streams. On the loop's thread.
  void publish();
  std::shared_ptr<adbdevicejobs::JobStream> streamOf(uint32_t i_helper);
  // The helper of the stream, with all that was written to it on its way.
  // Nothing if it ended.
  std::optional<uint32_t> flushed(const DeviceStream& i_stream);

  io::Router& m_router;
  std::function<void()> m_wake;
  io::Outbox<HelperProcessesNews> m_news;
  io::FeatureHandle<HelperProcessesUpdate> m_feature;

  mutable std::mutex m_mutex;  // of what follows
  std::map<uint32_t, std::shared_ptr<adbdevicejobs::JobStream>> m_streams;
  // The stream that spawn gave for each helper.
  std::map<uint32_t, const DeviceStream*> m_views;
  // The helpers that said they reach their source.
  std::set<uint32_t> m_connected;
  uint32_t m_next = 1U;
};

}  // namespace iv::plugin
