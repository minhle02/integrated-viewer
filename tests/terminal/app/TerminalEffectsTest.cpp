#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "MemoryKvBackend.h"
#include "iv/terminal/app/QuickSettings.h"
#include "iv/terminal/app/TerminalEffects.h"
#include "iv/terminal/app/TerminalSource.h"

namespace iv::terminal {
namespace {

class FakeShell final : public Shell {
 public:
  void start(const ShellRequest& i_request) override {
    started.push_back(i_request);
  }
  void stop() override { ++stops; }
  void write(std::string i_bytes) override { written += i_bytes; }
  void resize(const uint16_t i_cols, const uint16_t i_rows) override {
    sizes.emplace_back(i_cols, i_rows);
  }
  void restartAdbd(const std::string& i_serial, const ports::AdbdUser i_user,
                   const uint64_t i_ticket) override {
    restarts.push_back(i_serial + " " + std::to_string(i_user) + " " +
                       std::to_string(i_ticket));
  }
  std::vector<ShellEvent> drain() override { return std::exchange(events, {}); }

  std::vector<ShellRequest> started;
  int64_t stops = 0;
  std::string written;
  std::vector<std::pair<uint16_t, uint16_t>> sizes;
  std::vector<std::string> restarts;
  std::vector<ShellEvent> events;
};

class FakeDevices final : public ports::DeviceService {
 public:
  void watch(ports::DeviceListener& i_listener) override {
    listener = &i_listener;
  }
  void unwatch(ports::DeviceListener& /*i_listener*/) override {
    listener = nullptr;
  }
  void retry() override { ++retries; }
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& /*i_serial*/) override {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, "no"});
  }

  ports::DeviceListener* listener = nullptr;
  int64_t retries = 0;
};

mvu::Dispatch<TerminalMsg> nobody() {
  return mvu::Dispatch<TerminalMsg>([](const TerminalMsg&) {});
}

}  // namespace

TEST_CASE("TerminalEffects: a start clears the feed and starts the shell") {
  FakeShell shell;
  FakeDevices devices;
  Feed feed(1024U);
  TerminalEffects effects(shell, devices, feed, nullptr);
  feed.note(1U, "old", false);
  effects.run(StartShell{{"R1", 100U, 30U, 2U}, false}, nobody());
  REQUIRE(shell.started.size() == 1U);
  CHECK(shell.started[0].ticket == 2U);
  const auto pieces = feed.take(1024U);
  REQUIRE(pieces.size() == 1U);
  CHECK(pieces[0].kind == PIECE_KIND_RESET);
}

TEST_CASE(
    "TerminalEffects: a start that keeps the screen leaves the feed alone") {
  FakeShell shell;
  FakeDevices devices;
  Feed feed(1024U);
  TerminalEffects effects(shell, devices, feed, nullptr);
  feed.note(1U, "old", false);
  effects.run(StartShell{{"R1", 100U, 30U, 2U}, true}, nobody());
  CHECK(shell.started.size() == 1U);
  const auto pieces = feed.take(1024U);
  REQUIRE(pieces.size() == 1U);
  CHECK(pieces[0].text == "old");
}

TEST_CASE("TerminalEffects: the other commands reach their targets") {
  FakeShell shell;
  FakeDevices devices;
  Feed feed(1024U);
  TerminalEffects effects(shell, devices, feed, nullptr);
  effects.run(WriteShell{"ls\r"}, nobody());
  effects.run(ResizeShell{90U, 20U}, nobody());
  effects.run(StopShell{}, nobody());
  effects.run(RestartAdbd{"R1", ports::ADBD_USER_SHELL, 4U}, nobody());
  effects.run(Note{4U, "Restarting adbd as shell", false}, nobody());
  effects.run(RetryDevices{}, nobody());
  CHECK(shell.written == "ls\r");
  REQUIRE(shell.sizes.size() == 1U);
  CHECK(shell.sizes[0].first == 90U);
  CHECK(shell.stops == 1);
  REQUIRE(shell.restarts.size() == 1U);
  CHECK(shell.restarts[0] == "R1 1 4");
  CHECK(devices.retries == 1);
  const auto pieces = feed.take(1024U);
  REQUIRE(pieces.size() == 1U);
  CHECK(pieces[0].text == "Restarting adbd as shell");
}

TEST_CASE("TerminalEffects: the groups are kept in the store") {
  FakeShell shell;
  FakeDevices devices;
  Feed feed(1024U);
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  TerminalEffects effects(shell, devices, feed, &store);
  effects.run(
      SaveQuick{{{1U, "g", ui::UserColor{ui::USER_HUE_RED}, {{2U, "l", "ls"}}}},
                {1U}},
      nobody());
  store.flush();
  const TerminalState state = QuickSettings::read(&store);
  REQUIRE(state.groups.size() == 1U);
  CHECK(state.groups[0].commands[0].command == "ls");
  CHECK(state.openGroups == std::vector<uint32_t>{1U});
  CHECK(backend.texts.contains("terminal.quick"));
}

TEST_CASE("TerminalSource: devices and events come in the order of poll") {
  FakeShell shell;
  FakeDevices devices;
  int64_t wakes = 0;
  TerminalSource source(shell, devices, [&wakes] { ++wakes; });
  REQUIRE(devices.listener != nullptr);
  devices.listener->devicesChanged(
      {{{"R1", ports::DEVICE_STATUS_READY}}, std::nullopt});
  CHECK(wakes == 1);
  shell.events.emplace_back(Started{3U});
  std::vector<TerminalMsg> got;
  source.poll(mvu::Dispatch<TerminalMsg>(
      [&got](TerminalMsg i_msg) { got.push_back(std::move(i_msg)); }));
  REQUIRE(got.size() == 2U);
  CHECK(std::holds_alternative<DevicesChanged>(got[0]));
  CHECK(std::holds_alternative<FromShell>(got[1]));
  got.clear();
  source.poll(mvu::Dispatch<TerminalMsg>(
      [&got](TerminalMsg i_msg) { got.push_back(std::move(i_msg)); }));
  CHECK(got.empty());
}

}  // namespace iv::terminal
