#include "iv/host/ReadLoop.h"

#include <array>
#include <cstddef>
#include <utility>

namespace iv::host {
namespace {

constexpr size_t READ_BYTES = 65536U;

}  // namespace

ReadLoop::ReadLoop(ports::PipeIn& i_in, OnFrame i_onFrame, OnEnd i_onEnd,
                   const uint32_t i_maxPayload)
    : m_in(i_in),
      m_onFrame(std::move(i_onFrame)),
      m_onEnd(std::move(i_onEnd)),
      m_reader(i_maxPayload),
      m_thread([this] { run(); }) {}

ReadLoop::~ReadLoop() {
  m_in.cancel();
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

void ReadLoop::run() {
  std::array<std::byte, READ_BYTES> buffer{};
  while (true) {
    const auto got = m_in.read(buffer);
    if (!got) {
      m_onEnd(got.error());
      return;
    }
    if (*got == 0U) {
      if (m_reader.midFrame()) {
        m_onEnd(base::Error{base::ERROR_CODE_IO,
                            "the pipe closed in the middle of a frame"});
      } else {
        m_onEnd(std::nullopt);
      }
      return;
    }
    // A cut of a frame that is wrong still gives the frames before it.
    const auto fed = m_reader.feed(std::span(buffer).first(*got));
    while (auto frame = m_reader.next()) {
      m_onFrame(std::move(*frame));
    }
    if (!fed) {
      m_onEnd(fed.error());
      return;
    }
  }
}

}  // namespace iv::host
