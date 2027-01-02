#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

#include "iv/ports/VideoPacket.h"
#include "iv/ports/VideoSink.h"

namespace iv::scrcpy {

// What the decoder gets to do next.
struct DecodeWork {
  ports::VideoSink* decoder = nullptr;  // on lease
  uint32_t run = 0U;                    // of the packets
  std::deque<ports::VideoPacket> packets;
  bool reset = false;  // the video ended: no packets, the decoder starts again
};

// The packets of a mirror in front of its decoder, which one DecodeTask at a
// time has on lease. Part of the state of a feature on the device loop.
//
// A decoder that is behind does not get all: when more than MOST_WAITING
// packets wait, they go up to the last key frame. With none, they all go, and
// the next one that is taken is a key frame.
class DecodeQueue {
 public:
  static constexpr size_t MOST_WAITING = 30U;

  // i_decoder may be null: then there is never any work.
  explicit DecodeQueue(ports::VideoSink* const i_decoder = nullptr)
      : m_decoder(i_decoder) {}

  bool hasDecoder() const { return m_decoder != nullptr; }

  // A new video, whose packets come from now on. i_run names it.
  void begin(uint32_t i_run);
  void push(ports::VideoPacket i_packet);
  // After the packets of one read. False: all the packets went, and the source
  // must be asked for a new video.
  bool trim();
  // The packets that wait go. The video may still end with end().
  void clear() { m_waiting.clear(); }
  // The video ended: its packets go, and the decoder starts again.
  void end();

  // Work for a task, if there is any and the decoder is home. The decoder is
  // then away until returned().
  std::optional<DecodeWork> lease();
  void returned() { m_away = false; }

  // Whether the video of the run is the one that goes on now. An error of a
  // task with an older one is not of it.
  bool isNow(const uint32_t i_run) const { return m_run == i_run; }

 private:
  ports::VideoSink* m_decoder;
  std::optional<uint32_t> m_run;  // none: no video
  std::deque<ports::VideoPacket> m_waiting;
  bool m_away = false;       // a task has the decoder
  bool m_resetDue = false;   // a video ended, and the decoder does not know
  bool m_skipToKey = false;  // packets went: wait for a key frame
};

}  // namespace iv::scrcpy
