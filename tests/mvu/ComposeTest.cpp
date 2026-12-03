// A parent holding two children of one kind, as the log and the search results
// hold a list of rows each.

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Compose.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Overloaded.h"

namespace iv::mvu {
namespace {

// Counts clicks, and says so each time the count reaches a multiple of two.
class Counter {
 public:
  struct State {
    uint32_t count = 0U;
  };
  struct Clicked {};
  struct Cleared {};
  using Msg = std::variant<Clicked, Cleared>;
  struct Even {
    uint32_t count = 0U;
  };
  using Out = Even;

  static Step<State, Out> apply(State i_state, const Msg& i_msg) {
    std::vector<Out> out;
    std::visit(Overloaded{[&i_state, &out](const Clicked&) {
                            ++i_state.count;
                            if (i_state.count % 2U == 0U) {
                              out.push_back({i_state.count});
                            }
                          },
                          [&i_state](const Cleared&) { i_state.count = 0U; }},
               i_msg);
    return {i_state, std::move(out)};
  }
};

static_assert(Feature<Counter>);

struct ToLeft {
  Counter::Msg msg;
};
struct ToRight {
  Counter::Msg msg;
};
using ParentMsg = std::variant<ToLeft, ToRight>;

TEST_CASE("A child changes its own part, and its parent hears what it asks") {
  Counter::State left;
  const Counter::State right;
  REQUIRE(Compose::child<Counter>(left, Counter::Clicked{}).empty());
  const auto asked = Compose::child<Counter>(left, Counter::Clicked{});
  REQUIRE(asked.size() == 1U);
  REQUIRE(asked.front().count == 2U);
  REQUIRE(left.count == 2U);
  REQUIRE(right.count == 0U);
}

TEST_CASE("A child's dispatcher wraps each message with whose it is") {
  std::vector<ParentMsg> sent;
  const Dispatch<ParentMsg> parent(
      [&sent](ParentMsg i_msg) { sent.push_back(i_msg); });
  const Dispatch<Counter::Msg> right = parent.child<ToRight>();
  right.send(Counter::Cleared{});
  parent.child<ToLeft>().send(Counter::Clicked{});

  REQUIRE(sent.size() == 2U);
  const auto* const first = std::get_if<ToRight>(&sent.front());
  REQUIRE(first != nullptr);
  REQUIRE(std::holds_alternative<Counter::Cleared>(first->msg));
  const auto* const second = std::get_if<ToLeft>(&sent.back());
  REQUIRE(second != nullptr);
  REQUIRE(std::holds_alternative<Counter::Clicked>(second->msg));
}

}  // namespace
}  // namespace iv::mvu
