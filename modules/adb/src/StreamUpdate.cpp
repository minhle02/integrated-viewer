#include "iv/adb/StreamUpdate.h"

#include <utility>

namespace iv::adb {
namespace {

// Moves the handshake's next request, if any, to the bytes to send.
void takeRequest(Handshake& o_handshake, std::vector<std::byte>& o_send) {
  const std::span<const std::byte> request = o_handshake.request();
  if (!request.empty()) {
    o_send.insert(o_send.end(), request.begin(), request.end());
    o_handshake.requestSent();
  }
}

}  // namespace

StreamState StreamUpdate::start(std::vector<std::string> i_services) {
  StreamState state;
  state.handshake = Handshake(std::move(i_services));
  return state;
}

StreamStep StreamUpdate::opened(StreamState& o_state) {
  StreamStep step;
  if (o_state.phase != STREAM_PHASE_OPENING) {
    return step;
  }
  o_state.phase = STREAM_PHASE_SHAKING;
  takeRequest(o_state.handshake, step.send);
  return step;
}

StreamStep StreamUpdate::received(StreamState& o_state,
                                  const std::span<const std::byte> i_bytes) {
  StreamStep step;
  std::span<const std::byte> bytes = i_bytes;
  while (o_state.phase == STREAM_PHASE_SHAKING && !bytes.empty()) {
    const auto used = o_state.handshake.feed(bytes);
    if (!used) {
      o_state.phase = STREAM_PHASE_ENDED;
      o_state.error = used.error();
      step.ended = true;
      return step;
    }
    bytes = bytes.subspan(*used);
    takeRequest(o_state.handshake, step.send);
    if (o_state.handshake.isDone()) {
      o_state.phase = STREAM_PHASE_OPEN;
      step.opened = true;
    }
  }
  if (o_state.phase == STREAM_PHASE_OPEN) {
    step.data.assign(bytes.begin(), bytes.end());
  }
  return step;
}

StreamStep StreamUpdate::closed(StreamState& o_state,
                                std::optional<base::Error> i_error) {
  StreamStep step;
  if (o_state.phase == STREAM_PHASE_ENDED) {
    return step;
  }
  if (!i_error && o_state.phase != STREAM_PHASE_OPEN) {
    i_error = base::Error{base::ERROR_CODE_IO,
                          "the adb server closed the connection"};
  }
  o_state.phase = STREAM_PHASE_ENDED;
  o_state.error = std::move(i_error);
  step.ended = true;
  return step;
}

void StreamUpdate::stop(StreamState& o_state) {
  o_state.phase = STREAM_PHASE_ENDED;
}

bool StreamUpdate::isOpen(const StreamState& i_state) {
  return i_state.phase == STREAM_PHASE_OPEN;
}

}  // namespace iv::adb
