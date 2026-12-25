#pragma once

#include <cstdint>
#include <deque>
#include <memory>

#include "iv/base/ByteSource.h"
#include "iv/io/Reply.h"
#include "iv/ports/Executor.h"
#include "iv/ports/VideoPacket.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

// Gives packets to the decoder of a mirror, or resets it, and posts
// HubDecoded. The hub gives the decoder to one task at a time: the task has it
// on lease. The decoder outlives the loop's executors.
class DecodeTask final : public ports::Task {
 public:
  // i_answer names the mirror and the run; the task sets its error. No packets
  // and i_reset: the video ended, and the decoder starts again.
  DecodeTask(io::Reply<MirrorHubMsg> i_reply, HubDecoded i_answer,
             ports::VideoSink& o_decoder,
             std::deque<ports::VideoPacket> i_packets, bool i_reset);

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_VIDEO;
  }
  void run() noexcept override;

 private:
  io::Reply<MirrorHubMsg> m_reply;
  HubDecoded m_answer;
  ports::VideoSink& m_decoder;  // on lease
  std::deque<ports::VideoPacket> m_packets;
  bool m_reset;
};

// Reads one piece of the file of a copy, on the file worker, and posts
// HubPieceRead. A piece is at most one sync DATA packet. A read that fails
// gives no bytes.
class PieceTask final : public ports::Task {
 public:
  // i_answer names the mirror and the copy; the task sets its bytes.
  PieceTask(io::Reply<MirrorHubMsg> i_reply, HubPieceRead i_answer,
            std::shared_ptr<const base::ByteSource> i_data, uint64_t i_offset);

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<MirrorHubMsg> m_reply;
  HubPieceRead m_answer;
  std::shared_ptr<const base::ByteSource> m_data;
  uint64_t m_offset;
};

}  // namespace iv::scrcpy
