// A session streaming from a fake device. The device's log is read on a thread
// of its own, and all else happens here, one step at a time.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "FakeDevices.h"
#include "SessionHarness.h"

namespace iv::logcat {
namespace {

// Long enough that a test waiting this long has failed.
constexpr std::chrono::seconds PATIENCE{10};

class StreamHarness {
 public:
  explicit StreamHarness(const bool i_canStream = true)
      : m_looper(std::make_shared<Looper>()),
        m_session(Ports{m_files, m_executor, i_canStream ? &m_devices : nullptr,
                        i_canStream ? &m_store : nullptr},
                  m_looper, SETTINGS, [] {}),
        m_input(*m_looper) {}

  StreamHarness(const StreamHarness&) = delete;
  StreamHarness& operator=(const StreamHarness&) = delete;

  // A thread may still be opening a log when the test ends.
  ~StreamHarness() { m_devices.release(); }

  void post(Request i_request) {
    const bool posted = m_input.post(std::move(i_request)).has_value();
    REQUIRE(posted);
    handleMessages();
  }

  // Runs tasks and handles messages until i_done.
  template <class Done>
  void until(const Done& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
    while (true) {
      handleMessages();
      if (i_done()) {
        return;
      }
      REQUIRE(std::chrono::steady_clock::now() < deadline);
      if (m_executor.waitingCount() > 0U) {
        m_executor.run(0U);
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
  }

  void untilRows(const uint64_t i_run, const uint64_t i_count) {
    until([this, i_run, i_count] { return rowCount(i_run) == i_count; });
  }

  void untilStatus(const StreamStatus i_status) {
    until([this, i_status] {
      const auto changes = changesOf();
      return !changes.empty() && changes.back().status == i_status;
    });
  }

  void untilFinished(const uint64_t i_run) {
    until([this, i_run] {
      return outcomeOf(m_events, i_run).finishedCount > 0U;
    });
  }

  // The newest row count of a load, or 0 if it has told none.
  uint64_t rowCount(const uint64_t i_run) const {
    const Outcome outcome = outcomeOf(m_events, i_run);
    return outcome.rowCounts.empty() ? 0U : outcome.rowCounts.back();
  }

  std::vector<StreamChanged> changesOf() const {
    std::vector<StreamChanged> changes;
    for (const Event& event : m_events) {
      if (const auto* const change = std::get_if<StreamChanged>(&event)) {
        changes.push_back(*change);
      }
    }
    return changes;
  }

  // The messages of the rows there are, as a fetch of them answers.
  std::vector<std::string> fetchMessages(const uint32_t i_count) {
    const uint64_t ticket = ++m_ticket;
    post(FetchRows{uint64_t{0}, i_count, ticket});
    until([this, ticket] { return answerOf(ticket).has_value(); });
    std::vector<std::string> messages;
    const RowsReady answer = answerOf(ticket).value_or(RowsReady{});
    messages.reserve(answer.rows.size());
    for (const Row& row : answer.rows) {
      messages.emplace_back(RowText::of(row, row.message));
    }
    return messages;
  }

  std::optional<RowsReady> answerOf(const uint64_t i_ticket) const {
    for (const RowsReady& ready : answersOf(m_events)) {
      if (ready.ticket == i_ticket) {
        return ready;
      }
    }
    return std::nullopt;
  }

  FakeDeviceService& devices() { return m_devices; }
  MemoryTempFileStore& store() { return m_store; }
  MemoryFileSystem& files() { return m_files; }
  const std::vector<Event>& events() const { return m_events; }

 private:
  void handleMessages() {
    while (m_looper->loopOnce(m_session)) {
      for (Event& event : m_session.drain()) {
        m_events.push_back(std::move(event));
      }
    }
  }

  MemoryFileSystem m_files;
  MemoryTempFileStore m_store;
  FakeDeviceService m_devices;
  ManualExecutor m_executor;
  std::shared_ptr<Looper> m_looper;
  Session m_session;
  InputManager m_input;
  std::vector<Event> m_events;
  uint64_t m_ticket = 0U;
};

// What went wrong, or nothing if all was well.
std::string messageOf(const std::optional<base::Error>& i_error) {
  return i_error.value_or(base::Error{}).message;
}

// The messages of the rows of a log made by makeLog.
std::vector<std::string> messagesOf(const std::string& i_name,
                                    const LogFile& i_log) {
  std::vector<std::string> messages;
  messages.reserve(i_log.rowLines.size());
  for (const uint64_t line : i_log.rowLines) {
    messages.push_back(std::format("{} {}", i_name, line));
  }
  return messages;
}

void sendInPieces(FakeLog& o_log, const std::string& i_text,
                  const size_t i_size) {
  for (size_t start = 0U; start < i_text.size(); start += i_size) {
    o_log.send(i_text.substr(start, i_size));
  }
}

FilterSet hiding(const std::string& i_message) {
  FilterSet set;
  Predicate when;
  when.message = TextMatch{i_message, false};
  set.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, when});
  return set;
}

TEST_CASE("Session shows a stream as it arrives, and keeps what arrived") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile first = makeLog("first", 100U);
  const LogFile second = makeLog("second", 50U);

  harness.post(StartStream{"abc"});
  sendInPieces(*device, first.content, 37U);
  harness.untilRows(1U, first.rowCount);
  CHECK(harness.fetchMessages(200U) == messagesOf("first", first));
  sendInPieces(*device, second.content, 1000U);
  harness.untilRows(1U, first.rowCount + second.rowCount);

  harness.post(StopStream{});
  harness.untilStatus(STREAM_STATUS_STOPPED);
  harness.untilFinished(1U);

  CHECK(harness.store().content("logcat-1.log") ==
        first.content + second.content);
  const auto changes = harness.changesOf();
  REQUIRE(changes.size() == 3U);
  CHECK(changes[0].status == STREAM_STATUS_STARTING);
  CHECK(changes[1].status == STREAM_STATUS_RUNNING);
  CHECK_FALSE(changes[2].error.has_value());  // it was asked to stop
  CHECK(changes[2].run == 1U);
  for (const StreamChanged& change : changes) {
    CHECK(change.file == "logcat-1.log");
  }
  const Outcome outcome = outcomeOf(harness.events(), 1U);
  CHECK(outcome.errors.empty());
  CHECK(outcome.finishedCount == 1U);
  CHECK(outcome.progress.back().fileCount == 1U);
  CHECK(outcome.progress.back().lineCount == 150U);
  checkOrdered(outcome);

  // What it brought is still there to read.
  std::vector<std::string> all = messagesOf("first", first);
  const std::vector<std::string> more = messagesOf("second", second);
  all.insert(all.end(), more.begin(), more.end());
  CHECK(harness.fetchMessages(200U) == all);
}

TEST_CASE("Session never shows half a line") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const std::string line = "11-29 09:21:04.103  1  2 D Tag: ";

  harness.post(StartStream{"abc"});
  device->send(std::format("{0}one\n{0}tw", line));
  harness.untilRows(1U, 1U);
  CHECK(harness.store().content("logcat-1.log") == line + "one\n");

  device->send(std::format("o\n{}no end", line));
  harness.untilRows(1U, 2U);
  CHECK(harness.fetchMessages(9U) == std::vector<std::string>{"one", "two"});

  // Only when the stream stops is the unfinished line written, as it is.
  harness.until([&device] { return device->isRead(); });
  harness.post(StopStream{});
  harness.untilFinished(1U);
  CHECK(harness.store().content("logcat-1.log") ==
        std::format("{0}one\n{0}two\n{0}no end", line));
  CHECK(harness.fetchMessages(9U) ==
        std::vector<std::string>{"one", "two", "no end"});
}

TEST_CASE("Session says why a stream ended by itself") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 20U);

  harness.post(StartStream{"abc"});
  device->send(log.content);
  device->end();
  harness.untilStatus(STREAM_STATUS_STOPPED);
  harness.untilFinished(1U);

  const auto changes = harness.changesOf();
  CHECK(messageOf(changes.back().error) == "the device's log ended");
  CHECK(harness.rowCount(1U) == log.rowCount);
}

TEST_CASE("Session reads a stream again for new filters, and goes on") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 200U);
  const size_t half = log.content.find('\n', log.content.size() / 2U) + 1U;

  harness.post(StartStream{"abc"});
  sendInPieces(*device, log.content.substr(0U, half), 111U);
  harness.until([&harness, half] {
    return harness.store().content("logcat-1.log").size() == half;
  });
  harness.post(SetFilters{hiding("1$")});
  sendInPieces(*device, log.content.substr(half), 111U);

  std::vector<std::string> shown = messagesOf("dev", log);
  std::erase_if(shown, [](const std::string& i_message) {
    return i_message.ends_with('1');
  });
  harness.untilRows(2U, shown.size());
  CHECK(harness.fetchMessages(500U) == shown);
  CHECK(harness.store().content("logcat-1.log") == log.content);

  // The stream is the same one, known by the load it began with.
  harness.post(StopStream{});
  harness.untilStatus(STREAM_STATUS_STOPPED);
  harness.untilFinished(2U);
  CHECK(harness.changesOf().back().run == 1U);

  // And a set that is changed after the end reads it all once more.
  harness.post(SetFilters{FilterSet{}});
  harness.untilFinished(3U);
  CHECK(harness.rowCount(3U) == log.rowCount);
}

TEST_CASE("Session answers a fetch of a hidden line during a stream") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 100U);
  harness.post(StartStream{"abc"});
  device->send(log.content);
  harness.untilRows(1U, log.rowCount);

  // Everything is hidden, so no line to anchor on will come soon.
  harness.post(SetFilters{hiding("dev")});
  harness.post(FetchRows{LineId{0U, 50U}, 10U, 77U});
  harness.until([&harness] { return harness.answerOf(77U).has_value(); });

  const RowsReady answer = harness.answerOf(77U).value_or(RowsReady{});
  CHECK(answer.rows.empty());
  CHECK_FALSE(answer.anchorRow.has_value());
}

TEST_CASE("Session searches what a stream has brought") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 100U);
  harness.post(StartStream{"abc"});
  device->send(log.content);
  harness.untilRows(1U, log.rowCount);

  harness.post(StartSearch{TextMatch{"dev 4.$", false}});
  harness.until([&harness] {
    return std::ranges::any_of(harness.events(), [](const Event& i_event) {
      return std::holds_alternative<SearchFinished>(i_event);
    });
  });

  uint64_t hits = 0U;
  for (const Event& event : harness.events()) {
    if (const auto* const progress = std::get_if<SearchProgress>(&event)) {
      hits = progress->hitCount;
    }
  }
  // Lines 40 to 49, of which 42 and 49 do not parse.
  CHECK(hits == 8U);
}

TEST_CASE("Session reports a log that cannot be opened, and leaves no file") {
  StreamHarness harness;

  harness.post(StartStream{"gone"});
  harness.untilStatus(STREAM_STATUS_STOPPED);
  harness.untilFinished(1U);

  const auto changes = harness.changesOf();
  REQUIRE(changes.size() == 2U);
  CHECK(messageOf(changes.back().error) == "no such device");
  CHECK_FALSE(harness.store().has("logcat-1.log"));
  CHECK(harness.rowCount(1U) == 0U);
}

TEST_CASE("Session stops a stream whose file cannot take more") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 20U);
  harness.store().limit(log.content.size());

  harness.post(StartStream{"abc"});
  device->send(log.content);
  harness.untilRows(1U, log.rowCount);
  device->send("one more line\n");
  harness.untilStatus(STREAM_STATUS_STOPPED);

  CHECK(messageOf(harness.changesOf().back().error) == "no space left");
  CHECK(harness.fetchMessages(100U) == messagesOf("dev", log));
}

TEST_CASE("Session counts a load for a stream it cannot start") {
  const bool canStream = false;
  StreamHarness unable(canStream);
  StreamHarness broken;
  broken.store().breakCreating();

  for (StreamHarness* const harness : {&unable, &broken}) {
    harness->post(StartStream{"abc"});

    const auto changes = harness->changesOf();
    REQUIRE(changes.size() == 1U);
    CHECK(changes[0].status == STREAM_STATUS_STOPPED);
    CHECK(changes[0].run == 1U);
    CHECK(changes[0].error.has_value());
    CHECK(changes[0].file.empty());
    CHECK(outcomeOf(harness->events(), 1U).rowCounts ==
          std::vector<uint64_t>{0U});

    // The app counts a load for new filters, so there must be one.
    harness->post(SetFilters{FilterSet{}});
    CHECK(outcomeOf(harness->events(), 2U).rowCounts ==
          std::vector<uint64_t>{0U});
  }
}

TEST_CASE("Session ends a stream when files are opened, and keeps its file") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile streamed = makeLog("dev", 30U);
  const LogFile opened = makeLog("file", 10U);
  harness.files().add("file", opened.content);
  harness.post(StartStream{"abc"});
  device->send(streamed.content);
  harness.untilRows(1U, streamed.rowCount);

  harness.post(OpenFiles{{"file"}});
  harness.untilFinished(2U);
  harness.until([&device] { return device->isCancelled(); });

  CHECK(harness.changesOf().back().status == STREAM_STATUS_STOPPED);
  CHECK(harness.changesOf().back().run == 1U);
  CHECK(harness.fetchMessages(100U) == messagesOf("file", opened));
  CHECK(harness.store().content("logcat-1.log") == streamed.content);
  CHECK(outcomeOf(harness.events(), 1U).finishedCount == 0U);
}

TEST_CASE("Session starts each stream in a file of its own") {
  StreamHarness harness;
  const auto one = harness.devices().addLog();
  const auto two = harness.devices().addLog();
  const LogFile first = makeLog("one", 20U);
  const LogFile second = makeLog("two", 10U);
  harness.post(StartStream{"abc"});
  one->send(first.content);
  harness.untilRows(1U, first.rowCount);

  harness.post(StartStream{"abc"});
  two->send(second.content);
  harness.untilRows(2U, second.rowCount);

  CHECK(one->isCancelled());
  CHECK(harness.fetchMessages(100U) == messagesOf("two", second));
  CHECK(harness.store().content("logcat-1.log") == first.content);
  CHECK(harness.store().content("logcat-2.log") == second.content);
}

TEST_CASE("Session does not wait for a log that is slow to open") {
  StreamHarness harness;
  harness.devices().hold();
  const auto device = harness.devices().addLog();

  harness.post(StartStream{"abc"});
  harness.devices().waitUntilOpening();
  // Both are handled while the log is still being opened.
  harness.post(StopStream{});
  harness.post(CloseSession{});
  CHECK(harness.changesOf().back().status == STREAM_STATUS_STOPPED);
  harness.devices().release();
  device->send("too late\n");

  CHECK(outcomeOf(harness.events(), 2U).rowCounts == std::vector<uint64_t>{0U});
}

TEST_CASE("Session passes on the devices, and a wish to try again") {
  StreamHarness harness;
  REQUIRE(harness.devices().isWatched());

  harness.devices().tell(
      {{ports::Device{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  harness.post(RetryDevices{});

  const auto* const list = std::get_if<DeviceList>(&harness.events().back());
  REQUIRE(list != nullptr);
  REQUIRE(list->devices.size() == 1U);
  CHECK(list->devices[0].serial == "abc");
  CHECK(harness.devices().retryCount() == 1U);
}

}  // namespace
}  // namespace iv::logcat
