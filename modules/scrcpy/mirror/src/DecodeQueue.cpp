#include "iv/scrcpy/mirror/DecodeQueue.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "iv/base/Log.h"

namespace iv::scrcpy {

void DecodeQueue::begin(const uint32_t i_run) {
  m_run = i_run;
  m_waiting.clear();
  m_skipToKey = false;
}

void DecodeQueue::push(ports::VideoPacket i_packet) {
  if (m_skipToKey && !i_packet.isKeyFrame) {
    return;
  }
  m_skipToKey = false;
  m_waiting.push_back(std::move(i_packet));
}

bool DecodeQueue::trim() {
  if (m_waiting.size() <= MOST_WAITING) {
    return true;
  }
  const auto key = std::ranges::find_if(
      m_waiting.rbegin(), m_waiting.rend(),
      [](const ports::VideoPacket& i_packet) { return i_packet.isKeyFrame; });
  const auto keyAt =
      key == m_waiting.rend()
          ? size_t{0}
          : static_cast<size_t>(std::distance(key, m_waiting.rend())) - 1U;
  if (keyAt > 0U) {
    IV_LOG_INFO("the decoder is behind: {} packets go, up to a key frame",
                keyAt);
    m_waiting.erase(m_waiting.begin(),
                    m_waiting.begin() + static_cast<std::ptrdiff_t>(keyAt));
    return true;
  }
  IV_LOG_INFO("the decoder is behind: {} packets go, and a new video is asked",
              m_waiting.size());
  m_waiting.clear();
  m_skipToKey = true;
  return false;
}

void DecodeQueue::end() {
  m_run.reset();
  m_waiting.clear();
  m_skipToKey = false;
  m_resetDue = true;
}

std::optional<DecodeWork> DecodeQueue::lease() {
  if (m_decoder == nullptr || m_away) {
    return std::nullopt;
  }
  DecodeWork work{
      .decoder = m_decoder, .run = 0U, .packets = {}, .reset = false};
  if (std::exchange(m_resetDue, false)) {
    work.reset = true;
  } else if (m_run && !m_waiting.empty()) {
    work.run = *m_run;
    work.packets = std::exchange(m_waiting, {});
  } else {
    return std::nullopt;
  }
  m_away = true;
  return work;
}

}  // namespace iv::scrcpy
