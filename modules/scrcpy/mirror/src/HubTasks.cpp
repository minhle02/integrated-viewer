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

PieceTask::PieceTask(io::Reply<MirrorHubMsg> i_reply, HubPieceRead i_answer,
                     std::shared_ptr<const base::ByteSource> i_data,
                     const uint64_t i_offset)
    : m_reply(std::move(i_reply)),
      m_answer(std::move(i_answer)),
      m_data(std::move(i_data)),
      m_offset(i_offset) {}

void PieceTask::run() noexcept {
  try {
    try {
      const uint64_t size = m_data->size();
      const auto most = static_cast<size_t>(std::min<uint64_t>(
          adb::SyncPush::MAX_DATA, size > m_offset ? size - m_offset : 0U));
      std::vector<std::byte> bytes(most);
      bytes.resize(m_data->read(m_offset, std::span(bytes)));
      m_answer.bytes = std::move(bytes);
    } catch (const std::exception&) {
      m_answer.bytes.clear();  // the copy ends: the file is not read to the end
    }
    m_reply.post(std::move(m_answer));
  } catch (...) {
    std::terminate();
  }
}

}  // namespace iv::scrcpy
