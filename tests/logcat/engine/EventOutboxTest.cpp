#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>
#include <variant>
#include <vector>

#include "EventOutbox.h"

namespace iv::logcat {
namespace {

LoadProgress progress(const uint64_t i_lineCount) {
  LoadProgress event;
  event.lineCount = i_lineCount;
  return event;
}

TEST_CASE("EventOutbox gives the events in order, once") {
  EventOutbox outbox([] {});
  CHECK(outbox.drain().empty());

  outbox.publish(EngineError{1U, std::nullopt, {}});
  outbox.publish(LoadFinished{2U});

  const std::vector<Event> events = outbox.drain();
  REQUIRE(events.size() == 2U);
  CHECK(std::holds_alternative<EngineError>(events[0]));
  CHECK(std::holds_alternative<LoadFinished>(events[1]));
  CHECK(outbox.drain().empty());
}

TEST_CASE("EventOutbox keeps only the newest progress and row count") {
  EventOutbox outbox([] {});

  outbox.publish(progress(1U));
  outbox.publish(PanelProgress{1U, PANEL_LOG, 0U, 10U, 0U, 0U});
  outbox.publish(EngineError{1U, std::nullopt, {}});
  outbox.publish(RowsReady{});
  outbox.publish(progress(2U));
  outbox.publish(RowsReady{});
  outbox.publish(PanelProgress{1U, PANEL_LOG, 0U, 20U, 0U, 0U});

  const std::vector<Event> events = outbox.drain();
  REQUIRE(events.size() == 5U);
  CHECK(std::holds_alternative<EngineError>(events[0]));
  CHECK(std::holds_alternative<RowsReady>(events[1]));
  CHECK(std::get<LoadProgress>(events[2]).lineCount == 2U);
  CHECK(std::holds_alternative<RowsReady>(events[3]));
  CHECK(std::get<PanelProgress>(events[4]).rowCount == 20U);
}

TEST_CASE("EventOutbox keeps the newest progress of each panel") {
  EventOutbox outbox([] {});

  outbox.publish(PanelProgress{1U, PANEL_SEARCH, 1U, 1U, 1U, 9U});
  outbox.publish(PanelProgress{1U, PANEL_LOG, 0U, 7U, 7U, 9U});
  outbox.publish(PanelProgress{1U, PANEL_SEARCH, 1U, 2U, 5U, 9U});
  outbox.publish(PanelFinished{1U, PANEL_SEARCH, 1U});

  const std::vector<Event> events = outbox.drain();
  REQUIRE(events.size() == 3U);
  CHECK(std::get<PanelProgress>(events[0]).panel == PANEL_LOG);
  CHECK(std::get<PanelProgress>(events[1]).linesChecked == 5U);
  CHECK(std::holds_alternative<PanelFinished>(events[2]));
}

TEST_CASE("EventOutbox wakes only when it was empty") {
  uint32_t wakeCount = 0U;
  EventOutbox outbox([&wakeCount] { ++wakeCount; });

  outbox.publish(progress(1U));
  outbox.publish(progress(2U));
  outbox.publish(LoadFinished{1U});
  CHECK(wakeCount == 1U);

  outbox.drain();
  outbox.publish(progress(3U));
  CHECK(wakeCount == 2U);
}

TEST_CASE("EventOutbox lets the wake function drain it") {
  std::vector<Event> collected;
  EventOutbox* self = nullptr;
  EventOutbox outbox([&] {
    for (Event& event : self->drain()) {
      collected.push_back(std::move(event));
    }
  });
  self = &outbox;

  outbox.publish(LoadFinished{1U});
  outbox.publish(LoadFinished{2U});

  CHECK(collected.size() == 2U);
}

TEST_CASE("EventOutbox loses nothing between threads") {
  constexpr size_t EVENT_COUNT = 1000U;
  EventOutbox outbox([] {});
  size_t collected = 0U;

  std::thread publisher([&outbox] {
    for (size_t index = 0U; index < EVENT_COUNT; ++index) {
      outbox.publish(LoadFinished{index});
    }
  });
  while (collected < EVENT_COUNT) {
    collected += outbox.drain().size();
  }
  publisher.join();

  CHECK(collected == EVENT_COUNT);
}

}  // namespace
}  // namespace iv::logcat
