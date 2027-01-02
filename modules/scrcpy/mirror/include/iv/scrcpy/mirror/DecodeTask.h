#pragma once

#include <exception>
#include <utility>

#include "iv/io/Reply.h"
#include "iv/ports/Executor.h"
#include "iv/ports/VideoPacket.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/mirror/DecodeQueue.h"

namespace iv::scrcpy {

// Gives packets to the decoder of a mirror, or resets it, and posts an Answer,
// a message of the feature that has the DecodeQueue. Its field `error` is why
// the decoder failed, if it did. The answer gives the decoder back. The decoder
// outlives the loop's executors.
template <class Msg, class Answer>
class DecodeTask final : public ports::Task {
 public:
  DecodeTask(io::Reply<Msg> i_reply, Answer i_answer, DecodeWork i_work)
      : m_reply(std::move(i_reply)),
        m_answer(std::move(i_answer)),
        m_work(std::move(i_work)) {}

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_VIDEO;
  }

  void run() noexcept override {
    try {
      if (m_work.reset) {
        m_work.decoder->reset();
      }
      for (ports::VideoPacket& packet : m_work.packets) {
        if (auto pushed = m_work.decoder->push(std::move(packet)); !pushed) {
          m_answer.error = std::move(pushed.error());
          break;
        }
      }
      m_reply.post(std::move(m_answer));
    } catch (...) {
      std::terminate();
    }
  }

 private:
  io::Reply<Msg> m_reply;
  Answer m_answer;
  DecodeWork m_work;
};

}  // namespace iv::scrcpy
