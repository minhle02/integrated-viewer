// Streams written from a fake device into files in memory, on a device loop
// of its own thread. The test waits for what the service says.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <mutex>
#include <optional>
#include <semaphore>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "FakeDevices.h"
#include "iv/logcat/capture/CaptureService.h"

namespace iv::logcat {
namespace {

// Long enough that a test waiting this long has failed.
constexpr std::chrono::seconds PATIENCE{10};

// Keeps what it is told of a file, from whatever thread.
class Follower final : public ports::GrowthListener {
 public:
  void grew(const ports::FileExtent& i_extent) override {
    const std::lock_guard lock(m_mutex);
    m_told.push_back(i_extent);
  }

  std::vector<ports::FileExtent> told() {
    const std::lock_guard lock(m_mutex);
    return m_told;
  }

 private:
  std::mutex m_mutex;
  std::vector<ports::FileExtent> m_told;
};

class Rig {
 public:
  Rig()
      : m_loop(m_devices),
        m_service(m_loop.router(), m_devices, m_store,
                  [this] { m_wake.release(); }) {
    m_loop.start();
  }
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;
  Rig(Rig&&) = delete;
  Rig& operator=(Rig&&) = delete;
  // The loop stops before the service ends.
  ~Rig() { m_loop.shutdown(); }

  // Takes what the service says until i_done.
  template <class Done>
  void until(const Done& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
    while (true) {
      take();
      if (i_done()) {
        return;
      }
      REQUIRE(std::chrono::steady_clock::now() < deadline);
      [[maybe_unused]] const bool woken =
          m_wake.try_acquire_for(std::chrono::milliseconds(1));
    }
  }

  void untilStatus(const uint64_t i_ticket, const StreamStatus i_status) {
    until([this, i_ticket, i_status] {
      const auto changes = changesOf(i_ticket);
      return !changes.empty() && changes.back().status == i_status;
    });
  }

  void untilJoin(const uint64_t i_ticket, const JoinState i_join) {
    until([this, i_ticket, i_join] {
      const auto changes = changesOf(i_ticket);
      return !changes.empty() && changes.back().join == i_join;
    });
  }

  void untilContent(const std::string& i_name, const std::string& i_content) {
    until([this, &i_name, &i_content] {
      return m_store.content(i_name) == i_content;
    });
  }

  void take() {
    for (StreamEvent& event : m_service.drain()) {
      m_events.push_back(std::move(event));
    }
  }

  std::vector<StreamChanged> changesOf(const uint64_t i_ticket) const {
    std::vector<StreamChanged> changes;
    for (const StreamEvent& event : m_events) {
      const auto* const change = std::get_if<StreamChanged>(&event);
      if (change != nullptr && change->ticket == i_ticket) {
        changes.push_back(*change);
      }
    }
    return changes;
  }

  // What went wrong with the stream, or nothing.
  std::string errorOf(const uint64_t i_ticket) const {
    const auto changes = changesOf(i_ticket);
    if (changes.empty()) {
      return {};
    }
    return changes.back().error.value_or(base::Error{}).message;
  }

  FakeDeviceService& devices() { return m_devices; }
  MemoryTempFileStore& store() { return m_store; }
  CaptureService& service() { return m_service; }
  const std::vector<StreamEvent>& events() const { return m_events; }

 private:
  FakeDeviceService m_devices;
  MemoryTempFileStore m_store;
  std::counting_semaphore<> m_wake{0};
  TestDeviceLoop m_loop;
  CaptureService m_service;
  std::vector<StreamEvent> m_events;
};

ports::FileRef captureOf(const std::string& i_name) {
  return {ports::VOLUME_ID_CAPTURES, i_name};
}

constexpr std::string_view LINE = "11-29 09:21:04.103  1  2 D Tag: ";

// A whole line of the log, with i_message.
std::string lineOf(const std::string_view i_message) {
  return std::format("{}{}\n", LINE, i_message);
}

// What a follow answered, or one that says it did not.
ports::FileExtent answered(const std::optional<ports::FileExtent>& i_extent) {
  return i_extent.value_or(ports::FileExtent{~uint64_t{0}, false});
}

TEST_CASE("A stream is written in whole lines, and told of") {
  Rig rig;
  const auto device = rig.devices().addLog();

  rig.service().start({"abc", 7U, {}});
  rig.untilStatus(7U, STREAM_STATUS_RUNNING);
  Follower follower;
  const ports::FileExtent begun =
      answered(rig.service().follow(captureOf("logcat-1.log"), follower));
  CHECK(begun.size == 0U);
  CHECK_FALSE(begun.ended);

  device->send(std::format("{0}one\n{0}tw", LINE));
  rig.untilContent("logcat-1.log", lineOf("one"));
  device->send(std::format("o\n{}no end", LINE));
  rig.untilContent("logcat-1.log", std::format("{0}one\n{0}two\n", LINE));

  // Only when the stream stops is the unfinished line written, as it is.
  rig.until([&device] { return device->isRead(); });
  rig.service().stop();
  rig.untilStatus(7U, STREAM_STATUS_STOPPED);

  const std::string all = std::format("{0}one\n{0}two\n{0}no end", LINE);
  CHECK(rig.store().content("logcat-1.log") == all);
  const auto changes = rig.changesOf(7U);
  REQUIRE(changes.size() == 3U);
  CHECK(changes[0].status == STREAM_STATUS_STARTING);
  CHECK(changes[1].status == STREAM_STATUS_RUNNING);
  CHECK_FALSE(changes[2].error.has_value());  // it was asked to stop
  for (const StreamChanged& change : changes) {
    CHECK(change.file == captureOf("logcat-1.log"));
  }
  const auto told = follower.told();
  REQUIRE_FALSE(told.empty());
  CHECK(told.back().ended);
  CHECK(told.back().size == all.size());
  CHECK(std::ranges::is_sorted(told, {}, &ports::FileExtent::size));
}

TEST_CASE("A stream says why it ended by itself") {
  Rig rig;
  const auto device = rig.devices().addLog();

  rig.service().start({"abc", 1U, {}});
  device->send(lineOf("one"));
  device->end();
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  CHECK(rig.errorOf(1U) == "the device's log ended");
  CHECK(rig.store().content("logcat-1.log") == lineOf("one"));
}

TEST_CASE("A log that cannot be opened is reported, and leaves no file") {
  Rig rig;

  rig.service().start({"gone", 1U, {}});
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  REQUIRE(rig.changesOf(1U).size() == 2U);
  CHECK(rig.errorOf(1U) == "no such device");
  CHECK_FALSE(rig.store().has("logcat-1.log"));

  // The file is gone, but who loads it learns that there is nothing to read.
  Follower follower;
  const ports::FileExtent extent =
      answered(rig.service().follow(captureOf("logcat-1.log"), follower));
  CHECK(extent.size == 0U);
  CHECK(extent.ended);
}

TEST_CASE("A stream whose file cannot be made says so, and has none") {
  Rig rig;
  rig.store().breakCreating();

  rig.service().start({"abc", 1U, {}});
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  const auto changes = rig.changesOf(1U);
  REQUIRE(changes.size() == 1U);
  CHECK(changes[0].file.path.empty());
  CHECK(rig.errorOf(1U) == "cannot make a file");
}

TEST_CASE("A stream stops when its file cannot take more") {
  Rig rig;
  const auto device = rig.devices().addLog();
  const std::string first = lineOf("one");
  rig.store().limit(first.size());

  rig.service().start({"abc", 1U, {}});
  device->send(first);
  rig.untilContent("logcat-1.log", first);
  device->send(lineOf("two"));
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  CHECK(rig.errorOf(1U) == "no space left");
  CHECK(rig.store().content("logcat-1.log") == first);
}

TEST_CASE("Each stream has a file of its own, and ends the one before") {
  Rig rig;
  const auto one = rig.devices().addLog();
  const auto two = rig.devices().addLog();
  rig.service().start({"abc", 1U, {}});
  rig.untilStatus(1U, STREAM_STATUS_RUNNING);
  Follower first;
  REQUIRE(rig.service().follow(captureOf("logcat-1.log"), first));
  one->send(lineOf("one"));
  rig.untilContent("logcat-1.log", lineOf("one"));

  rig.service().start({"abc", 2U, {}});
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);
  two->send(lineOf("two"));
  rig.untilContent("logcat-2.log", lineOf("two"));

  CHECK(one->isCancelled());
  CHECK(rig.errorOf(1U).empty());
  REQUIRE_FALSE(first.told().empty());
  CHECK(first.told().back().ended);
  CHECK(rig.store().content("logcat-1.log") == lineOf("one"));
}

TEST_CASE("A log that is slow to open is not waited for") {
  Rig rig;
  rig.devices().hold();
  const auto device = rig.devices().addLog();

  rig.service().start({"abc", 1U, {}});
  rig.devices().waitUntilOpening();
  // Neither call waits for it.
  rig.service().stop();
  rig.service().start({"abc", 2U, {}});
  rig.devices().release();
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  CHECK(rig.errorOf(1U).empty());
  CHECK_FALSE(rig.store().has("logcat-1.log"));
}

TEST_CASE("Only the first ask follows a file") {
  Rig rig;
  const auto device = rig.devices().addLog();
  Follower follower;
  CHECK_FALSE(rig.service().follow(captureOf("logcat-1.log"), follower));

  rig.service().start({"abc", 1U, {}});
  rig.untilStatus(1U, STREAM_STATUS_RUNNING);
  // The same path on another volume is another file.
  CHECK_FALSE(
      rig.service().follow({ports::VOLUME_ID_FILES, "logcat-1.log"}, follower));
  REQUIRE(rig.service().follow(captureOf("logcat-1.log"), follower));
  Follower later;
  CHECK_FALSE(rig.service().follow(captureOf("logcat-1.log"), later));

  rig.service().unfollow(follower);
  device->send(lineOf("one"));
  rig.untilContent("logcat-1.log", lineOf("one"));
  rig.service().stop();
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  CHECK(follower.told().empty());
  CHECK(later.told().empty());
}

// A stream that joins the capture "source.log".
StartStream joining(const uint64_t i_ticket) {
  return {"abc", i_ticket, captureOf("source.log")};
}

constexpr std::string_view DIVIDER = "--------- beginning of main\n";

TEST_CASE("A join copies the other capture up to the stream's first line") {
  Rig rig;
  const auto device = rig.devices().addLog();
  rig.store().put("source.log",
                  lineOf("one") + lineOf("two") + lineOf("three"));

  rig.service().start(joining(1U));
  rig.untilJoin(1U, JOIN_STATE_JOINING);
  // logcat starts with a divider, then its newest line, which the other
  // capture has already.
  device->send(std::string(DIVIDER) + lineOf("three") + lineOf("four"));
  rig.untilJoin(1U, JOIN_STATE_JOINED);
  device->send(lineOf("five"));

  const std::string all = lineOf("one") + lineOf("two") + lineOf("three") +
                          lineOf("four") + lineOf("five");
  rig.untilContent("logcat-1.log", all);
  CHECK(rig.changesOf(1U).back().status == STREAM_STATUS_RUNNING);
}

TEST_CASE("A join waits for the other capture to get the first line") {
  Rig rig;
  const auto device = rig.devices().addLog();
  rig.store().put("source.log", lineOf("one"));

  rig.service().start(joining(1U));
  device->send(lineOf("two") + lineOf("three"));
  rig.until([&device] { return device->isRead(); });
  // The other window writes a little late, and then more.
  std::this_thread::sleep_for(std::chrono::milliseconds(120));
  rig.store().add("source.log", lineOf("two") + lineOf("three") + lineOf("x"));
  rig.untilJoin(1U, JOIN_STATE_JOINED);

  rig.untilContent("logcat-1.log",
                   lineOf("one") + lineOf("two") + lineOf("three"));
}

TEST_CASE("A join that finds no first line keeps both, and says so") {
  Rig rig;
  const auto device = rig.devices().addLog();
  rig.store().put("source.log", lineOf("one") + "half a li");

  rig.service().start(joining(1U));
  device->send(lineOf("two"));
  rig.untilJoin(1U, JOIN_STATE_GAP);

  // The other capture's whole lines, then the stream.
  rig.untilContent("logcat-1.log", lineOf("one") + lineOf("two"));
}

TEST_CASE("A join of a capture that is gone streams on, with a gap") {
  Rig rig;
  const auto device = rig.devices().addLog();

  rig.service().start(joining(1U));
  device->send(lineOf("two"));
  rig.untilJoin(1U, JOIN_STATE_GAP);

  rig.untilContent("logcat-1.log", lineOf("two"));
}

TEST_CASE("A join whose stream stops at once still copies the other capture") {
  Rig rig;
  const auto device = rig.devices().addLog();
  rig.store().put("source.log", lineOf("one") + lineOf("two"));

  // Stopped at any time: before the device's log is open, or while the
  // stream waits for its first line.
  rig.service().start(joining(1U));
  rig.service().stop();
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  CHECK(rig.store().content("logcat-1.log") == lineOf("one") + lineOf("two"));
  CHECK(rig.changesOf(1U).back().join == JOIN_STATE_JOINED);
  CHECK(rig.errorOf(1U).empty());
}

TEST_CASE("A join with no device still copies the other capture") {
  Rig rig;
  rig.store().put("source.log", lineOf("one"));

  rig.service().start({"gone", 1U, captureOf("source.log")});
  rig.untilStatus(1U, STREAM_STATUS_STOPPED);

  CHECK(rig.errorOf(1U) == "no such device");
  CHECK(rig.store().content("logcat-1.log") == lineOf("one"));
  CHECK(rig.changesOf(1U).back().join == JOIN_STATE_JOINED);
}

TEST_CASE("A store tells whether its file is still written") {
  MemoryTempFileStore store;
  auto file = store.create();
  REQUIRE(file);
  CHECK(store.isWritten(captureOf("logcat-1.log")) == true);
  file->reset();
  CHECK(store.isWritten(captureOf("logcat-1.log")) == false);
  CHECK_FALSE(store.isWritten(captureOf("none.log")).has_value());
}

TEST_CASE("The newest devices are told of, and a wish to try again is passed") {
  Rig rig;
  REQUIRE(rig.devices().isWatched());

  rig.devices().tell({{}, base::Error{base::ERROR_CODE_IO, "no adb"}});
  rig.devices().tell(
      {{ports::Device{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});
  rig.service().retry();
  rig.take();

  REQUIRE(rig.events().size() == 1U);
  const auto* const list = std::get_if<DeviceList>(&rig.events().front());
  REQUIRE(list != nullptr);
  REQUIRE(list->devices.size() == 1U);
  CHECK(list->devices[0].serial == "abc");
  CHECK(rig.devices().retryCount() == 1U);
}

}  // namespace
}  // namespace iv::logcat
