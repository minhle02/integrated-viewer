#include "PieceTask.h"

#include <algorithm>
#include <exception>
#include <span>
#include <utility>
#include <vector>

#include "iv/adb/SyncPush.h"

namespace iv::adbdevicejobs {

PieceTask::PieceTask(io::Reply<AdbDeviceJobsMsg> i_reply,
                     JobsPieceRead i_answer,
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

}  // namespace iv::adbdevicejobs
