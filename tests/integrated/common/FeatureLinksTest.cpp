// The links over the real updates of the three features, with no effects.

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <optional>
#include <string>

#include "LogcatLink.h"
#include "ScrcpyLink.h"
#include "TerminalLink.h"

namespace iv::apps {
namespace {

template <class Cmd, class Msg>
class NoEffects final : public mvu::EffectRunner<Cmd, Msg> {
 public:
  void run(const Cmd& /*i_cmd*/,
           const mvu::Dispatch<Msg>& /*i_dispatch*/) override {}
};

const ports::DeviceSnapshot& devices() {
  static const ports::DeviceSnapshot snapshot{
      {{"R1", ports::DEVICE_STATUS_READY},
       {"R2", ports::DEVICE_STATUS_OFFLINE}},
      {}};
  return snapshot;
}

}  // namespace

TEST_CASE("ScrcpyLink: it follows the scrcpy runtime") {
  NoEffects<scrcpy::MirrorCmd, scrcpy::MirrorMsg> effects;
  mvu::Runtime<scrcpy::MirrorUpdate> runtime(scrcpy::MirrorState{}, effects, {},
                                             [] {});
  ScrcpyLink link(runtime);
  CHECK_FALSE(link.active());
  CHECK_FALSE(link.hasReady("R1"));
  runtime.dispatch(scrcpy::DevicesChanged{devices()});
  runtime.step();
  CHECK(link.hasReady("R1"));
  CHECK_FALSE(link.hasReady("R2"));
  link.choose("R1");
  runtime.step();
  CHECK(link.chosen() == std::optional<std::string>("R1"));
  runtime.dispatch(scrcpy::StartPressed{});
  runtime.step();
  CHECK(link.active());
  CHECK_FALSE(link.lost());
  link.stop();
  runtime.step();
  CHECK_FALSE(link.active());
  CHECK_FALSE(link.lost());  // the user asked for it
}

TEST_CASE("ScrcpyLink: start, and a mirror that ends with an error is lost") {
  NoEffects<scrcpy::MirrorCmd, scrcpy::MirrorMsg> effects;
  mvu::Runtime<scrcpy::MirrorUpdate> runtime(scrcpy::MirrorState{}, effects, {},
                                             [] {});
  ScrcpyLink link(runtime);
  runtime.dispatch(scrcpy::DevicesChanged{devices()});
  link.choose("R1");
  runtime.step();
  link.start();
  runtime.step();
  CHECK(link.active());
  const base::Error error{base::ERROR_CODE_IO, "gone"};
  runtime.dispatch(scrcpy::FromMirror{scrcpy::Stopped{1U, error}});
  runtime.step();
  CHECK_FALSE(link.active());
  CHECK(link.lost());
}

TEST_CASE("ScrcpyLink: startable only with a list that has the display") {
  NoEffects<scrcpy::MirrorCmd, scrcpy::MirrorMsg> effects;
  mvu::Runtime<scrcpy::MirrorUpdate> runtime(scrcpy::MirrorState{}, effects, {},
                                             [] {});
  ScrcpyLink link(runtime);
  runtime.dispatch(scrcpy::DevicesChanged{devices()});
  link.choose("R1");
  runtime.step();
  // Display 0, but the list is not known yet.
  CHECK_FALSE(link.startable());
  const uint64_t asked = runtime.state().listTicket;
  // A refresh reads the list again.
  link.refresh();
  runtime.step();
  CHECK(runtime.state().listTicket == asked + 1U);
  runtime.dispatch(scrcpy::FromMirror{scrcpy::DisplaysListed{
      asked + 1U, {{0U, 1080U, 1920U, "Built-in Screen"}}, {}}});
  runtime.step();
  CHECK(link.startable());
  // A display that the list does not have.
  runtime.dispatch(scrcpy::DisplayChosen{2U});
  runtime.step();
  CHECK_FALSE(link.startable());
}

TEST_CASE("TerminalLink: start, and a shell is lost only with an error") {
  NoEffects<terminal::TerminalCmd, terminal::TerminalMsg> effects;
  mvu::Runtime<terminal::TerminalUpdate> runtime(terminal::TerminalState{},
                                                 effects, {}, [] {});
  TerminalLink link(runtime);
  runtime.dispatch(terminal::DevicesChanged{devices()});
  link.choose("R1");
  runtime.step();
  link.start();
  runtime.step();
  CHECK(link.active());
  terminal::Ended exited;
  exited.ticket = 1U;
  exited.exitCode = 0U;
  runtime.dispatch(terminal::FromShell{exited});
  runtime.step();
  CHECK_FALSE(link.active());
  CHECK_FALSE(link.lost());  // the user typed exit

  link.start();
  runtime.step();
  CHECK(link.active());
  terminal::Ended broken;
  broken.ticket = 2U;
  broken.error = base::Error{base::ERROR_CODE_IO, "gone"};
  runtime.dispatch(terminal::FromShell{broken});
  runtime.step();
  CHECK_FALSE(link.active());
  CHECK(link.lost());
}

TEST_CASE("TerminalLink: it follows the terminal runtime") {
  NoEffects<terminal::TerminalCmd, terminal::TerminalMsg> effects;
  mvu::Runtime<terminal::TerminalUpdate> runtime(terminal::TerminalState{},
                                                 effects, {}, [] {});
  TerminalLink link(runtime);
  CHECK_FALSE(link.active());
  runtime.dispatch(terminal::DevicesChanged{devices()});
  runtime.step();
  CHECK(link.hasReady("R1"));
  CHECK_FALSE(link.hasReady("R2"));
  link.choose("R1");
  runtime.step();
  CHECK(link.chosen() == std::optional<std::string>("R1"));
  runtime.dispatch(terminal::StartPressed{});
  runtime.step();
  CHECK(link.active());
  link.stop();
  runtime.step();
  CHECK_FALSE(link.active());
}

TEST_CASE("TerminalLink: a restart of adbd is busy too") {
  NoEffects<terminal::TerminalCmd, terminal::TerminalMsg> effects;
  terminal::TerminalState state;
  state.restarting = terminal::AdbdRestart{};
  mvu::Runtime<terminal::TerminalUpdate> runtime(state, effects, {}, [] {});
  const TerminalLink link(runtime);
  CHECK(link.active());
}

TEST_CASE("LogcatLink: it follows the logcat runtime") {
  NoEffects<logcat::Cmd, logcat::AppMsg> effects;
  mvu::Runtime<logcat::AppUpdate> runtime(logcat::AppState{}, effects, {},
                                          [] {});
  LogcatLink link(runtime);
  CHECK_FALSE(link.active());
  runtime.dispatch(logcat::ToStream{
      logcat::DevicesListed{{devices().devices, std::nullopt}}});
  runtime.step();
  CHECK(link.hasReady("R1"));
  CHECK_FALSE(link.hasReady("R2"));
  link.choose("R1");
  runtime.step();
  CHECK(link.chosen() == std::optional<std::string>("R1"));
}

}  // namespace iv::apps
