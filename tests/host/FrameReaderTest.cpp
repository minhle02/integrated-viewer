#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "FakePipes.h"
#include "iv/host/FrameReader.h"

namespace iv::host {
namespace {

std::vector<std::byte> payloadOf(const size_t i_size) {
  std::vector<std::byte> payload;
  payload.reserve(i_size);
  for (size_t index = 0U; index < i_size; ++index) {
    payload.push_back(static_cast<std::byte>((index + i_size) & 0xFFU));
  }
  return payload;
}

// Three frames: empty, short and longer than the header, of kinds that include
// one nobody knows.
struct Stream {
  std::vector<Frame> frames{
      {FRAME_KIND_ENGINE_MESSAGE, {}},
      {FRAME_KIND_VIRTUAL_FILE_MESSAGE, payloadOf(5U)},
      {200U, payloadOf(1000U)},
  };
  std::vector<std::byte> bytes;

  Stream() {
    for (const Frame& frame : frames) {
      const auto one = frameBytes(frame.kind, frame.payload);
      bytes.insert(bytes.end(), one.begin(), one.end());
    }
  }
};

std::vector<Frame> drained(FrameReader& o_reader) {
  std::vector<Frame> frames;
  while (auto frame = o_reader.next()) {
    frames.push_back(std::move(*frame));
  }
  return frames;
}

void requireSame(const std::vector<Frame>& i_got,
                 const std::vector<Frame>& i_expected) {
  REQUIRE(i_got.size() == i_expected.size());
  for (size_t index = 0U; index < i_got.size(); ++index) {
    CHECK(i_got[index].kind == i_expected[index].kind);
    CHECK(i_got[index].payload == i_expected[index].payload);
  }
}

}  // namespace

TEST_CASE("FrameReader: all the bytes at once", "[host][frame]") {
  const Stream stream;
  FrameReader reader;
  REQUIRE(reader.feed(stream.bytes).has_value());
  requireSame(drained(reader), stream.frames);
  CHECK_FALSE(reader.next().has_value());
}

TEST_CASE("FrameReader: the bytes cut in two at every point", "[host][frame]") {
  const Stream stream;
  for (size_t cut = 0U; cut <= stream.bytes.size(); ++cut) {
    FrameReader reader;
    const std::span<const std::byte> all(stream.bytes);
    REQUIRE(reader.feed(all.first(cut)).has_value());
    REQUIRE(reader.feed(all.subspan(cut)).has_value());
    requireSame(drained(reader), stream.frames);
  }
}

TEST_CASE("FrameReader: one byte at a time", "[host][frame]") {
  const Stream stream;
  FrameReader reader;
  std::vector<Frame> got;
  for (const std::byte byte : stream.bytes) {
    REQUIRE(reader.feed(std::span(&byte, 1U)).has_value());
    for (Frame& frame : drained(reader)) {
      got.push_back(std::move(frame));
    }
  }
  requireSame(got, stream.frames);
}

TEST_CASE("FrameReader: a frame is not given before it is whole",
          "[host][frame]") {
  FrameReader reader;
  const auto bytes = frameBytes(1U, payloadOf(10U));
  REQUIRE(reader.feed(std::span(bytes).first(bytes.size() - 1U)).has_value());
  CHECK_FALSE(reader.next().has_value());
  REQUIRE(reader.feed(std::span(bytes).last(1U)).has_value());
  CHECK(reader.next().has_value());
}

TEST_CASE("FrameReader: a length at the limit passes, and above it ends",
          "[host][frame]") {
  FrameReader reader(10U);
  REQUIRE(reader.feed(frameBytes(0U, payloadOf(10U))).has_value());
  CHECK(reader.next().has_value());

  const auto tooLarge = reader.feed(frameBytes(0U, payloadOf(11U)));
  REQUIRE_FALSE(tooLarge.has_value());
  CHECK(tooLarge.error().code == base::ERROR_CODE_INVALID_ARGUMENT);

  // The error stays, and nothing more is taken.
  const auto again = reader.feed(frameBytes(0U, payloadOf(1U)));
  REQUIRE_FALSE(again.has_value());
  CHECK(again.error().message == tooLarge.error().message);
  CHECK_FALSE(reader.next().has_value());
}

TEST_CASE("FrameReader: the frames before a wrong length are still given",
          "[host][frame]") {
  FrameReader reader(10U);
  auto bytes = frameBytes(3U, payloadOf(4U));
  const auto wrong = frameBytes(0U, payloadOf(11U));
  bytes.insert(bytes.end(), wrong.begin(), wrong.begin() + 5);
  REQUIRE_FALSE(reader.feed(bytes).has_value());
  const auto next = reader.next();
  REQUIRE(next.has_value());
  const Frame frame = next.value_or(Frame{});
  CHECK(frame.kind == 3U);
  CHECK(frame.payload == payloadOf(4U));
}

TEST_CASE("FrameReader: a length that is garbage takes no memory",
          "[host][frame]") {
  // A header alone, of the most the default allows: the payload is not asked
  // for before it comes.
  FrameReader reader;
  const std::vector<std::byte> header{std::byte{0xFF}, std::byte{0xFF},
                                      std::byte{0xFF}, std::byte{0x0F},
                                      std::byte{0}};
  REQUIRE(reader.feed(header).has_value());
  CHECK_FALSE(reader.next().has_value());

  FrameReader other;
  const std::vector<std::byte> past{std::byte{0xFF}, std::byte{0xFF},
                                    std::byte{0xFF}, std::byte{0xFF},
                                    std::byte{0}};
  CHECK_FALSE(other.feed(past).has_value());
}

}  // namespace iv::host
