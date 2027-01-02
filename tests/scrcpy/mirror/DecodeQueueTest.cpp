// The queue of packets in front of the decoder.
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <expected>

#include "iv/scrcpy/mirror/DecodeQueue.h"

namespace iv::scrcpy {
namespace {

class NoDecoder final : public ports::VideoSink {
 public:
  std::expected<void, base::Error> push(
      ports::VideoPacket /*i_packet*/) override {
    return {};
  }
  void reset() override {}
};

ports::VideoPacket packet(const uint64_t i_pts, const bool i_isKeyFrame) {
  ports::VideoPacket out;
  out.pts = i_pts;
  out.isKeyFrame = i_isKeyFrame;
  return out;
}

// Packets 0 to i_count, with a key frame at i_key.
void fill(DecodeQueue& o_queue, const uint64_t i_count, const uint64_t i_key) {
  for (uint64_t each = 0U; each < i_count; ++each) {
    o_queue.push(packet(each, each == i_key));
  }
}

TEST_CASE("DecodeQueue: one task at a time has the packets, in order") {
  NoDecoder decoder;
  DecodeQueue queue(&decoder);
  CHECK_FALSE(queue.lease().has_value());
  queue.begin(4U);
  fill(queue, 2U, 0U);
  const auto work = queue.lease();
  REQUIRE(work.has_value());
  if (work) {
    CHECK(work->run == 4U);
    REQUIRE(work->packets.size() == 2U);
    CHECK(work->packets[1].pts == 1U);
  }
  queue.push(packet(2U, false));
  CHECK_FALSE(queue.lease().has_value());  // the decoder is away
  queue.returned();
  CHECK(queue.lease().has_value());
}

TEST_CASE("DecodeQueue: too many packets go, up to the last key frame") {
  NoDecoder decoder;
  DecodeQueue queue(&decoder);
  queue.begin(1U);
  fill(queue, DecodeQueue::MOST_WAITING, 20U);
  CHECK(queue.trim());
  queue.push(packet(30U, false));
  CHECK(queue.trim());
  const auto work = queue.lease();
  REQUIRE(work.has_value());
  if (work) {
    REQUIRE(work->packets.size() == 11U);
    CHECK(work->packets.front().pts == 20U);
  }
}

TEST_CASE("DecodeQueue: with no later key frame, it asks for a new video") {
  NoDecoder decoder;
  DecodeQueue queue(&decoder);
  queue.begin(1U);
  fill(queue, DecodeQueue::MOST_WAITING + 1U, 0U);
  CHECK_FALSE(queue.trim());
  queue.push(packet(40U, false));
  CHECK_FALSE(queue.lease().has_value());
  queue.push(packet(41U, true));
  queue.push(packet(42U, false));
  const auto work = queue.lease();
  REQUIRE(work.has_value());
  if (work) {
    CHECK(work->packets.size() == 2U);
  }
}

TEST_CASE("DecodeQueue: the decoder starts again after the end of a video") {
  NoDecoder decoder;
  DecodeQueue queue(&decoder);
  queue.begin(1U);
  fill(queue, 2U, 0U);
  queue.end();
  CHECK_FALSE(queue.isNow(1U));
  queue.begin(2U);
  queue.push(packet(0U, true));
  const auto reset = queue.lease();
  REQUIRE(reset.has_value());
  if (reset) {
    CHECK(reset->reset);
    CHECK(reset->packets.empty());
  }
  queue.returned();
  const auto next = queue.lease();
  REQUIRE(next.has_value());
  if (next) {
    CHECK(next->run == 2U);
    CHECK_FALSE(next->reset);
  }
}

}  // namespace
}  // namespace iv::scrcpy
