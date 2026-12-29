#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/ScanGate.h"

namespace iv::logcat {
namespace {

// Keeps what is posted, and gives the events that the test puts in it.
class FakeEngine final : public Engine {
 public:
  std::expected<void, RequestError> post(Request i_request) override {
    if (refuse) {
      return std::unexpected(RequestError{
          std::nullopt, {base::ERROR_CODE_INVALID_ARGUMENT, "wrong"}});
    }
    posted.push_back(std::move(i_request));
    return {};
  }
  std::vector<Event> drain() override { return std::exchange(events, {}); }

  std::vector<Request> posted;
  std::vector<Event> events;
  bool refuse = false;
};

struct Answer {
  uint64_t ticket = 0U;
  uint64_t lineCount = 0U;
};

ScanDone answer(const Answer& i_answer) {
  ScanDone done;
  done.ticket = i_answer.ticket;
  done.lineCount = i_answer.lineCount;
  return done;
}

TEST_CASE("ScanGate: each answer goes to its asker, and the rest pass") {
  FakeEngine engine;
  ScanGate gate(engine);
  std::vector<uint64_t> counted;
  std::vector<uint64_t> found;
  const auto count = gate.count({}, [&counted](const ScanDone& i_done) {
    counted.push_back(i_done.lineCount);
  });
  const auto find = gate.find({}, [&found](const ScanDone& i_done) {
    found.push_back(i_done.lineCount);
  });
  REQUIRE(count.has_value());
  REQUIRE(find.has_value());
  CHECK(*count != *find);
  REQUIRE(engine.posted.size() == 2U);
  CHECK(std::get<CountLinesByTag>(engine.posted[0]).ticket == *count);
  CHECK(std::get<FindLines>(engine.posted[1]).ticket == *find);

  engine.events = {LoadFinished{1U},  answer({*find, 20U}),
                   LoadFinished{2U},  answer({*count, 10U}),
                   answer({99U, 5U}), LoadFinished{3U}};
  const std::vector<Event> events = gate.drain();

  CHECK(counted == std::vector<uint64_t>{10U});
  CHECK(found == std::vector<uint64_t>{20U});
  REQUIRE(events.size() == 3U);
  for (size_t index = 0U; index < 3U; ++index) {
    CHECK(std::get<LoadFinished>(events[index]).run == index + 1U);
  }
  // A second answer to the same ticket is nobody's.
  engine.events = {answer({*count, 11U})};
  CHECK(gate.drain().empty());
  CHECK(counted.size() == 1U);
}

TEST_CASE("ScanGate: no answer after forget, nor for a wrong request") {
  FakeEngine engine;
  ScanGate gate(engine);
  uint32_t calls = 0U;
  const auto done = [&calls](const ScanDone&) { ++calls; };
  const auto ticket = gate.count({}, done);
  REQUIRE(ticket.has_value());
  gate.forget(*ticket);
  engine.refuse = true;
  CHECK_FALSE(gate.find({}, done).has_value());
  engine.events = {answer({*ticket, 1U}), answer({*ticket + 1U, 1U})};
  CHECK(gate.drain().empty());
  CHECK(calls == 0U);
}

TEST_CASE("ScanGate: an answer may ask again and forget others") {
  FakeEngine engine;
  ScanGate gate(engine);
  uint32_t others = 0U;
  std::optional<uint64_t> other;
  const auto first = gate.count({}, [&](const ScanDone&) {
    gate.forget(*other);
    CHECK(gate.count({}, [](const ScanDone&) {}).has_value());
  });
  other = *gate.count({}, [&others](const ScanDone&) { ++others; });
  engine.events = {answer({*first, 1U}), answer({*other, 1U})};
  CHECK(gate.drain().empty());
  CHECK(others == 0U);
  CHECK(engine.posted.size() == 3U);
}

}  // namespace
}  // namespace iv::logcat
