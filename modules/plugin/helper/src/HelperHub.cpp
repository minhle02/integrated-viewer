#include "iv/plugin/helper/HelperHub.h"

#include <algorithm>
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"
#include "iv/plugin/helper/JobDeviceStream.h"

namespace iv::plugin {
namespace {

namespace jobs = adbdevicejobs;

}  // namespace

HelperHub::HelperHub(io::Router& o_router, std::function<void()> i_wake)
    : m_router(o_router),
      m_wake(std::move(i_wake)),
      m_news([this] { publish(); }),
      m_feature(o_router.add<HelperProcessesUpdate>(
          m_news, [](io::Reply<HelperProcessesMsg>&& /*i_self*/) {
            return HelperProcessesState{};
          })) {}

HelperHub::~HelperHub() {
  try {
    std::map<uint32_t, std::shared_ptr<jobs::JobStream>> streams;
    {
      const std::lock_guard lock(m_mutex);
      streams = std::move(m_streams);
    }
    for (const auto& [helper, stream] : streams) {
      stream->setHooks({});  // Lua may hold it longer than the hub lives
      stream->end(jobs::STREAM_FAULT_FAILED, "the app ended the helper");
      m_router.post(m_feature, HelperClose{helper});
    }
  } catch (...) {
    std::terminate();  // no memory to end the helpers
  }
}

std::shared_ptr<DeviceStream> HelperHub::spawn(ProcessRequest i_request) {
  auto stream = std::make_shared<jobs::JobStream>(
      jobs::JobStreamLimits{.waiting = MOST_WAITING, .toSend = MOST_WAITING});
  uint32_t helper = 0U;
  std::vector<std::shared_ptr<jobs::JobStream>> closed;
  {
    const std::lock_guard lock(m_mutex);
    // A helper that the app closed got no news of its end.
    std::erase_if(m_streams, [&closed](const auto& i_entry) {
      if (i_entry.second->state() != jobs::STREAM_STATE_ENDED) {
        return false;
      }
      closed.push_back(i_entry.second);
      return true;
    });
    if (m_streams.size() >= MOST_RUNNING) {
      return nullptr;
    }
    std::erase_if(m_views, [this](const auto& i_entry) {
      return !m_streams.contains(i_entry.first);
    });
    helper = m_next++;
    m_streams[helper] = stream;
  }
  for (const auto& old : closed) {
    old->setHooks({});
  }
  ports::Process process;
  process.program = std::move(i_request.program);
  process.words = std::move(i_request.args);
  process.folder = std::move(i_request.folder);
  process.environment = std::move(i_request.environment);
  m_router.post(m_feature, HelperStart{helper, std::move(process)});
  // After the start: bytes that wait go with the first hook. The hooks hold
  // the router, not this object, and the stream calls them itself.
  io::Router* const router = &m_router;
  const io::FeatureHandle<HelperProcessesUpdate> feature = m_feature;
  jobs::JobStream* const raw = stream.get();
  stream->setHooks(
      {.wake = m_wake,
       .cancel = [router, feature,
                  helper] { router->post(feature, HelperClose{helper}); },
       .toSend =
           [router, feature, helper, raw] {
             std::string bytes;
             const std::optional<bool> ends = raw->takeToSend(bytes);
             if (ends && (!bytes.empty() || *ends)) {
               router->post(feature,
                            HelperWrite{helper, std::move(bytes), *ends});
             }
           },
       .fill =
           [router, feature, helper](const bool i_full) {
             router->post(feature, HelperFill{helper, i_full});
           }});
  auto view = std::make_shared<JobDeviceStream>(std::move(stream));
  {
    const std::lock_guard lock(m_mutex);
    m_views[helper] = view.get();
  }
  return view;
}

void HelperHub::useAdb(const bool i_remote) {
  m_router.post(m_feature, HelperUseAdb{i_remote});
}

bool HelperHub::serveAdb(const DeviceStream& i_stream) {
  const std::optional<uint32_t> helper = flushed(i_stream);
  if (helper) {
    m_router.post(m_feature, HelperServeAdb{*helper});
  }
  return helper.has_value();
}

bool HelperHub::serveMirrors(const DeviceStream& i_stream) {
  const std::optional<uint32_t> helper = flushed(i_stream);
  if (helper) {
    m_router.post(m_feature, HelperServeMirrors{*helper});
  }
  return helper.has_value();
}

void HelperHub::dropMirrors() { m_router.post(m_feature, HelperDropMirrors{}); }

std::optional<uint32_t> HelperHub::flushed(const DeviceStream& i_stream) {
  uint32_t helper = 0U;
  std::shared_ptr<jobs::JobStream> stream;
  {
    const std::lock_guard lock(m_mutex);
    for (const auto& [number, view] : m_views) {
      const auto found = m_streams.find(number);
      // A view that is gone may have had the same address: its stream ended.
      if (view == &i_stream && found != m_streams.end() &&
          found->second->state() != jobs::STREAM_STATE_ENDED) {
        helper = number;
        stream = found->second;
      }
    }
  }
  if (!stream || stream->state() == jobs::STREAM_STATE_ENDED) {
    return std::nullopt;
  }
  // What the plugin wrote goes first.
  std::string bytes;
  const std::optional<bool> ends = stream->takeToSend(bytes);
  if (ends && (!bytes.empty() || *ends)) {
    m_router.post(m_feature, HelperWrite{helper, std::move(bytes), *ends});
  }
  return helper;
}

bool HelperHub::adbConnected(const DeviceStream& i_stream) const {
  const std::lock_guard lock(m_mutex);
  return std::ranges::any_of(
      m_connected, [this, &i_stream](const uint32_t i_helper) {
        const auto view = m_views.find(i_helper);
        return view != m_views.end() && view->second == &i_stream;
      });
}

std::shared_ptr<jobs::JobStream> HelperHub::streamOf(const uint32_t i_helper) {
  const std::lock_guard lock(m_mutex);
  const auto found = m_streams.find(i_helper);
  return found == m_streams.end() ? nullptr : found->second;
}

void HelperHub::publish() {
  for (HelperProcessesNews& news : m_news.drain()) {
    std::visit(mvu::Overloaded{
                   [this](const HelperOpened& i_opened) {
                     if (const auto stream = streamOf(i_opened.helper)) {
                       stream->opened(true);
                     }
                   },
                   [this](const HelperOutput& i_output) {
                     if (const auto stream = streamOf(i_output.helper)) {
                       static_cast<void>(stream->append(
                           i_output.errors ? jobs::STREAM_OUTPUT_STDERR
                                           : jobs::STREAM_OUTPUT_STDOUT,
                           i_output.bytes));
                     }
                   },
                   [this](const HelperSent& i_sent) {
                     const auto stream = streamOf(i_sent.helper);
                     if (!stream) {
                       return;
                     }
                     std::string bytes;
                     const std::optional<bool> ends = stream->takeToSend(bytes);
                     if (ends && (!bytes.empty() || *ends)) {
                       m_router.post(
                           m_feature,
                           HelperWrite{i_sent.helper, std::move(bytes), *ends});
                     }
                   },
                   [this](const HelperAdbStatus& i_status) {
                     {
                       const std::lock_guard lock(m_mutex);
                       if (i_status.connected) {
                         m_connected.insert(i_status.helper);
                       } else {
                         m_connected.erase(i_status.helper);
                       }
                     }
                     m_wake();
                   },
                   [this](HelperEnded& i_ended) {
                     std::shared_ptr<jobs::JobStream> stream;
                     {
                       const std::lock_guard lock(m_mutex);
                       const auto found = m_streams.find(i_ended.helper);
                       if (found == m_streams.end()) {
                         return;
                       }
                       stream = std::move(found->second);
                       m_streams.erase(found);
                       m_connected.erase(i_ended.helper);
                     }
                     if (i_ended.exitCode) {
                       stream->exited(*i_ended.exitCode);
                     }
                     if (i_ended.error) {
                       stream->end(jobs::STREAM_FAULT_FAILED,
                                   std::move(*i_ended.error));
                     } else {
                       stream->end(jobs::STREAM_FAULT_NONE);
                     }
                     stream->setHooks({});
                   },
               },
               news);
  }
}

}  // namespace iv::plugin
