#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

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

TEST_CASE("MirrorStream: past MOST_WAITING it is full, then has room") {
  MirrorStream stream;
  std::vector<bool> fills;
  stream.setHooks(
      {.wake = {},
       .cancel = {},
       .toSend = {},
       .fill = [&fills](const bool i_full) { fills.push_back(i_full); }});
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT,
       std::string(MirrorStream::MOST_WAITING - 1U, 'a'));
  CHECK(fills.empty());
  // The bytes past the limit are taken too: they were read already.
  give(stream, STREAM_OUTPUT_STDERR, "bc");
  give(stream, STREAM_OUTPUT_STDOUT, "d");
  CHECK(fills == std::vector<bool>{true});
  CHECK(stream.waiting(STREAM_OUTPUT_STDOUT) == MirrorStream::MOST_WAITING);

  CHECK(stream.take(STREAM_OUTPUT_STDERR, 1U) == "b");
  CHECK(fills == std::vector<bool>{true});
  CHECK(stream.takeLine(STREAM_OUTPUT_STDERR) == std::nullopt);
  CHECK(stream.take(STREAM_OUTPUT_STDOUT, 10U).size() == 10U);
  CHECK(fills == std::vector<bool>{true, false});
}

TEST_CASE("MirrorStream: close drops what waits, and cancels the connection") {
  MirrorStream stream;
  uint32_t cancels = 0U;
  stream.setHooks({.wake = {},
                   .cancel = [&cancels] { ++cancels; },
                   .toSend = {},
                   .fill = {}});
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
  uint32_t calls = 0U;
  stream.setHooks(
      {.wake = {}, .cancel = {}, .toSend = [&calls] { ++calls; }, .fill = {}});
  CHECK_FALSE(stream.canSend());  // not open yet
  stream.opened(true);
  CHECK(stream.canSend());
  stream.send("ab");
  stream.send("cd");
  CHECK(calls == 1U);  // once, until the mirror finds nothing to take
  stream.closeInput();
  CHECK_FALSE(stream.canSend());
  CHECK(calls == 1U);

  std::string bytes;
  const auto ended = stream.takeToSend(bytes);
  REQUIRE(ended.has_value());
  CHECK(*ended);
  CHECK(bytes == "abcd");
  // The end of the input is given once.
  CHECK(stream.takeToSend(bytes) == std::optional<bool>(false));
  CHECK(bytes.empty());
  stream.end(STREAM_FAULT_NONE);
  CHECK_FALSE(stream.takeToSend(bytes).has_value());
}

TEST_CASE("MirrorStream: once nothing was taken, the next send calls again") {
  MirrorStream stream;
  uint32_t calls = 0U;
  stream.setHooks(
      {.wake = {}, .cancel = {}, .toSend = [&calls] { ++calls; }, .fill = {}});
  stream.opened(true);
  stream.send("a");
  std::string bytes;
  CHECK(stream.takeToSend(bytes) == std::optional<bool>(false));
  CHECK(bytes == "a");
  stream.send("b");
  CHECK(calls == 1U);  // the mirror still takes: it looks again
  CHECK(stream.takeToSend(bytes) == std::optional<bool>(false));
  CHECK(bytes == "b");
  CHECK(stream.takeToSend(bytes) == std::optional<bool>(false));
  CHECK(bytes.empty());
  stream.send("c");
  CHECK(calls == 2U);
}

TEST_CASE("MirrorStream: bytes given before the hooks call them at once") {
  MirrorStream stream;
  stream.opened(true);
  stream.send("x");
  uint32_t calls = 0U;
  stream.setHooks(
      {.wake = {}, .cancel = {}, .toSend = [&calls] { ++calls; }, .fill = {}});
  CHECK(calls == 1U);
}

TEST_CASE("MirrorStream: the mirror's side wakes the app") {
  MirrorStream stream;
  uint32_t wakes = 0U;
  stream.setHooks(
      {.wake = [&wakes] { ++wakes; }, .cancel = {}, .toSend = {}, .fill = {}});
  stream.opened(true);
  give(stream, STREAM_OUTPUT_STDOUT, "x");
  stream.exited(0);
  stream.end(STREAM_FAULT_NONE);
  CHECK(wakes == 4U);
}

}  // namespace iv::scrcpy
