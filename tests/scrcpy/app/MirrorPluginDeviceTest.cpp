#include <catch2/catch_test_macros.hpp>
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

}  // namespace iv::scrcpy
