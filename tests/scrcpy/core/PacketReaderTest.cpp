#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

#include "iv/scrcpy/core/ConfigJoiner.h"
#include "iv/scrcpy/core/PacketReader.h"

namespace iv::scrcpy {
namespace {

// A packet as the server writes it.
std::vector<std::byte> wire(const uint64_t i_flags, const uint64_t i_pts,
                            const std::vector<uint8_t>& i_payload) {
  std::vector<std::byte> bytes;
  const uint64_t first = i_flags | i_pts;
  for (const uint32_t shift : {56U, 48U, 40U, 32U, 24U, 16U, 8U, 0U}) {
    bytes.push_back(static_cast<std::byte>((first >> shift) & 0xFFU));
  }
  const auto size = static_cast<uint32_t>(i_payload.size());
  for (const uint32_t shift : {24U, 16U, 8U, 0U}) {
    bytes.push_back(static_cast<std::byte>((size >> shift) & 0xFFU));
  }
  for (const uint8_t byte : i_payload) {
    bytes.push_back(static_cast<std::byte>(byte));
  }
  return bytes;
}

constexpr uint64_t CONFIG = uint64_t{1} << 62U;
constexpr uint64_t KEY = uint64_t{1} << 61U;

// A session packet: bit 63, byte 3 as given, the width and the height.
std::vector<std::byte> session(const uint32_t i_width, const uint32_t i_height,
                               const uint8_t i_byte3 = 0U) {
  std::vector<std::byte> bytes(12U, std::byte{0});
  bytes[0] = std::byte{0x80};
  bytes[3] = static_cast<std::byte>(i_byte3);
  for (size_t index = 0U; index < 4U; ++index) {
    const uint32_t shift = 24U - 8U * static_cast<uint32_t>(index);
    bytes[4U + index] = static_cast<std::byte>((i_width >> shift) & 0xFFU);
    bytes[8U + index] = static_cast<std::byte>((i_height >> shift) & 0xFFU);
  }
  return bytes;
}

std::vector<std::byte> concat(std::vector<std::byte> i_first,
                              const std::vector<std::byte>& i_second) {
  i_first.insert(i_first.end(), i_second.begin(), i_second.end());
  return i_first;
}

}  // namespace

// The packets among the units, which the test says are all packets.
std::vector<Packet> packetsOf(const std::vector<Unit>& i_units) {
  std::vector<Packet> out;
  for (const Unit& unit : i_units) {
    const auto* const packet = std::get_if<Packet>(&unit);
    REQUIRE(packet != nullptr);
    out.push_back(*packet);
  }
  return out;
}

TEST_CASE("PacketReader: reads a config packet, a key frame and a frame") {
  const auto bytes =
      concat(concat(wire(CONFIG, 0U, {1, 2}), wire(KEY, 1000U, {3, 4, 5})),
             wire(0U, 2000U, {6}));
  PacketReader reader;
  const auto units = reader.feed(bytes);
  REQUIRE(units.has_value());
  REQUIRE(units->size() == 3U);
  const auto packets = packetsOf(*units);
  CHECK(packets[0].isConfig);
  CHECK_FALSE(packets[0].isKeyFrame);
  CHECK(packets[0].bytes.size() == 2U);
  CHECK_FALSE(packets[1].isConfig);
  CHECK(packets[1].isKeyFrame);
  CHECK(packets[1].pts == 1000U);
  CHECK(packets[2].pts == 2000U);
  CHECK(packets[2].bytes.size() == 1U);
}

TEST_CASE("PacketReader: a packet with the flags and a large PTS") {
  // The PTS is the 61 bits under the flags.
  const uint64_t pts = (uint64_t{1} << 61U) - 1U;
  PacketReader reader;
  const auto units = reader.feed(wire(CONFIG | KEY, pts, {1}));
  REQUIRE(units.has_value());
  const auto packets = packetsOf(*units);
  REQUIRE(packets.size() == 1U);
  CHECK(packets[0].isConfig);
  CHECK(packets[0].isKeyFrame);
  CHECK(packets[0].pts == pts);
}

TEST_CASE("PacketReader: reads a session packet, which has no payload") {
  const auto bytes = concat(session(800U, 1340U), wire(KEY, 5U, {1}));
  PacketReader reader;
  const auto units = reader.feed(bytes);
  REQUIRE(units.has_value());
  REQUIRE(units->size() == 2U);
  const auto* const first = std::get_if<Session>(&(*units)[0]);
  REQUIRE(first != nullptr);
  CHECK(*first == Session{800U, 1340U});
  CHECK(std::holds_alternative<Packet>((*units)[1]));
}

TEST_CASE("PacketReader: the bit of a resized client does not matter") {
  for (const uint8_t byte3 : {uint8_t{0}, uint8_t{1}}) {
    PacketReader reader;
    const auto units = reader.feed(session(1920U, 1080U, byte3));
    REQUIRE(units.has_value());
    REQUIRE(units->size() == 1U);
    CHECK(std::get<Session>((*units)[0]) == Session{1920U, 1080U});
  }
}

TEST_CASE("PacketReader: a unit cut at any place comes whole once") {
  const auto bytes = concat(concat(session(10U, 20U), wire(KEY, 7U, {1, 2, 3})),
                            wire(0U, 8U, {9, 9}));
  for (size_t cut = 0U; cut <= bytes.size(); ++cut) {
    PacketReader reader;
    const std::span<const std::byte> all(bytes);
    auto first = reader.feed(all.first(cut));
    auto second = reader.feed(all.subspan(cut));
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    REQUIRE(first->size() + second->size() == 3U);
    std::vector<Unit> both = std::move(*first);
    both.insert(both.end(), second->begin(), second->end());
    CHECK(std::get<Session>(both[0]) == Session{10U, 20U});
    CHECK(std::get<Packet>(both[1]).pts == 7U);
    CHECK(std::get<Packet>(both[1]).bytes.size() == 3U);
    CHECK(std::get<Packet>(both[2]).pts == 8U);
  }
}

TEST_CASE("PacketReader: a byte at a time gives the same units") {
  const auto bytes = concat(session(1U, 2U), wire(KEY, 1U, {1, 2, 3}));
  PacketReader reader;
  size_t count = 0U;
  for (const std::byte byte : bytes) {
    const auto units = reader.feed(std::span(&byte, 1U));
    REQUIRE(units.has_value());
    count += units->size();
  }
  CHECK(count == 2U);
}

TEST_CASE("PacketReader: a packet of no bytes is an error") {
  PacketReader reader;
  CHECK_FALSE(reader.feed(wire(0U, 1U, {})).has_value());
}

TEST_CASE("PacketReader: a size that cannot be true is an error") {
  std::vector<std::byte> bytes(12U, std::byte{0});
  bytes[8] = std::byte{0xFF};
  PacketReader reader;
  CHECK_FALSE(reader.feed(bytes).has_value());
}

TEST_CASE("ConfigJoiner: puts the config packet in front of the next packet") {
  ConfigJoiner joiner;
  Packet config;
  config.isConfig = true;
  config.bytes = {std::byte{1}, std::byte{2}};
  CHECK_FALSE(joiner.join(config).has_value());

  Packet key;
  key.isKeyFrame = true;
  key.bytes = {std::byte{3}};
  const Packet joined = joiner.join(key).value_or(Packet{});
  CHECK(joined.bytes ==
        std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{3}});
  CHECK(joined.isKeyFrame);

  // Only once.
  Packet next;
  next.bytes = {std::byte{4}};
  CHECK(joiner.join(next).value_or(Packet{}).bytes ==
        std::vector<std::byte>{std::byte{4}});
}

TEST_CASE("ConfigJoiner: a newer config packet replaces an older one") {
  ConfigJoiner joiner;
  Packet config;
  config.isConfig = true;
  config.bytes = {std::byte{1}};
  joiner.join(config);
  config.bytes = {std::byte{2}};
  joiner.join(config);
  Packet frame;
  frame.bytes = {std::byte{3}};
  CHECK(joiner.join(frame).value_or(Packet{}).bytes ==
        std::vector<std::byte>{std::byte{2}, std::byte{3}});
}

}  // namespace iv::scrcpy
