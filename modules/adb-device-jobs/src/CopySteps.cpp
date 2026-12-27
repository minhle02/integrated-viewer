#include "CopySteps.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "PieceTask.h"
#include "iv/adb/ServiceName.h"
#include "iv/adb/SyncPush.h"

namespace iv::adbdevicejobs {
namespace {

using Hub = AdbDeviceJobsUpdate;

constexpr const char* NO_ANSWER = "the device did not answer to the copy";
constexpr const char* CUT = "the connection ended before the copy did";

void beginCopy(AdbDeviceJobsState& o_state, const uint32_t i_client,
               JobOuts& o_out) {
  CopyWork& copy = o_state.clients.at(i_client).copies.front();
  copy.base = JobBook::take(o_state, JobTag{i_client, JOB_PART_COPY, 0U});
  copy.stream =
      adb::StreamUpdate::start({adb::ServiceName::transport(copy.push.serial),
                                adb::ServiceName::sync()});
  JobBook::effect(o_out, io::Open{copy.base, ports::AdbServer{}});
  JobBook::effect(o_out,
                  io::StartTimer{copy.base + 1U, o_state.times.copyLimit});
}

void endCopy(AdbDeviceJobsState& o_state, const uint32_t i_client,
             const PushStatus i_status, std::string i_message, JobOuts& o_out) {
  JobClient& client = o_state.clients.at(i_client);
  const CopyWork& copy = client.copies.front();
  JobBook::endWork(o_out, copy.base);
  JobBook::give(o_state, copy.base);
  JobBook::tell(o_out, JobsCopyEnded{i_client, copy.push.copy, i_status,
                                     std::move(i_message)});
  client.copies.pop_front();
  if (!client.copies.empty()) {
    beginCopy(o_state, i_client, o_out);
  }
}

void failCopy(AdbDeviceJobsState& o_state, const uint32_t i_client,
              std::string i_message, JobOuts& o_out) {
  endCopy(o_state, i_client, PUSH_STATUS_FAILED, std::move(i_message), o_out);
}

// Asks for the next piece, or ends the file when no bytes are left: a file of
// no bytes is SEND and DONE.
void readNext(AdbDeviceJobsState& o_state, const uint32_t i_client,
              JobOuts& o_out) {
  CopyWork& copy = o_state.clients.at(i_client).copies.front();
  if (copy.reading || copy.sending || copy.done) {
    return;
  }
  const uint64_t size = copy.push.data->size();
  if (copy.offset < size) {
    copy.reading = true;
    JobBook::effect(o_out,
                    io::Submit{io::EXECUTOR_ROLE_FILE,
                               std::make_unique<PieceTask>(
                                   o_state.self,
                                   JobsPieceRead{i_client, copy.push.copy, {}},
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
  JobBook::send(o_out, copy.base, std::move(request));
}

}  // namespace

void CopySteps::push(AdbDeviceJobsState& o_state, JobsPush&& i_push,
                     JobOuts& o_out) {
  const auto found = o_state.clients.find(i_push.client);
  if (found == o_state.clients.end()) {
    return;
  }
  const uint32_t client = i_push.client;
  CopyWork copy;
  copy.push = std::move(i_push);
  found->second.copies.push_back(std::move(copy));
  if (found->second.copies.size() == 1U) {
    beginCopy(o_state, client, o_out);
  }
}

void CopySteps::onCopy(AdbDeviceJobsState& o_state, const uint32_t i_client,
                       ports::IoEvent&& i_event, JobOuts& o_out) {
  CopyWork& copy = o_state.clients.at(i_client).copies.front();
  if (std::holds_alternative<ports::Opened>(i_event)) {
    JobBook::send(o_out, copy.base,
                  adb::StreamUpdate::opened(copy.stream).send);
    return;
  }
  if (std::holds_alternative<ports::Sent>(i_event)) {
    if (!copy.sending) {
      return;
    }
    copy.sending = false;
    // The device took the piece: it has copyLimit for the next one.
    JobBook::effect(o_out,
                    io::StartTimer{copy.base + 1U, o_state.times.copyLimit});
    readNext(o_state, i_client, o_out);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(copy.stream, std::move(closed->error));
    failCopy(o_state, i_client,
             copy.stream.error ? copy.stream.error->message : CUT, o_out);
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(copy.stream, received->bytes);
  JobBook::send(o_out, copy.base, std::move(step.send));
  if (step.ended) {
    failCopy(o_state, i_client,
             copy.stream.error ? copy.stream.error->message : CUT, o_out);
    return;
  }
  if (step.opened) {
    readNext(o_state, i_client, o_out);
  }
  copy.answer.insert(copy.answer.end(), step.data.begin(), step.data.end());
  const auto answer = adb::SyncPush::reply(copy.answer);
  if (!answer) {
    return;
  }
  if (!*answer) {
    failCopy(o_state, i_client, answer->error().message, o_out);
    return;
  }
  endCopy(o_state, i_client, PUSH_STATUS_OK, {}, o_out);
}

void CopySteps::pieceRead(AdbDeviceJobsState& o_state, JobsPieceRead&& i_piece,
                          JobOuts& o_out) {
  const auto found = o_state.clients.find(i_piece.client);
  if (found == o_state.clients.end() || found->second.copies.empty()) {
    return;
  }
  CopyWork& copy = found->second.copies.front();
  if (copy.push.copy != i_piece.copy || !copy.reading) {
    return;  // of a copy that has ended
  }
  copy.reading = false;
  if (i_piece.bytes.empty()) {
    failCopy(o_state, i_piece.client, "the file could not be read to the end",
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
  JobBook::send(o_out, copy.base, std::move(request));
}

void CopySteps::timedOut(AdbDeviceJobsState& o_state, const uint32_t i_client,
                         JobOuts& o_out) {
  failCopy(o_state, i_client, NO_ANSWER, o_out);
}

void CopySteps::drop(AdbDeviceJobsState& o_state, const uint32_t i_client,
                     JobOuts& o_out) {
  JobClient& client = o_state.clients.at(i_client);
  if (!client.copies.empty() && client.copies.front().base != 0U) {
    JobBook::endWork(o_out, client.copies.front().base);
    JobBook::give(o_state, client.copies.front().base);
  }
  client.copies.clear();
}

}  // namespace iv::adbdevicejobs
