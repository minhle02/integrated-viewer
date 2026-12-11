// A session streaming from a fake device. The device's log is read on a thread
// of its own, and all else happens here, one step at a time.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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
#include "MemoryCacheStore.h"
#include "SessionHarness.h"
#include "cache/Journal.h"

namespace iv::logcat {
namespace {

// Long enough that a test waiting this long has failed.
constexpr std::chrono::seconds PATIENCE{10};

class StreamHarness {
 public:
  // With i_cached, the capture is cached as it arrives.
  explicit StreamHarness(const bool i_canStream = true,
                         const bool i_cached = false)
      : m_looper(std::make_shared<Looper>()),
        m_session(
            Ports{m_routed, m_executor, i_canStream ? &m_devices : nullptr,
                  i_canStream ? &m_store : nullptr,
                  i_cached ? &m_caches : nullptr},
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

  // Runs up to i_tasks waiting tasks, with the messages between them, and no
  // more: a test that wants layers to change while work is half done.
  void spin(const uint32_t i_tasks) {
    handleMessages();
    for (uint32_t task = 0U; task < i_tasks; ++task) {
      if (m_executor.waitingCount() == 0U) {
        std::this_thread::sleep_for(std::chrono::microseconds(200));
      } else {
        m_executor.run(0U);
      }
      handleMessages();
    }
  }

  void untilRows(const uint64_t i_run, const uint64_t i_count,
                 const uint64_t i_view = 0U) {
    until([this, i_run, i_count, i_view] {
      return rowCount(i_run, i_view) == i_count;
    });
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

  // The newest row count of a view of the log, or 0 if it has told none.
  uint64_t rowCount(const uint64_t i_run, const uint64_t i_view = 0U) const {
    const Outcome outcome = outcomeOf(m_events, {i_run, PANEL_LOG, i_view});
    return outcome.rowCounts.empty() ? 0U : outcome.rowCounts.back();
  }

  // Runs until the log has been checked as far as it can be.
  void untilCaughtUp(const uint64_t i_run, const uint64_t i_view) {
    until([this, i_run, i_view] {
      return foundBy(m_events, {i_run, PANEL_LOG, i_view}).finishedCount > 0U;
    });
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
  MemoryCacheStore& caches() { return m_caches; }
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
  StreamingFiles m_routed{m_files, m_store};
  MemoryCacheStore m_caches;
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
    messages.push_back(isMarker(line) ? std::string(MARKER_LINE)
                                      : std::format("{} {}", i_name, line));
  }
  return messages;
}

void sendInPieces(FakeLog& o_log, const std::string& i_text,
                  const size_t i_size) {
  for (size_t start = 0U; start < i_text.size(); start += i_size) {
    o_log.send(i_text.substr(start, i_size));
  }
}

SetLayer hiding(const std::string& i_message) {
  return SetLayer{LAYER_FILTERS, hidingMessage(i_message), LAYER_EXTENT_ALL};
}

TEST_CASE("Session shows a stream as it arrives, and keeps what arrived") {
  const bool cached = GENERATE(false, true);
  CAPTURE(cached);
  StreamHarness harness(true, cached);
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
    CHECK(change.file ==
          ports::FileRef{ports::VOLUME_ID_CAPTURES, "logcat-1.log"});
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
  const bool cached = GENERATE(false, true);
  CAPTURE(cached);
  StreamHarness harness(true, cached);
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

TEST_CASE("Session checks a stream again for new filters, and goes on") {
  const bool cached = GENERATE(false, true);
  CAPTURE(cached);
  StreamHarness harness(true, cached);
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 200U);
  const size_t half = log.content.find('\n', log.content.size() / 2U) + 1U;

  harness.post(StartStream{"abc"});
  sendInPieces(*device, log.content.substr(0U, half), 111U);
  harness.until([&harness, half] {
    return harness.store().content("logcat-1.log").size() == half;
  });
  harness.post(hiding("1$"));
  sendInPieces(*device, log.content.substr(half), 111U);

  std::vector<std::string> shown = messagesOf("dev", log);
  std::erase_if(shown, [](const std::string& i_message) {
    return i_message.ends_with('1');
  });
  harness.untilRows(1U, shown.size(), 1U);
  CHECK(harness.fetchMessages(500U) == shown);
  CHECK(harness.store().content("logcat-1.log") == log.content);

  // The same load and the same stream: no other run came.
  CHECK(std::ranges::all_of(harness.events(), [](const Event& i_event) {
    return runOf(i_event) <= 1U;
  }));
  harness.post(StopStream{});
  harness.untilStatus(STREAM_STATUS_STOPPED);
  harness.untilFinished(1U);
  CHECK(harness.changesOf().back().run == 1U);

  // And a layer that is changed after the end checks it all once more.
  harness.post(SetLayer{LAYER_FILTERS, {}, LAYER_EXTENT_ALL});
  harness.untilCaughtUp(1U, 2U);
  CHECK(harness.rowCount(1U, 2U) == log.rowCount);
}

TEST_CASE("Session answers a fetch of a hidden line during a stream") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 100U);
  harness.post(StartStream{"abc"});
  device->send(log.content);
  harness.untilRows(1U, log.rowCount);

  // Everything is hidden, the markers too, so no line to anchor on will come
  // soon.
  harness.post(hiding("dev|beginning of main"));
  harness.post(FetchRows{LineId{0U, 50U}, 10U, 77U});
  harness.until([&harness] { return harness.answerOf(77U).has_value(); });

  const RowsReady answer = harness.answerOf(77U).value_or(RowsReady{});
  CHECK(answer.rows.empty());
  CHECK_FALSE(answer.anchorRow.has_value());
}

TEST_CASE("Session searches what a stream has brought") {
  const bool cached = GENERATE(false, true);
  CAPTURE(cached);
  StreamHarness harness(true, cached);
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 100U);
  harness.post(StartStream{"abc"});
  device->send(log.content);
  harness.untilRows(1U, log.rowCount);

  harness.post(
      SetLayer{LAYER_SEARCH, searchFor("dev 4.$"), LAYER_EXTENT_SHOWN});
  harness.until([&harness] {
    return foundBy(harness.events(), {1U, PANEL_SEARCH, 1U}).finishedCount > 0U;
  });

  const Found found = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U});
  // Lines 40 to 49, of which 42 and 49 do not parse.
  CHECK(found.progress.back().rowCount == 8U);
}

TEST_CASE(
    "Session's search of a stream stops where it was when Enter was hit") {
  StreamHarness harness;
  const auto device = harness.devices().addLog();
  const LogFile first = makeLog("dev", 100U);
  const LogFile later = makeLog("dev", 100U);
  harness.post(StartStream{"abc"});
  device->send(first.content);
  harness.untilRows(1U, first.rowCount);

  harness.post(
      SetLayer{LAYER_SEARCH, searchFor("dev 4.$"), LAYER_EXTENT_SHOWN});
  harness.until([&harness] {
    return foundBy(harness.events(), {1U, PANEL_SEARCH, 1U}).finishedCount > 0U;
  });
  // Lines keep arriving, and the log takes them. The search does not.
  device->send(later.content);
  harness.untilRows(1U, first.rowCount + later.rowCount);

  const Found found = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U});
  CHECK(found.finishedCount == 1U);
  CHECK(found.progress.back().rowCount == 8U);
  CHECK(found.progress.back().linesToCheck == first.rowCount);

  // Another Enter takes in what came since.
  harness.post(
      SetLayer{LAYER_SEARCH, searchFor("dev 4.$"), LAYER_EXTENT_SHOWN});
  harness.until([&harness] {
    return foundBy(harness.events(), {1U, PANEL_SEARCH, 2U}).finishedCount > 0U;
  });
  CHECK(foundBy(harness.events(), {1U, PANEL_SEARCH, 2U})
            .progress.back()
            .rowCount == 16U);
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
    CHECK(changes[0].file.path.empty());
    CHECK(outcomeOf(harness->events(), 1U).rowCounts ==
          std::vector<uint64_t>{0U});

    // New filters start no load: the log is a new view of the same one.
    harness->post(SetLayer{LAYER_FILTERS, {}, LAYER_EXTENT_ALL});
    CHECK(outcomeOf(harness->events(), 2U).rowCounts.empty());
    CHECK(outcomeOf(harness->events(), {1U, PANEL_LOG, 1U}).rowCounts ==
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

  harness.post(OpenFiles{{{ports::VOLUME_ID_FILES, "file"}}});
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

// The journal of the capture's cache.
JournalRead captureJournal(StreamHarness& o_harness) {
  MemoryByteSource source(
      o_harness.caches().content("logcat-1.log", ports::CACHE_FILE_JOURNAL));
  JournalRead read;
  REQUIRE(Journal::read(source, read).has_value());
  return read;
}

TEST_CASE("Cached stream: whole blocks are written, and sealed at the end") {
  StreamHarness harness(true, true);
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 100U);

  harness.post(StartStream{"abc"});
  sendInPieces(*device, log.content, 50U);
  harness.untilRows(1U, log.rowCount);
  // Blocks of the block size are in the cache, and the rest is the tail.
  const JournalRead running = captureJournal(harness);
  CHECK_FALSE(running.sealed);
  REQUIRE_FALSE(running.records.empty());
  uint64_t cached = 0U;
  for (const BlockRecord& record : running.records) {
    CHECK(record.sourceOffset == cached);
    cached = record.sourceEnd();
  }
  CHECK(cached < log.content.size());

  harness.post(StopStream{});
  harness.untilFinished(1U);
  const JournalRead ended = captureJournal(harness);
  CHECK(ended.sealed);
  CHECK(ended.sealedSourceSize == log.content.size());
  CHECK(ended.records.back().sourceEnd() == log.content.size());
  CHECK(harness.fetchMessages(200U) == messagesOf("dev", log));
}

TEST_CASE(
    "Cached stream: the tail is filtered and searched before it is kept") {
  StreamHarness harness(true, true);
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 4U);  // less than a block

  harness.post(StartStream{"abc"});
  device->send(log.content);
  harness.untilRows(1U, log.rowCount);
  CHECK(captureJournal(harness).records.empty());

  harness.post(hiding("dev 2$"));
  harness.untilRows(1U, log.rowCount - 1U, 1U);
  harness.post(SetLayer{LAYER_SEARCH, searchFor("dev 3$"), LAYER_EXTENT_SHOWN});
  // The filter gave the search panel its view 1, and the search its view 2.
  harness.until([&harness] {
    return foundBy(harness.events(), {1U, PANEL_SEARCH, 2U}).finishedCount > 0U;
  });
  CHECK(foundBy(harness.events(), {1U, PANEL_SEARCH, 2U})
            .progress.back()
            .rowCount == 1U);
  CHECK(captureJournal(harness).records.empty());
}

TEST_CASE("Cached stream: rows do not move as the tail grows into blocks") {
  StreamHarness harness(true, true);
  const auto device = harness.devices().addLog();
  const LogFile log = makeLog("dev", 60U);
  const std::vector<std::string> all = messagesOf("dev", log);

  harness.post(StartStream{"abc"});
  std::string sent;
  size_t lines = 0U;
  for (size_t start = 0U; start < log.content.size();) {
    const size_t end = log.content.find('\n', start) + 1U;
    device->send(log.content.substr(start, end - start));
    start = end;
    ++lines;
    if (lines % 6U == 0U) {
      harness.untilRows(1U, lines);
      const std::vector<std::string> expected(
          all.begin(), all.begin() + static_cast<std::ptrdiff_t>(lines));
      CHECK(harness.fetchMessages(200U) == expected);
    }
  }
  harness.untilRows(1U, log.rowCount);
  CHECK(harness.fetchMessages(200U) == all);
}

TEST_CASE(
    "Cached stream: rows only grow as the tail crosses a change of date") {
  StreamHarness harness(true, true);
  const auto device = harness.devices().addLog();

  harness.post(StartStream{"abc"});
  uint64_t lines = 0U;
  uint64_t last = 0U;
  // Three dates, as a device's buffer holds when it has run over midnight, and
  // lines of an odd length, so that blocks end in different places.
  for (uint32_t day = 28U; day <= 30U; ++day) {
    for (uint32_t line = 0U; line < 40U; ++line) {
      device->send(std::format("11-{} 23:59:{:02}.103  1  2 D Tag: {} {}\n",
                               day, line % 60U, std::string(line % 17U, 'x'),
                               line));
      ++lines;
      if (line % 5U == 0U) {
        harness.untilRows(1U, lines);
        const uint64_t now = harness.rowCount(1U);
        CHECK(now >= last);
        last = now;
      }
    }
  }
  harness.untilRows(1U, lines);
  CHECK(harness.fetchMessages(200U).size() == 120U);
}

TEST_CASE("Cached stream: a buffer dumped at once, then more, only adds rows") {
  StreamHarness harness(true, true);
  const auto device = harness.devices().addLog();

  harness.post(StartStream{"abc"});
  std::string dump;
  uint64_t lines = 0U;
  for (uint32_t day = 28U; day <= 29U; ++day) {
    for (uint32_t line = 0U; line < 3000U; ++line) {
      dump += std::format("11-{} 10:00:{:02}.103  1  2 D Tag: {} {}\n", day,
                          line % 60U, std::string(line % 13U, 'y'), line);
      ++lines;
    }
  }
  device->send(dump);
  uint64_t last = 0U;
  // Then lines trickle in, as they do once the device has caught up.
  for (uint32_t line = 0U; line < 200U; ++line) {
    device->send(std::format("11-29 10:01:{:02}.103  1  2 I Live: {}\n",
                             line % 60U, line));
    ++lines;
    if (line % 10U == 0U) {
      harness.until([&] { return harness.rowCount(1U) >= last; });
      last = harness.rowCount(1U);
    }
  }
  harness.untilRows(1U, lines);
  CHECK(harness.rowCount(1U) == lines);
}

TEST_CASE("Cached stream: layers that change as the tail grows keep the rows") {
  // Layers change at every turn of work that is half done, and lines go on
  // arriving. A debug build stops if a panel's rows ever lose a line's worth.
  for (uint32_t seed = 1U; seed <= 40U; ++seed) {
    CAPTURE(seed);
    StreamHarness harness(true, true);
    const auto device = harness.devices().addLog();
    harness.post(StartStream{"abc"});

    uint32_t state = seed * 2654435761U;
    const auto next = [&state](const uint32_t i_below) {
      state = state * 1664525U + 1013904223U;
      return (state >> 16U) % i_below;
    };
    uint64_t lines = 0U;
    for (uint32_t turn = 0U; turn < 300U; ++turn) {
      const uint32_t batch = 1U + next(4U);
      for (uint32_t one = 0U; one < batch; ++one) {
        device->send(std::format("11-29 09:21:{:02}.103  1  2 D Tag: line {}\n",
                                 lines % 60U, lines));
        ++lines;
      }
      switch (next(8U)) {
        case 5:
          harness.post(
              SetLayer{LAYER_QUICK, hidingMessage("line 7"), LAYER_EXTENT_ALL});
          break;
        case 6:
          harness.post(SetLayer{LAYER_QUICK, {}, LAYER_EXTENT_ALL});
          break;
        case 0:
          harness.post(
              SetLayer{LAYER_SEARCH, searchFor("line 1"), LAYER_EXTENT_SHOWN});
          break;
        case 1:
          harness.post(SetLayer{LAYER_SEARCH, searchFor("nothing like it"),
                                LAYER_EXTENT_SHOWN});
          break;
        case 2:
          harness.post(SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL});
          break;
        case 3:
          harness.post(hiding("line 3"));
          break;
        case 4:
          harness.post(SetLayer{LAYER_FILTERS, {}, LAYER_EXTENT_ALL});
          break;
        default:
          break;
      }
      harness.spin(next(6U));
    }
    harness.spin(20U);
  }
}

TEST_CASE("Cached stream: a search keeps the lines of the tail as it grows") {
  StreamHarness harness(true, true);
  const auto device = harness.devices().addLog();
  harness.post(StartStream{"abc"});

  uint64_t lines = 0U;
  const auto send = [&] {
    device->send(std::format("11-29 09:21:{:02}.103  1  2 D Tag: line {}\n",
                             lines % 60U, lines));
    ++lines;
    harness.untilRows(1U, lines);
  };
  send();
  send();
  // A search of what is shown, which is the one block the stream has so far:
  // its tail, which is read again each time the capture grows.
  harness.post(SetLayer{LAYER_SEARCH, searchFor("Tag"), LAYER_EXTENT_SHOWN});
  harness.until([&harness] {
    return foundBy(harness.events(), {1U, PANEL_SEARCH, 1U}).finishedCount > 0U;
  });
  uint64_t found = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U})
                       .progress.back()
                       .rowCount;
  CHECK(found == 2U);

  // Each line is a new read of the tail. The tail is still the block the search
  // covers, so its lines are searched, and the results never shrink.
  for (uint32_t more = 0U; more < 12U; ++more) {
    send();
    harness.spin(30U);
    const uint64_t now = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U})
                             .progress.back()
                             .rowCount;
    CHECK(now >= found);
    found = now;
  }
  // The tail's lines are searched as it grows, but the blocks that came after
  // the block the search covered are not: it is a snapshot.
  CHECK(found > 2U);
  CHECK(found < lines);
}

}  // namespace
}  // namespace iv::logcat
