#include "HubTasks.h"

#include <algorithm>
#include <exception>
#include <span>
#include <utility>
#include <vector>

#include "iv/adb/SyncPush.h"

namespace iv::scrcpy {

DecodeTask::DecodeTask(io::Reply<MirrorHubMsg> i_reply, HubDecoded i_answer,
                       ports::VideoSink& o_decoder,
                       std::deque<ports::VideoPacket> i_packets,
                       const bool i_reset)
    : m_reply(std::move(i_reply)),
      m_answer(std::move(i_answer)),
      m_decoder(o_decoder),
      m_packets(std::move(i_packets)),
      m_reset(i_reset) {}

void DecodeTask::run() noexcept {
  try {
    if (m_reset) {
      m_decoder.reset();
    }
    for (ports::VideoPacket& packet : m_packets) {
      if (auto pushed = m_decoder.push(std::move(packet)); !pushed) {
        m_answer.error = std::move(pushed.error());
        break;
      }
    }
    // The one result. It gives the decoder back.
    m_reply.post(std::move(m_answer));
  } catch (...) {
    std::terminate();
  }
}

}  // namespace iv::scrcpy
