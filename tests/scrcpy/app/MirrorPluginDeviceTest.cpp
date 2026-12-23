#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/scrcpy/app/MirrorPluginDevice.h"

namespace iv::scrcpy {

namespace {

// A device whose messages are kept.
struct Kept {
  std::vector<MirrorMsg> sent;
  ExecInbox inbox;
  MirrorPluginDevice device{mvu::Dispatch<MirrorMsg>([this](MirrorMsg i_msg) {
                              sent.push_back(std::move(i_msg));
                            }),
                            inbox};
};

}  // namespace

TEST_CASE("MirrorPluginDevice: a key is a PluginKey") {
  Kept kept;
  kept.device.key(plugin::KEY_ACTION_UP, 24U);
  REQUIRE(kept.sent.size() == 1U);
  const auto* const key = std::get_if<PluginKey>(&kept.sent[0]);
  REQUIRE(key != nullptr);
  CHECK(key->action == KEY_ACTION_UP);
  CHECK(key->code == 24U);
}

TEST_CASE("MirrorPluginDevice: the touch actions are mapped by name") {
  // The plugins number MOVE 1 and UP 2. Android has UP 1 and MOVE 2.
  Kept kept;
  kept.device.touch(plugin::TOUCH_ACTION_DOWN, 0.1F, 0.2F, 4U);
  kept.device.touch(plugin::TOUCH_ACTION_MOVE, 0.3F, 0.4F, 4U);
  kept.device.touch(plugin::TOUCH_ACTION_UP, 0.5F, 0.6F, 4U);
  REQUIRE(kept.sent.size() == 3U);
  const auto* const down = std::get_if<PluginTouch>(&kept.sent[0]);
  const auto* const move = std::get_if<PluginTouch>(&kept.sent[1]);
  const auto* const up = std::get_if<PluginTouch>(&kept.sent[2]);
  REQUIRE(down != nullptr);
  REQUIRE(move != nullptr);
  REQUIRE(up != nullptr);
  CHECK(down->action == TOUCH_ACTION_DOWN);
  CHECK(move->action == TOUCH_ACTION_MOVE);
  CHECK(up->action == TOUCH_ACTION_UP);
  CHECK(move->x == 0.3F);
  CHECK(move->y == 0.4F);
  CHECK(move->pointer == 4U);
}

TEST_CASE("MirrorPluginDevice: text and shell are messages") {
  Kept kept;
  kept.device.text("hi");
  kept.device.shell("ls");
  REQUIRE(kept.sent.size() == 2U);
  const auto* const text = std::get_if<PluginText>(&kept.sent[0]);
  const auto* const shell = std::get_if<PluginShell>(&kept.sent[1]);
  REQUIRE(text != nullptr);
  REQUIRE(shell != nullptr);
  CHECK(text->utf8 == "hi");
  CHECK(shell->command == "ls");
}

TEST_CASE("MirrorPluginDevice: each exec has a ticket of its own") {
  Kept kept;
  CHECK(kept.device.exec("a", std::chrono::milliseconds(500)) == 1U);
  CHECK(kept.device.exec("b", std::chrono::milliseconds(2000)) == 2U);
  REQUIRE(kept.sent.size() == 2U);
  const auto* const second = std::get_if<PluginExec>(&kept.sent[1]);
  REQUIRE(second != nullptr);
  CHECK(second->ticket == 2U);
  CHECK(second->command == "b");
  CHECK(second->time == std::chrono::milliseconds(2000));
}

TEST_CASE("MirrorPluginDevice: the answers come from the inbox, once") {
  Kept kept;
  CHECK(kept.device.takeExecDone().empty());
  kept.inbox.push({1U, SHELL_STATUS_OK, "out"});
  kept.inbox.push({2U, SHELL_STATUS_TIMEOUT, {}});
  kept.inbox.push({3U, SHELL_STATUS_NO_DEVICE, {}});
  kept.inbox.push({4U, SHELL_STATUS_FAILED, {}});
  const auto done = kept.device.takeExecDone();
  REQUIRE(done.size() == 4U);
  CHECK(done[0].ticket == 1U);
  CHECK(done[0].status == plugin::EXEC_STATUS_OK);
  CHECK(done[0].output == "out");
  CHECK(done[1].status == plugin::EXEC_STATUS_TIMEOUT);
  CHECK(done[2].status == plugin::EXEC_STATUS_NO_DEVICE);
  CHECK(done[3].status == plugin::EXEC_STATUS_FAILED);
  CHECK(kept.device.takeExecDone().empty());
}

TEST_CASE("MirrorPluginDevice: a stream is a PluginOpenStream of its target") {
  Kept kept;
  const auto process = kept.device.spawn("getevent -l");
  const auto tcp = kept.device.connect("tcp:8080");
  const auto local = kept.device.connect("localabstract:minitouch");
  REQUIRE(process != nullptr);
  REQUIRE(kept.sent.size() == 3U);
  const auto* const first = std::get_if<PluginOpenStream>(&kept.sent[0]);
  const auto* const second = std::get_if<PluginOpenStream>(&kept.sent[1]);
  const auto* const third = std::get_if<PluginOpenStream>(&kept.sent[2]);
  REQUIRE(first != nullptr);
  REQUIRE(second != nullptr);
  REQUIRE(third != nullptr);
  CHECK(first->target == StreamTarget{STREAM_KIND_PROCESS, "getevent -l", 0U});
  CHECK(second->target == StreamTarget{STREAM_KIND_TCP, {}, 8080U});
  CHECK(third->target ==
        StreamTarget{STREAM_KIND_LOCAL_ABSTRACT, "minitouch", 0U});

  // The plugin's stream is the mirror's.
  CHECK(process->phase() == plugin::STREAM_PHASE_OPENING);
  first->stream->opened(true);
  const std::string bytes = "out\n";
  REQUIRE(first->stream->append(STREAM_OUTPUT_STDOUT,
                                std::as_bytes(std::span(bytes))));
  CHECK(process->phase() == plugin::STREAM_PHASE_OPEN);
  CHECK(process->takeLine(plugin::STREAM_CHANNEL_STDOUT) == "out");
  first->stream->end(STREAM_FAULT_NO_DEVICE);
  CHECK(process->error() == plugin::STREAM_ERROR_NO_DEVICE);
}

TEST_CASE("MirrorPluginDevice: at most 16 streams are open") {
  Kept kept;
  std::vector<std::shared_ptr<plugin::DeviceStream>> streams;
  for (size_t index = 0U; index < plugin::PluginDevice::MOST_STREAMS; ++index) {
    streams.push_back(kept.device.spawn("ls"));
    REQUIRE(streams.back() != nullptr);
  }
  CHECK(kept.device.spawn("ls") == nullptr);
  // A stream that the plugin lets go is closed, and makes room.
  streams.pop_back();
  CHECK(kept.device.spawn("ls") != nullptr);
}

TEST_CASE(
    "MirrorPluginDevice: a copy is a PluginPush, and its job follows it") {
  Kept kept;
  const auto data = base::MemorySource::ofText("ELF");
  const auto job = kept.device.push(data, "/data/local/tmp/t", 0755U);
  REQUIRE(job != nullptr);
  REQUIRE(kept.sent.size() == 1U);
  const auto* const sent = std::get_if<PluginPush>(&kept.sent[0]);
  REQUIRE(sent != nullptr);
  CHECK(sent->data == data);
  CHECK(sent->path == "/data/local/tmp/t");
  CHECK(sent->mode == 0755U);

  CHECK(job->status() == plugin::JOB_STATUS_RUNNING);
  sent->push->end(PUSH_STATUS_FAILED, "Read-only file system");
  CHECK(job->status() == plugin::JOB_STATUS_FAILED);
  CHECK(job->message() == "Read-only file system");

  const auto other = kept.device.push(data, "/x", 0644U);
  std::get<PluginPush>(kept.sent[1]).push->end(PUSH_STATUS_NO_DEVICE);
  CHECK(other->status() == plugin::JOB_STATUS_NO_DEVICE);
}

}  // namespace iv::scrcpy
