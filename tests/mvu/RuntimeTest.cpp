// The runtime, driven by a small app that records the order things happen in.

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"
#include "iv/mvu/Runtime.h"

namespace iv::mvu {
namespace {

struct Added {
  std::string text;
};
// Asks for a command, whose answer is another message.
struct Asked {
  std::string text;
};
using Msg = std::variant<Added, Asked>;

struct Question {
  std::string text;
};

struct State {
  std::vector<std::string> log;
  // Cannot be copied, so the runtime must move the state.
  std::unique_ptr<uint32_t> moveOnly = std::make_unique<uint32_t>(7U);
};

class App {
 public:
  using State = iv::mvu::State;
  using Msg = iv::mvu::Msg;
  using Out = Question;

  static Step<State, Out> apply(State i_state, const Msg& i_msg) {
    std::vector<Out> out;
    std::visit(Overloaded{[&i_state](const Added& i_added) {
                            i_state.log.push_back(i_added.text);
                          },
                          [&i_state, &out](const Asked& i_asked) {
                            i_state.log.push_back("asked " + i_asked.text);
                            out.push_back({i_asked.text});
                          }},
               i_msg);
    return {std::move(i_state), std::move(out)};
  }
};

static_assert(Feature<App>);

// Has no apply, so it is not a feature.
class NotAFeature {
 public:
  using State = uint32_t;
  using Msg = uint32_t;
  using Out = uint32_t;
};
static_assert(!Feature<NotAFeature>);

// Answers every question at once.
class Answering final : public EffectRunner<Question, Msg> {
 public:
  void run(const Question& i_cmd, const Dispatch<Msg>& i_dispatch) override {
    asked.push_back(i_cmd.text);
    i_dispatch.send(Added{"answer to " + i_cmd.text});
  }

  std::vector<std::string> asked;
};

// Hands over what it was given, once.
class Waiting final : public Source<Msg> {
 public:
  void poll(const Dispatch<Msg>& i_dispatch) override {
    ++polls;
    for (Msg& msg : std::exchange(waiting, {})) {
      i_dispatch.send(std::move(msg));
    }
  }

  std::vector<Msg> waiting;
  uint32_t polls = 0U;
};

struct Fixture {
  Answering effects;
  Waiting source;
  uint32_t wakes = 0U;
  Runtime<App> runtime{{}, effects, {source}, [this] { ++wakes; }};
};

using Log = std::vector<std::string>;

TEST_CASE("A message changes nothing until the next step") {
  Fixture fixture;
  fixture.runtime.dispatch(Added{"a"});
  fixture.runtime.dispatcher().send(Added{"b"});
  REQUIRE(fixture.runtime.state().log.empty());
  fixture.runtime.step();
  REQUIRE(fixture.runtime.state().log == Log{"a", "b"});
  REQUIRE(*fixture.runtime.state().moveOnly == 7U);
}

TEST_CASE("A command's answer is applied in the same step, after what waits") {
  Fixture fixture;
  fixture.runtime.dispatch(Asked{"x"});
  fixture.runtime.dispatch(Added{"waiting"});
  fixture.runtime.step();
  REQUIRE(fixture.effects.asked == Log{"x"});
  REQUIRE(fixture.runtime.state().log ==
          Log{"asked x", "waiting", "answer to x"});
}

TEST_CASE("Each step polls the sources, after what was already queued") {
  Fixture fixture;
  fixture.runtime.dispatch(Added{"from a view"});
  fixture.source.waiting = {Added{"event 1"}, Added{"event 2"}};
  fixture.runtime.step();
  REQUIRE(fixture.runtime.state().log ==
          Log{"from a view", "event 1", "event 2"});
  fixture.runtime.step();
  REQUIRE(fixture.source.polls == 2U);
  REQUIRE(fixture.runtime.state().log.size() == 3U);
}

TEST_CASE("The window is woken once for messages sent between steps") {
  Fixture fixture;
  fixture.runtime.dispatch(Added{"a"});
  fixture.runtime.dispatch(Added{"b"});
  REQUIRE(fixture.wakes == 1U);
  fixture.runtime.step();
  fixture.runtime.dispatch(Added{"c"});
  REQUIRE(fixture.wakes == 2U);
}

TEST_CASE("What arrives during a step does not wake the window") {
  Fixture fixture;
  fixture.source.waiting = {Asked{"x"}};
  fixture.runtime.step();
  REQUIRE(fixture.runtime.state().log == Log{"asked x", "answer to x"});
  REQUIRE(fixture.wakes == 0U);
}

}  // namespace
}  // namespace iv::mvu
