#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <span>
#include <string>
#include <thread>

#include "iv/scrcpy/api/MirrorStream.h"

namespace iv::scrcpy {
namespace {

void give(MirrorStream& o_stream, const StreamOutput i_output,
          const std::string& i_bytes) {
  REQUIRE(o_stream.append(i_output, std::as_bytes(std::span(i_bytes))));
}

}  // namespace

TEST_CASE(
    "MirrorStream: lines come with no end of line, the last one at the end") {
  MirrorStream stream;
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT, "one\r\ntwo\nthr");

  CHECK(stream.takeLine(STREAM_OUTPUT_STDOUT) == "one");
  CHECK(stream.takeLine(STREAM_OUTPUT_STDOUT) == "two");
  CHECK_FALSE(stream.hasLine(STREAM_OUTPUT_STDOUT));
  CHECK_FALSE(stream.takeLine(STREAM_OUTPUT_STDOUT).has_value());
  give(stream, STREAM_OUTPUT_STDOUT, "ee");
  stream.end(STREAM_FAULT_NONE);
  CHECK_FALSE(stream.drained(STREAM_OUTPUT_STDOUT));
  CHECK(stream.takeLine(STREAM_OUTPUT_STDOUT) == "three");
  CHECK(stream.drained(STREAM_OUTPUT_STDOUT));
}

TEST_CASE("MirrorStream: a long line comes in pieces") {
  MirrorStream stream;
  stream.opened(true);
  const size_t longest = MirrorStream::LONGEST_LINE;
  give(stream, STREAM_OUTPUT_STDOUT, std::string(longest + 10U, 'x') + "\n");

  CHECK(stream.takeLine(STREAM_OUTPUT_STDOUT) == std::string(longest, 'x'));
  CHECK(stream.takeLine(STREAM_OUTPUT_STDOUT) == std::string(10U, 'x'));
  CHECK(stream.waiting(STREAM_OUTPUT_STDOUT) == 0U);
}

TEST_CASE("MirrorStream: take gives at most what is asked") {
  MirrorStream stream;
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDERR, "hello");
  CHECK(stream.take(STREAM_OUTPUT_STDERR, 2U) == "he");
  CHECK(stream.waiting(STREAM_OUTPUT_STDERR) == 3U);
  CHECK(stream.waiting(STREAM_OUTPUT_STDOUT) == 0U);
  CHECK(stream.take(STREAM_OUTPUT_STDERR, 100U) == "llo");
}

TEST_CASE("MirrorStream: with no shell protocol 2, stderr ends at once") {
  MirrorStream plain;
  plain.opened(false);
  CHECK(plain.drained(STREAM_OUTPUT_STDERR));
  CHECK_FALSE(plain.drained(STREAM_OUTPUT_STDOUT));

  MirrorStream separate;
  separate.opened(true);
  CHECK_FALSE(separate.drained(STREAM_OUTPUT_STDERR));
}

TEST_CASE("MirrorStream: the reader waits for room past MOST_WAITING") {
  MirrorStream stream;
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT,
       std::string(MirrorStream::MOST_WAITING, 'a'));
  std::atomic<bool> done{false};
  std::thread reader([&] {
    const std::string more = "b";
    static_cast<void>(
        stream.append(STREAM_OUTPUT_STDOUT, std::as_bytes(std::span(more))));
    done = true;
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  CHECK_FALSE(done);
  CHECK(stream.take(STREAM_OUTPUT_STDOUT, 10U).size() == 10U);
  reader.join();
  CHECK(done);
  CHECK(stream.waiting(STREAM_OUTPUT_STDOUT) ==
        MirrorStream::MOST_WAITING - 10U + 1U);
}

TEST_CASE("MirrorStream: close drops what waits, and cancels the connection") {
  MirrorStream stream;
  uint32_t cancels = 0U;
  stream.setHooks(
      {.wake = {}, .cancel = [&cancels] { ++cancels; }, .startSending = {}});
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT, "x");

  stream.close();
  CHECK(cancels == 1U);
  CHECK(stream.state() == STREAM_STATE_ENDED);
  CHECK(stream.waiting(STREAM_OUTPUT_STDOUT) == 0U);
  CHECK(stream.drained(STREAM_OUTPUT_STDOUT));
  const std::string late = "y";
  CHECK_FALSE(
      stream.append(STREAM_OUTPUT_STDOUT, std::as_bytes(std::span(late))));
  // A later end does not change why it ended.
  stream.end(STREAM_FAULT_NO_DEVICE);
  CHECK(stream.fault() == STREAM_FAULT_NONE);
}

TEST_CASE("MirrorStream: an end keeps its fault, its message and the bytes") {
  MirrorStream stream;
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT, "last");
  stream.exited(3);
  stream.end(STREAM_FAULT_FAILED, "broken pipe");
  CHECK(stream.fault() == STREAM_FAULT_FAILED);
  CHECK(stream.message() == "broken pipe");
  CHECK(stream.exitCode() == 3);
  CHECK(stream.take(STREAM_OUTPUT_STDOUT, 10U) == "last");
}

TEST_CASE("MirrorStream: bytes to send, then the end of the input") {
  MirrorStream stream;
  uint32_t starts = 0U;
  stream.setHooks(
      {.wake = {}, .cancel = {}, .startSending = [&starts] { ++starts; }});
  CHECK_FALSE(stream.canSend());  // not open yet
  stream.opened(true);
  CHECK(stream.canSend());
  stream.send("ab");
  stream.send("cd");
  CHECK(starts == 1U);  // once, for the first bytes
  stream.closeInput();
  CHECK_FALSE(stream.canSend());

  std::string bytes;
  const auto ended = stream.takeToSend(bytes);
  REQUIRE(ended.has_value());
  CHECK(*ended);
  CHECK(bytes == "abcd");
  stream.end(STREAM_FAULT_NONE);
  CHECK_FALSE(stream.takeToSend(bytes).has_value());
}

TEST_CASE(
    "MirrorStream: a sender asked for before the hooks starts with them") {
  MirrorStream stream;
  stream.opened(true);
  stream.send("x");
  uint32_t starts = 0U;
  stream.setHooks(
      {.wake = {}, .cancel = {}, .startSending = [&starts] { ++starts; }});
  CHECK(starts == 1U);
}

TEST_CASE("MirrorStream: the mirror's side wakes the app") {
  MirrorStream stream;
  uint32_t wakes = 0U;
  stream.setHooks(
      {.wake = [&wakes] { ++wakes; }, .cancel = {}, .startSending = {}});
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT, "x");
  stream.exited(0);
  stream.end(STREAM_FAULT_NONE);
  CHECK(wakes == 4U);
}

}  // namespace iv::scrcpy
