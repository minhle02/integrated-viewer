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

const ports::DeviceSnapshot DEVICES{
    {{"R1", ports::DEVICE_STATUS_READY}, {"R2", ports::DEVICE_STATUS_OFFLINE}},
    {}};

}  // namespace

TEST_CASE("ScrcpyLink: it follows the scrcpy runtime") {
  NoEffects<scrcpy::MirrorCmd, scrcpy::MirrorMsg> effects;
  mvu::Runtime<scrcpy::MirrorUpdate> runtime(scrcpy::MirrorState{}, effects, {},
                                             [] {});
  ScrcpyLink link(runtime);
  CHECK_FALSE(link.active());
  CHECK_FALSE(link.hasReady("R1"));
  runtime.dispatch(scrcpy::DevicesChanged{DEVICES});
  runtime.step();
  CHECK(link.hasReady("R1"));
  CHECK_FALSE(link.hasReady("R2"));
  link.choose("R1");
  runtime.step();
  CHECK(link.chosen() == std::optional<std::string>("R1"));
  runtime.dispatch(scrcpy::StartPressed{});
  runtime.step();
  CHECK(link.active());
  link.stop();
  runtime.step();
  CHECK_FALSE(link.active());
}

TEST_CASE("TerminalLink: it follows the terminal runtime") {
  NoEffects<terminal::TerminalCmd, terminal::TerminalMsg> effects;
  mvu::Runtime<terminal::TerminalUpdate> runtime(terminal::TerminalState{},
                                                 effects, {}, [] {});
  TerminalLink link(runtime);
  CHECK_FALSE(link.active());
  runtime.dispatch(terminal::DevicesChanged{DEVICES});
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
  TerminalLink link(runtime);
  CHECK(link.active());
}

TEST_CASE("LogcatLink: it follows the logcat runtime") {
  NoEffects<logcat::Cmd, logcat::AppMsg> effects;
  mvu::Runtime<logcat::AppUpdate> runtime(logcat::AppState{}, effects, {},
                                          [] {});
  LogcatLink link(runtime);
  CHECK_FALSE(link.active());
  runtime.dispatch(
      logcat::ToStream{logcat::DevicesListed{{DEVICES.devices, std::nullopt}}});
  runtime.step();
  CHECK(link.hasReady("R1"));
  CHECK_FALSE(link.hasReady("R2"));
  link.choose("R1");
  runtime.step();
  CHECK(link.chosen() == std::optional<std::string>("R1"));
}

}  // namespace iv::apps
