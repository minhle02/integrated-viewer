#pragma once

#include <cstdint>
#include <memory>

#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/base/ByteSource.h"
#include "iv/io/Reply.h"
#include "iv/ports/Executor.h"

namespace iv::adbdevicejobs {

// Reads one piece of the file of a copy, on the file worker, and posts
// JobsPieceRead. A piece is at most one sync DATA packet. A read that fails
// gives no bytes.
class PieceTask final : public ports::Task {
 public:
  // i_answer names the client and the copy; the task sets its bytes.
  PieceTask(io::Reply<AdbDeviceJobsMsg> i_reply, JobsPieceRead i_answer,
            std::shared_ptr<const base::ByteSource> i_data, uint64_t i_offset);

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<AdbDeviceJobsMsg> m_reply;
  JobsPieceRead m_answer;
  std::shared_ptr<const base::ByteSource> m_data;
  uint64_t m_offset;
};

}  // namespace iv::adbdevicejobs
