#include <catch2/catch_test_macros.hpp>
#include <string>
#include <variant>
#include <vector>

#include "iv/terminal/app/TerminalUpdate.h"

namespace iv::terminal {
namespace {

ports::Device device(
    const std::string& i_serial,
    const ports::DeviceStatus i_status = ports::DEVICE_STATUS_READY) {
  return {i_serial, i_status};
}

TerminalState withDevice() {
  TerminalState state;
  state.devices = {device("R1")};
  state.chosen = "R1";
  return state;
}

template <class Cmd>
const Cmd* findCmd(const mvu::Step<TerminalState, TerminalCmd>& i_step) {
  for (const TerminalCmd& cmd : i_step.out) {
    if (const auto* const found = std::get_if<Cmd>(&cmd)) {
      return found;
    }
  }
  return nullptr;
}

mvu::Step<TerminalState, TerminalCmd> apply(TerminalState i_state,
                                            const TerminalMsg& i_msg) {
  return TerminalUpdate::apply(std::move(i_state), i_msg);
}

TerminalState running() {
  TerminalState state = withDevice();
  state.ticket = 1U;
  state.phase = ShellRunning{};
  return state;
}

}  // namespace

TEST_CASE("TerminalUpdate: a start with no device does nothing") {
  const auto step = apply({}, StartPressed{});
  CHECK(step.out.empty());
  CHECK(std::holds_alternative<ShellIdle>(step.state.phase));
}

TEST_CASE(
    "TerminalUpdate: a start with a device that is not ready does nothing") {
  TerminalState state;
  state.devices = {device("R1", ports::DEVICE_STATUS_OFFLINE)};
  state.chosen = "R1";
  CHECK(apply(state, StartPressed{}).out.empty());
}

TEST_CASE(
    "TerminalUpdate: a start asks the service, with the size and a new "
    "ticket") {
  TerminalState state = withDevice();
  state.cols = 120U;
  state.rows = 40U;
  const auto step = apply(state, StartPressed{});
  CHECK(std::holds_alternative<ShellStarting>(step.state.phase));
  REQUIRE(step.out.size() == 1U);
  const auto* const start = findCmd<StartShell>(step);
  REQUIRE(start != nullptr);
  CHECK(start->request.serial == "R1");
  CHECK(start->request.cols == 120U);
  CHECK(start->request.rows == 40U);
  CHECK(start->request.ticket == 1U);
  CHECK_FALSE(start->keepScreen);
}

TEST_CASE("TerminalUpdate: a size that changed during the start is sent") {
  TerminalState state = withDevice();
  state = apply(state, StartPressed{}).state;
  state = apply(state, ScreenSized{150U, 40U}).state;
  const auto step = apply(state, FromShell{Started{state.ticket}});
  const auto* const resize = findCmd<ResizeShell>(step);
  REQUIRE(resize != nullptr);
  CHECK(resize->cols == 150U);
  CHECK(resize->rows == 40U);
}

TEST_CASE("TerminalUpdate: a second start while one is active does nothing") {
  const TerminalState state = withDevice();
  const auto first = apply(state, StartPressed{});
  CHECK(apply(first.state, StartPressed{}).out.empty());
}

TEST_CASE("TerminalUpdate: the shell opens, its user is known, and it ends") {
  TerminalState state = withDevice();
  state = apply(state, StartPressed{}).state;
  state = apply(state, FromShell{Started{1U}}).state;
  CHECK(std::holds_alternative<ShellRunning>(state.phase));
  state = apply(state, FromShell{UserKnown{1U, true}}).state;
  CHECK(state.isRoot == true);
  const auto step =
      apply(state, FromShell{Ended{1U, uint8_t{0}, std::nullopt}});
  REQUIRE(std::holds_alternative<ShellEnded>(step.state.phase));
  REQUIRE(step.out.size() == 1U);
  const auto* const note = findCmd<Note>(step);
  REQUIRE(note != nullptr);
  CHECK(note->text == "The shell ended (exit code 0)");
  CHECK_FALSE(note->error);
}

TEST_CASE(
    "TerminalUpdate: a shell that ends with an error shows the reason in red") {
  const TerminalState state = running();
  const Ended ended{1U, std::nullopt,
                    base::Error{base::ERROR_CODE_IO, "The device went away"}};
  const auto step = apply(state, FromShell{ended});
  const auto* const note = findCmd<Note>(step);
  REQUIRE(note != nullptr);
  CHECK(note->text == "The device went away");
  CHECK(note->error);
}

TEST_CASE("TerminalUpdate: news of an old shell is dropped") {
  TerminalState state = running();
  state.ticket = 2U;
  const auto step =
      apply(state, FromShell{Ended{1U, uint8_t{1}, std::nullopt}});
  CHECK(step.out.empty());
  CHECK(std::holds_alternative<ShellRunning>(step.state.phase));
}

TEST_CASE("TerminalUpdate: a stop ends the shell, and its news is not shown") {
  const TerminalState state = running();
  const auto step = apply(state, StopPressed{});
  CHECK(std::holds_alternative<ShellIdle>(step.state.phase));
  CHECK(findCmd<StopShell>(step) != nullptr);
  const auto after =
      apply(step.state, FromShell{Ended{1U, std::nullopt, std::nullopt}});
  CHECK(after.out.empty());
  CHECK(std::holds_alternative<ShellIdle>(after.state.phase));
}

TEST_CASE("TerminalUpdate: keys go to the shell only while it runs") {
  TerminalState state = running();
  const auto step = apply(state, Typed{"ls\r"});
  const auto* const write = findCmd<WriteShell>(step);
  REQUIRE(write != nullptr);
  CHECK(write->bytes == "ls\r");
  state.phase = ShellEnded{};
  CHECK(apply(state, Typed{"ls"}).out.empty());
  state.phase = ShellIdle{};
  CHECK(apply(state, Typed{"ls"}).out.empty());
}

TEST_CASE(
    "TerminalUpdate: a size is kept, and sent only to a shell that runs") {
  TerminalState state = withDevice();
  auto step = apply(state, ScreenSized{100U, 30U});
  CHECK(step.state.cols == 100U);
  CHECK(step.out.empty());
  state = running();
  step = apply(state, ScreenSized{101U, 31U});
  const auto* const resize = findCmd<ResizeShell>(step);
  REQUIRE(resize != nullptr);
  CHECK(resize->cols == 101U);
  CHECK(resize->rows == 31U);
}

TEST_CASE("TerminalUpdate: the device that is gone is not picked any more") {
  const TerminalState state = withDevice();
  const auto step = apply(state, DevicesChanged{{{}, std::nullopt}});
  CHECK_FALSE(step.state.chosen.has_value());
}

TEST_CASE("TerminalUpdate: an error of the device list keeps the pick") {
  const TerminalState state = withDevice();
  const auto step = apply(
      state, DevicesChanged{{{}, base::Error{base::ERROR_CODE_IO, "no adb"}}});
  CHECK(step.state.chosen.has_value());
  CHECK(step.state.devicesError.has_value());
}

TEST_CASE("TerminalUpdate: a device is picked only when it is ready") {
  TerminalState state;
  state.devices = {device("R1"),
                   device("R2", ports::DEVICE_STATUS_UNAUTHORIZED)};
  CHECK(apply(state, DeviceChosen{"R2"}).state.chosen == std::nullopt);
  CHECK(apply(state, DeviceChosen{"R1"}).state.chosen == "R1");
}

TEST_CASE("TerminalUpdate: retry asks the devices") {
  const auto step = apply({}, RetryPressed{});
  CHECK(findCmd<RetryDevices>(step) != nullptr);
}

// The quick commands.

TEST_CASE(
    "TerminalUpdate: a quick command is typed with Enter, and takes the "
    "focus") {
  TerminalState state = running();
  state.groups = {{1U,
                   "g",
                   ui::UserColor{ui::USER_HUE_BLUE},
                   {{2U, "one", "echo one\nls"}}}};
  const auto step = apply(state, QuickPressed{1U, 2U});
  const auto* const write = findCmd<WriteShell>(step);
  REQUIRE(write != nullptr);
  CHECK(write->bytes == "echo one\rls\r");
  CHECK(step.state.focusRequest == state.focusRequest + 1U);
}

TEST_CASE("TerminalUpdate: a quick command while no shell runs does nothing") {
  TerminalState state = withDevice();
  state.groups = {
      {1U, "g", ui::UserColor{ui::USER_HUE_BLUE}, {{2U, "one", "ls"}}}};
  for (const ShellPhase& phase :
       {ShellPhase{ShellIdle{}}, ShellPhase{ShellStarting{}},
        ShellPhase{ShellEnded{}}}) {
    state.phase = phase;
    const auto step = apply(state, QuickPressed{1U, 2U});
    CHECK(step.out.empty());
    CHECK(step.state.focusRequest == state.focusRequest);
  }
}

TEST_CASE("TerminalUpdate: a quick command that is not there does nothing") {
  const TerminalState state = running();
  CHECK(apply(state, QuickPressed{1U, 2U}).out.empty());
}

TEST_CASE("TerminalUpdate: each edit of the groups gives a save") {
  TerminalState state;
  auto step =
      apply(state, GroupAdded{"files", ui::UserColor{ui::USER_HUE_CYAN}});
  REQUIRE(findCmd<SaveQuick>(step) != nullptr);
  CHECK(findCmd<SaveQuick>(step)->groups.size() == 1U);
  state = step.state;
  const uint32_t group = state.groups[0].id;

  step = apply(state, CommandAdded{group, "list", "ls"});
  REQUIRE(findCmd<SaveQuick>(step) != nullptr);
  state = step.state;
  const uint32_t command = state.groups[0].commands[0].id;

  step = apply(state, CommandChanged{group, command, "list all", "ls -la"});
  CHECK(findCmd<SaveQuick>(step)->groups[0].commands[0].command == "ls -la");
  state = step.state;

  step = apply(state,
               GroupChanged{group, "work", ui::UserColor{ui::USER_HUE_RED}});
  CHECK(findCmd<SaveQuick>(step)->groups[0].name == "work");
  state = step.state;

  step = apply(state, TabToggled{group});
  CHECK(findCmd<SaveQuick>(step)->open == std::vector<uint32_t>{group});
  state = step.state;
  CHECK(state.openGroups == std::vector<uint32_t>{group});

  step = apply(state, CommandRemoved{group, command});
  CHECK(findCmd<SaveQuick>(step)->groups[0].commands.empty());
  state = step.state;

  step = apply(state, GroupRemoved{group});
  REQUIRE(findCmd<SaveQuick>(step) != nullptr);
  CHECK(findCmd<SaveQuick>(step)->groups.empty());
  CHECK(findCmd<SaveQuick>(step)->open.empty());
}

TEST_CASE("TerminalUpdate: an edit that changes nothing gives no save") {
  TerminalState state;
  CHECK(apply(state, GroupAdded{"  ", ui::UserColor{ui::USER_HUE_CYAN}})
            .out.empty());
  CHECK(apply(state, GroupRemoved{5U}).out.empty());
  CHECK(apply(state, TabToggled{5U}).out.empty());
  CHECK(apply(state, CommandAdded{5U, "a", "b"}).out.empty());
  state.groups = {{1U, "g", ui::UserColor{ui::USER_HUE_BLUE}, {}}};
  CHECK(apply(state, CommandAdded{1U, " ", "b"}).out.empty());
}

TEST_CASE("TerminalUpdate: tabs open in order and close by a second click") {
  TerminalState state;
  state.groups = {{1U, "a", ui::UserColor{ui::USER_HUE_RED}, {}},
                  {2U, "b", ui::UserColor{ui::USER_HUE_BLUE}, {}}};
  state = apply(state, TabToggled{2U}).state;
  state = apply(state, TabToggled{1U}).state;
  CHECK(state.openGroups == std::vector<uint32_t>{2U, 1U});
  state = apply(state, TabToggled{2U}).state;
  CHECK(state.openGroups == std::vector<uint32_t>{1U});
}

// Root and Unroot.

TEST_CASE(
    "TerminalUpdate: Root while a shell runs asks for a restart, and says so") {
  const auto step = apply(running(), RootPressed{});
  const auto* const restart = findCmd<RestartAdbd>(step);
  REQUIRE(restart != nullptr);
  CHECK(restart->serial == "R1");
  CHECK(restart->user == ports::ADBD_USER_ROOT);
  const auto* const note = findCmd<Note>(step);
  REQUIRE(note != nullptr);
  CHECK(note->text == "Restarting adbd as root…");
  REQUIRE(step.state.restarting.has_value());
  CHECK(step.state.restarting.value_or(AdbdRestart{}).shellBefore);
}

TEST_CASE("TerminalUpdate: Unroot says it restarts as shell") {
  const auto step = apply(withDevice(), UnrootPressed{});
  const auto* const restart = findCmd<RestartAdbd>(step);
  REQUIRE(restart != nullptr);
  CHECK(restart->user == ports::ADBD_USER_SHELL);
  CHECK(findCmd<Note>(step)->text == "Restarting adbd as shell…");
  CHECK_FALSE(step.state.restarting.value_or(AdbdRestart{}).shellBefore);
}

TEST_CASE(
    "TerminalUpdate: Root with no device, or during a restart, does nothing") {
  CHECK(apply({}, RootPressed{}).out.empty());
  const auto first = apply(running(), RootPressed{});
  CHECK(apply(first.state, RootPressed{}).out.empty());
  CHECK(apply(first.state, StartPressed{}).out.empty());
}

TEST_CASE("TerminalUpdate: the end of the shell during Root is not an error") {
  const auto state = apply(running(), RootPressed{}).state;
  const auto step =
      apply(state, FromShell{Ended{1U, std::nullopt,
                                   base::Error{base::ERROR_CODE_IO, "ended"}}});
  CHECK(step.out.empty());
  CHECK(std::holds_alternative<ShellIdle>(step.state.phase));
}

TEST_CASE(
    "TerminalUpdate: when the device is back, a shell that ran starts again") {
  auto state = apply(running(), RootPressed{}).state;
  state =
      apply(state, FromShell{AdbdAnswer{1U, "restarting adbd as root", true}})
          .state;
  state = apply(state, FromShell{Ended{1U, std::nullopt, std::nullopt}}).state;
  const auto step = apply(state, FromShell{AdbdBack{1U, std::nullopt}});
  CHECK_FALSE(step.state.restarting.has_value());
  CHECK(std::holds_alternative<ShellStarting>(step.state.phase));
  CHECK(step.state.ticket == 2U);
  const auto* const start = findCmd<StartShell>(step);
  REQUIRE(start != nullptr);
  CHECK(start->keepScreen);
  CHECK(start->request.ticket == 2U);
  const auto* const note = findCmd<Note>(step);
  REQUIRE(note != nullptr);
  CHECK(note->text == "The device is back. A new shell started.");
  CHECK(note->ticket == 2U);
}

TEST_CASE(
    "TerminalUpdate: the answer to a restart says that the device is awaited") {
  const auto state = apply(running(), RootPressed{}).state;
  const auto step =
      apply(state, FromShell{AdbdAnswer{1U, "restarting adbd as root", true}});
  REQUIRE(step.out.size() == 2U);
  CHECK(std::get<Note>(step.out[0]).text == "restarting adbd as root");
  CHECK(std::get<Note>(step.out[1]).text == "Waiting for R1…");
  CHECK(step.state.restarting.has_value());
}

TEST_CASE(
    "TerminalUpdate: an answer that is not a restart is a note, and the shell "
    "goes on") {
  const auto state = apply(running(), RootPressed{}).state;
  const auto step = apply(
      state, FromShell{AdbdAnswer{
                 1U, "adbd cannot run as root in production builds", false}});
  CHECK_FALSE(step.state.restarting.has_value());
  CHECK(std::holds_alternative<ShellRunning>(step.state.phase));
  REQUIRE(step.out.size() == 1U);
  CHECK(std::get<Note>(step.out[0]).text ==
        "adbd cannot run as root in production builds");
}

TEST_CASE(
    "TerminalUpdate: a device that does not come back is an error, and no "
    "shell starts") {
  const auto state = apply(running(), RootPressed{}).state;
  const auto step = apply(
      state, FromShell{AdbdBack{
                 1U, base::Error{base::ERROR_CODE_IO, "did not come back"}}});
  CHECK_FALSE(step.state.restarting.has_value());
  CHECK(findCmd<StartShell>(step) == nullptr);
  const auto* const note = findCmd<Note>(step);
  REQUIRE(note != nullptr);
  CHECK(note->error);
}

TEST_CASE(
    "TerminalUpdate: Root with no shell starts none when the device is back") {
  const auto state = apply(withDevice(), RootPressed{}).state;
  const auto step = apply(state, FromShell{AdbdBack{0U, std::nullopt}});
  CHECK(step.out.empty());
  CHECK(std::holds_alternative<ShellIdle>(step.state.phase));
}

TEST_CASE(
    "TerminalUpdate: a stop during a restart starts no shell when the device "
    "is back") {
  auto state = apply(running(), RootPressed{}).state;
  state = apply(state, StopPressed{}).state;
  CHECK(state.ticket == 1U);
  const auto step = apply(state, FromShell{AdbdBack{1U, std::nullopt}});
  CHECK(findCmd<StartShell>(step) == nullptr);
}

TEST_CASE("TerminalUpdate: the device stays picked while the daemon restarts") {
  auto state = apply(running(), RootPressed{}).state;
  state.phase = ShellIdle{};
  const auto step =
      apply(state, DevicesChanged{{{device("R1", ports::DEVICE_STATUS_OFFLINE)},
                                   std::nullopt}});
  CHECK(step.state.chosen.has_value());
}

TEST_CASE("TerminalUpdate: imported groups get new IDs and free colors") {
  TerminalState state;
  state.groups = {{7U, "car", {}, {}}};
  state.nextId = 8U;
  const auto step =
      apply(state, GroupsImported{{{"logs", std::nullopt, {{0U, "a", "ls"}}},
                                   {"", std::nullopt, {}}}});
  REQUIRE(step.state.groups.size() == 2U);
  CHECK(step.state.groups[1].id == 8U);
  CHECK(step.state.groups[1].commands[0].id == 9U);
  CHECK(step.state.groups[1].color != step.state.groups[0].color);
  CHECK(findCmd<SaveQuick>(step) != nullptr);
}

TEST_CASE("TerminalUpdate: a put keeps the IDs of paired groups, in order") {
  TerminalState state;
  state.groups = {{1U, "car", {}, {{2U, "a", "ls"}}},
                  {3U, "car", {}, {}},
                  {4U, "gone", {}, {}}};
  state.openGroups = {3U, 4U};
  state.nextId = 5U;
  const auto same = apply(
      state, GroupsPut{{{"car", std::nullopt, {{0U, "a", "ls"}}}}, false});
  CHECK(same.out.empty());
  const auto step =
      apply(state, GroupsPut{{{"car", std::nullopt, {{0U, "b", "id"}}},
                              {"CAR", std::nullopt, {}}},
                             true});
  REQUIRE(step.state.groups.size() == 2U);
  CHECK(step.state.groups[0].id == 1U);
  CHECK(step.state.groups[0].commands[0].label == "b");
  CHECK(step.state.groups[1].id == 3U);
  CHECK(step.state.groups[1].name == "CAR");
  CHECK(step.state.openGroups == std::vector<uint32_t>{3U});
}

}  // namespace iv::terminal
