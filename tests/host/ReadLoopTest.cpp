#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <future>
#include <mutex>
#include <optional>
#include <vector>

#include "FakePipes.h"
#include "iv/host/ReadLoop.h"

namespace iv::host {
namespace {

// What a loop reported, in order: a frame, or the end.
struct Report {
  std::vector<Frame> frames;
  std::optional<base::Error> why;
  bool ended = false;
  bool frameAfterEnd = false;
};

// Runs a loop over the pipe to its end.
Report run(ports::PipeIn& i_in, const uint32_t i_maxPayload = MAX_FRAME_BYTES) {
  Report report;
  std::promise<void> done;
  {
    const ReadLoop loop(
        i_in,
        [&](Frame i_frame) {
          if (report.ended) {
            report.frameAfterEnd = true;
          }
          report.frames.push_back(std::move(i_frame));
        },
        [&](const std::optional<base::Error>& i_why) {
          report.why = i_why;
          report.ended = true;
          done.set_value();
        },
        i_maxPayload);
    done.get_future().wait();
  }  // the loop is joined
  return report;
}

}  // namespace

TEST_CASE("ReadLoop: frames come out of any cut, and the end is told",
          "[host][frame]") {
  std::vector<std::byte> stream;
  std::vector<std::vector<std::byte>> payloads;
  for (uint32_t number = 0U; number < 20U; ++number) {
    std::vector<std::byte> payload((number * 1237U) % 3000U,
                                   static_cast<std::byte>(number));
    const auto one = frameBytes(static_cast<uint8_t>(number % 3U), payload);
    stream.insert(stream.end(), one.begin(), one.end());
    payloads.push_back(std::move(payload));
  }
  std::vector<std::vector<std::byte>> chunks;
  for (size_t at = 0U; at < stream.size();) {
    const size_t size =
        std::min<size_t>(1U + (at * 7919U) % 300U, stream.size() - at);
    const auto piece = std::span(stream).subspan(at, size);
    chunks.emplace_back(piece.begin(), piece.end());
    at += size;
  }

  ScriptedPipeIn in(std::move(chunks));
  const Report report = run(in);
  CHECK_FALSE(report.why.has_value());
  REQUIRE(report.frames.size() == payloads.size());
  for (size_t index = 0U; index < payloads.size(); ++index) {
    CHECK(report.frames[index].kind == index % 3U);
    CHECK(report.frames[index].payload == payloads[index]);
  }
}

TEST_CASE("ReadLoop: a pipe that is closed at once ends with no frame",
          "[host][frame]") {
  ScriptedPipeIn in({});
  const Report report = run(in);
  CHECK(report.ended);
  CHECK_FALSE(report.why.has_value());
  CHECK(report.frames.empty());
}

TEST_CASE(
    "ReadLoop: a wrong length ends it with an error, after the frames "
    "before it",
    "[host][frame]") {
  auto bytes = frameBytes(1U, bytesOf("good"));
  const auto bad = frameBytes(1U, std::vector<std::byte>(20U));
  // The frame, and a header and more of a frame above the limit, in one read.
  bytes.insert(bytes.end(), bad.begin(), bad.end());
  ScriptedPipeIn in({bytes});
  const Report report = run(in, 10U);
  REQUIRE(report.why.has_value());
  CHECK(report.why.value_or(base::Error{}).code ==
        base::ERROR_CODE_INVALID_ARGUMENT);
  REQUIRE(report.frames.size() == 1U);
  CHECK(report.frames[0].payload == bytesOf("good"));
  CHECK_FALSE(report.frameAfterEnd);
}

TEST_CASE("ReadLoop: a read that fails ends it with the error",
          "[host][frame]") {
  ScriptedPipeIn in({frameBytes(0U, bytesOf("one"))},
                    base::Error{base::ERROR_CODE_IO, "cut"});
  const Report report = run(in);
  REQUIRE(report.why.has_value());
  CHECK(report.why.value_or(base::Error{}).message == "cut");
  CHECK(report.frames.size() == 1U);
}

TEST_CASE("ReadLoop: destroying it ends a read that waits", "[host][frame]") {
  QueuePipeIn in;
  Report report;
  {
    const ReadLoop loop(
        in, [&](Frame i_frame) { report.frames.push_back(std::move(i_frame)); },
        [&](const std::optional<base::Error>& i_why) {
          report.why = i_why;
          report.ended = true;
        });
    in.push(frameBytes(0U, bytesOf("one")));
    // Nothing more comes, and nobody closes: the loop's end has to wake it.
  }
  CHECK(report.ended);
  CHECK_FALSE(report.why.has_value());
}

TEST_CASE("ReadLoop: a pipe that closes in a frame ends with an error",
          "[host][frame]") {
  SECTION("in the payload") {
    auto bytes = frameBytes(0U, bytesOf("whole"));
    bytes.pop_back();
    ScriptedPipeIn in({bytes});
    const Report report = run(in);
    CHECK(report.why.has_value());
    CHECK(report.frames.empty());
  }
  SECTION("in the header") {
    ScriptedPipeIn in({{std::byte{1}, std::byte{0}}});
    CHECK(run(in).why.has_value());
  }
}

}  // namespace iv::host
