#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "FakePipes.h"
#include "iv/host/FrameLink.h"
#include "iv/host/FrameReader.h"
#include "iv/host/FrameWriter.h"
#include "iv/host/LogWire.h"

namespace iv::host {
namespace {

using namespace std::chrono_literals;

std::vector<Frame> framesIn(const std::vector<std::byte>& i_bytes) {
  FrameReader reader;
  REQUIRE(reader.feed(i_bytes).has_value());
  std::vector<Frame> frames;
  while (auto frame = reader.next()) {
    frames.push_back(std::move(*frame));
  }
  return frames;
}

LogRecord record(const std::string& i_text) {
  return LogRecord{3U, 1U, i_text, 0U};
}

void ignore(const base::Error&) {}

}  // namespace

TEST_CASE("FrameWriter: frames come out whole, in the order sent",
          "[host][frame]") {
  MemoryPipeOut out;
  FrameWriter writer(out, ignore);
  CHECK(writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("one")));
  CHECK(writer.send(FRAME_KIND_VIRTUAL_FILE_MESSAGE, {}));
  CHECK(writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("three")));
  writer.finish();

  // The frames as the wire has them, written by hand.
  std::vector<std::byte> expected = frameBytes(0U, bytesOf("one"));
  const auto second = frameBytes(1U, {});
  const auto third = frameBytes(0U, bytesOf("three"));
  expected.insert(expected.end(), second.begin(), second.end());
  expected.insert(expected.end(), third.begin(), third.end());
  CHECK(out.bytes() == expected);
}

TEST_CASE("FrameWriter: finish writes what is queued", "[host][frame]") {
  MemoryPipeOut out;
  FrameWriter writer(out, ignore);
  for (uint8_t index = 0U; index < 50U; ++index) {
    REQUIRE(writer.send(FRAME_KIND_ENGINE_MESSAGE,
                        std::vector<std::byte>(index, std::byte{index})));
  }
  writer.finish();
  const auto frames = framesIn(out.bytes());
  REQUIRE(frames.size() == 50U);
  for (uint8_t index = 0U; index < 50U; ++index) {
    CHECK(frames[index].payload.size() == index);
  }
}

TEST_CASE("FrameWriter: nothing is sent after finish", "[host][frame]") {
  MemoryPipeOut out;
  FrameWriter writer(out, ignore);
  writer.finish();
  CHECK_FALSE(writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("late")));
  writer.sendLog(record("late"));
  writer.finish();  // again: no harm
  CHECK(out.bytes().empty());
}

TEST_CASE("FrameWriter: many threads send, and each sends in order",
          "[host][frame]") {
  constexpr uint8_t THREADS = 4U;
  constexpr uint32_t PER_THREAD = 200U;
  MemoryPipeOut out;
  FrameWriter writer(out, ignore);
  std::vector<std::thread> senders;
  senders.reserve(THREADS);
  for (uint8_t thread = 0U; thread < THREADS; ++thread) {
    senders.emplace_back([&writer, thread] {
      for (uint32_t number = 0U; number < PER_THREAD; ++number) {
        // The thread, and which of its frames it is, then some more bytes.
        std::vector<std::byte> payload{
            std::byte{thread}, std::byte{static_cast<uint8_t>(number & 0xFFU)},
            std::byte{static_cast<uint8_t>(number >> 8U)}};
        payload.resize(3U + (number % 97U) * 11U, std::byte{thread});
        writer.send(FRAME_KIND_ENGINE_MESSAGE, std::move(payload));
      }
    });
  }
  for (std::thread& sender : senders) {
    sender.join();
  }
  writer.finish();

  const auto frames = framesIn(out.bytes());
  REQUIRE(frames.size() == THREADS * PER_THREAD);
  std::vector<uint32_t> next(THREADS, 0U);
  for (const Frame& frame : frames) {
    const auto thread = static_cast<uint8_t>(frame.payload[0]);
    const uint32_t number = static_cast<uint32_t>(frame.payload[1]) |
                            (static_cast<uint32_t>(frame.payload[2]) << 8U);
    REQUIRE(thread < THREADS);
    CHECK(number == next[thread]++);
  }
}

TEST_CASE("FrameWriter: a payload above the limit is refused",
          "[host][frame]") {
  MemoryPipeOut out;
  FrameWriter writer(out, ignore, {.logCapacity = 4U, .maxPayload = 8U});
  CHECK(writer.send(FRAME_KIND_ENGINE_MESSAGE,
                    std::vector<std::byte>(8U, std::byte{1})));
  CHECK_FALSE(writer.send(FRAME_KIND_ENGINE_MESSAGE,
                          std::vector<std::byte>(9U, std::byte{1})));
  writer.finish();
  CHECK(framesIn(out.bytes()).size() == 1U);
}

TEST_CASE("FrameWriter: a log is a frame of its kind", "[host][frame]") {
  MemoryPipeOut out;
  FrameWriter writer(out, ignore);
  writer.sendLog({5U, 99U, "hello", 0U});
  writer.finish();
  const auto frames = framesIn(out.bytes());
  REQUIRE(frames.size() == 1U);
  CHECK(frames[0].kind == FRAME_KIND_LOG_MESSAGE);
  const auto got = LogWire::decode(frames[0].payload);
  REQUIRE(got.has_value());
  CHECK(got->text == "hello");
  CHECK(got->severity == 5U);
  CHECK(got->timeMs == 99U);
}

TEST_CASE("FrameWriter: a log never waits for a pipe that takes nothing",
          "[host][frame]") {
  MemoryPipeOut out;
  out.close();
  FrameWriter writer(out, ignore, {.logCapacity = 4U});
  // The writer is in a write that waits, with this frame.
  REQUIRE(writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("stuck")));
  out.waitForWrites(1U);

  // Four wait in the queue, and six are dropped, without waiting.
  const auto start = std::chrono::steady_clock::now();
  for (uint32_t number = 0U; number < 10U; ++number) {
    writer.sendLog(record("log " + std::to_string(number)));
  }
  CHECK(std::chrono::steady_clock::now() - start < 1s);
  CHECK(writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("more")));

  out.open();
  // The queued four, which are logged before the frame that waits, are out.
  const size_t stuck = frameBytes(0U, bytesOf("stuck")).size();
  const size_t four = [&] {
    size_t size = 0U;
    for (uint32_t number = 0U; number < 4U; ++number) {
      size += FRAME_HEADER_BYTES +
              LogWire::encode(record("log " + std::to_string(number))).size();
    }
    return size;
  }();
  out.waitForBytes(stuck + four);

  // The next record that gets in says how many were lost before it.
  writer.sendLog(record("after"));
  writer.finish();

  std::vector<LogRecord> logs;
  for (const Frame& frame : framesIn(out.bytes())) {
    if (frame.kind == FRAME_KIND_LOG_MESSAGE) {
      logs.push_back(*LogWire::decode(frame.payload));
    }
  }
  REQUIRE(logs.size() == 5U);
  for (size_t index = 0U; index < 4U; ++index) {
    CHECK(logs[index].text == "log " + std::to_string(index));
    CHECK(logs[index].dropped == 0U);
  }
  CHECK(logs[4].text == "after");
  CHECK(logs[4].dropped == 6U);
}

TEST_CASE("FrameWriter: a failed write calls onBroken once, and stops sends",
          "[host][frame]") {
  MemoryPipeOut out;
  out.failAfter(1U);
  std::atomic<int> broken{0};
  std::atomic<bool> told{false};
  FrameWriter writer(out, [&](const base::Error& i_why) {
    CHECK(i_why.code == base::ERROR_CODE_IO);
    ++broken;
    told = true;
  });
  for (uint32_t number = 0U; number < 5U; ++number) {
    writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("frame"));
  }
  while (!told) {
    std::this_thread::sleep_for(1ms);
  }
  CHECK_FALSE(writer.send(FRAME_KIND_ENGINE_MESSAGE, bytesOf("late")));
  writer.sendLog(record("late"));
  writer.finish();
  CHECK(broken == 1);
  // Only the first write got through.
  CHECK(framesIn(out.bytes()).size() == 1U);
}

TEST_CASE("FrameLink: a message goes out as a frame of the kind",
          "[host][frame]") {
  MemoryPipeOut out;
  FrameWriter writer(out, ignore);
  FrameLink link(writer, FRAME_KIND_ENGINE_MESSAGE);
  const auto message = bytesOf("a message");
  link.send(message);
  writer.finish();
  CHECK(out.bytes() == frameBytes(0U, message));
}

}  // namespace iv::host
