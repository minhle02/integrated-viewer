#include "HubCopySteps.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "HubTasks.h"
#include "iv/adb/ServiceName.h"
#include "iv/adb/SyncPush.h"

namespace iv::scrcpy {
namespace {

using Hub = MirrorHubUpdate;

constexpr const char* NO_ANSWER = "the device did not answer to the copy";
constexpr const char* CUT = "the connection ended before the copy did";

void beginCopy(MirrorHubState& o_state, const uint32_t i_mirror,
               HubOuts& o_out) {
  HubCopy& copy = o_state.mirrors.at(i_mirror).copies.front();
  copy.base = HubBook::take(o_state, HubTag{i_mirror, HUB_PART_COPY, 0U});
  copy.stream =
      adb::StreamUpdate::start({adb::ServiceName::transport(copy.push.serial),
                                adb::ServiceName::sync()});
  HubBook::effect(o_out, io::Open{copy.base, ports::AdbServer{}});
  HubBook::effect(o_out,
                  io::StartTimer{copy.base + 1U, o_state.times.copyLimit});
}

void endCopy(MirrorHubState& o_state, const uint32_t i_mirror,
             const PushStatus i_status, std::string i_message, HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  const HubCopy& copy = mirror.copies.front();
  HubBook::endWork(o_out, copy.base);
  HubBook::give(o_state, HUB_PART_COPY, copy.base);
  HubBook::tell(o_out, HubCopyEnded{i_mirror, copy.push.copy, i_status,
                                    std::move(i_message)});
  mirror.copies.pop_front();
  if (!mirror.copies.empty()) {
    beginCopy(o_state, i_mirror, o_out);
  }
}

void failCopy(MirrorHubState& o_state, const uint32_t i_mirror,
              std::string i_message, HubOuts& o_out) {
  endCopy(o_state, i_mirror, PUSH_STATUS_FAILED, std::move(i_message), o_out);
}

// Asks for the next piece, or ends the file when no bytes are left: a file of
// no bytes is SEND and DONE.
void readNext(MirrorHubState& o_state, const uint32_t i_mirror,
              HubOuts& o_out) {
  HubCopy& copy = o_state.mirrors.at(i_mirror).copies.front();
  if (copy.reading || copy.sending || copy.done) {
    return;
  }
  const uint64_t size = copy.push.data->size();
  if (copy.offset < size) {
    copy.reading = true;
    HubBook::effect(
        o_out,
        io::Submit{io::EXECUTOR_ROLE_FILE,
                   std::make_unique<PieceTask>(
                       o_state.self, HubPieceRead{i_mirror, copy.push.copy, {}},
                       copy.push.data, copy.offset)});
    return;
  }
  std::vector<std::byte> request;
  if (!copy.headerSent) {
    adb::SyncPush::addSend(request, copy.push.path, copy.push.mode);
    copy.headerSent = true;
  }
  adb::SyncPush::addDone(request, copy.push.modified);
  copy.done = true;
  copy.sending = true;
  HubBook::send(o_out, copy.base, std::move(request));
}

}  // namespace

void HubCopySteps::push(MirrorHubState& o_state, HubPush&& i_push,
                        HubOuts& o_out) {
  const auto found = o_state.mirrors.find(i_push.mirror);
  if (found == o_state.mirrors.end()) {
    return;
  }
  const uint32_t mirror = i_push.mirror;
  HubCopy copy;
  copy.push = std::move(i_push);
  found->second.copies.push_back(std::move(copy));
  if (found->second.copies.size() == 1U) {
    beginCopy(o_state, mirror, o_out);
  }
}

void HubCopySteps::onCopy(MirrorHubState& o_state, const uint32_t i_mirror,
                          ports::IoEvent&& i_event, HubOuts& o_out) {
  HubCopy& copy = o_state.mirrors.at(i_mirror).copies.front();
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, copy.base,
                  adb::StreamUpdate::opened(copy.stream).send);
    return;
  }
  if (std::holds_alternative<ports::Sent>(i_event)) {
    if (!copy.sending) {
      return;
    }
    copy.sending = false;
    // The device took the piece: it has copyLimit for the next one.
    HubBook::effect(o_out,
                    io::StartTimer{copy.base + 1U, o_state.times.copyLimit});
    readNext(o_state, i_mirror, o_out);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(copy.stream, std::move(closed->error));
    failCopy(o_state, i_mirror,
             copy.stream.error ? copy.stream.error->message : CUT, o_out);
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(copy.stream, received->bytes);
  HubBook::send(o_out, copy.base, std::move(step.send));
  if (step.ended) {
    failCopy(o_state, i_mirror,
             copy.stream.error ? copy.stream.error->message : CUT, o_out);
    return;
  }
  if (step.opened) {
    readNext(o_state, i_mirror, o_out);
  }
  copy.answer.insert(copy.answer.end(), step.data.begin(), step.data.end());
  const auto answer = adb::SyncPush::reply(copy.answer);
  if (!answer) {
    return;
  }
  if (!*answer) {
    failCopy(o_state, i_mirror, answer->error().message, o_out);
    return;
  }
  endCopy(o_state, i_mirror, PUSH_STATUS_OK, {}, o_out);
}

void HubCopySteps::pieceRead(MirrorHubState& o_state, HubPieceRead&& i_piece,
                             HubOuts& o_out) {
  const auto found = o_state.mirrors.find(i_piece.mirror);
  if (found == o_state.mirrors.end() || found->second.copies.empty()) {
    return;
  }
  HubCopy& copy = found->second.copies.front();
  if (copy.push.copy != i_piece.copy || !copy.reading) {
    return;  // of a copy that has ended
  }
  copy.reading = false;
  if (i_piece.bytes.empty()) {
    failCopy(o_state, i_piece.mirror, "the file could not be read to the end",
             o_out);
    return;
  }
  // Each write is one piece, with SEND before the first and DONE after the
  // last: a small file is one write.
  std::vector<std::byte> request;
  if (!copy.headerSent) {
    adb::SyncPush::addSend(request, copy.push.path, copy.push.mode);
    copy.headerSent = true;
  }
  adb::SyncPush::addData(request, i_piece.bytes);
  copy.offset += i_piece.bytes.size();
  if (copy.offset >= copy.push.data->size()) {
    adb::SyncPush::addDone(request, copy.push.modified);
    copy.done = true;
  }
  copy.sending = true;
  HubBook::send(o_out, copy.base, std::move(request));
}

void HubCopySteps::timedOut(MirrorHubState& o_state, const uint32_t i_mirror,
                            HubOuts& o_out) {
  failCopy(o_state, i_mirror, NO_ANSWER, o_out);
}

void HubCopySteps::drop(MirrorHubState& o_state, const uint32_t i_mirror,
                        HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (!mirror.copies.empty() && mirror.copies.front().base != 0U) {
    HubBook::endWork(o_out, mirror.copies.front().base);
    HubBook::give(o_state, HUB_PART_COPY, mirror.copies.front().base);
  }
  mirror.copies.clear();
}

}  // namespace iv::scrcpy
