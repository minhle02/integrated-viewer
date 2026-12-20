#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "iv/scrcpy/core/StreamIntro.h"

namespace iv::scrcpy {
namespace {

std::vector<std::byte> intro() {
  std::vector<std::byte> bytes;
  bytes.push_back(std::byte{0});  // the dummy byte
  const std::string name = "SM-X133";
  for (size_t index = 0U; index < 64U; ++index) {
    bytes.push_back(index < name.size() ? static_cast<std::byte>(name[index])
                                        : std::byte{0});
  }
  for (const uint32_t number : {StreamIntro::CODEC_H264, 800U, 1340U}) {
    for (const uint32_t shift : {24U, 16U, 8U, 0U}) {
      bytes.push_back(static_cast<std::byte>((number >> shift) & 0xFFU));
    }
  }
  return bytes;
}

}  // namespace

TEST_CASE("StreamIntro: reads the name, the codec and the size") {
  const auto bytes = intro();
  StreamIntro stream;
  CHECK(stream.feed(bytes) == bytes.size());
  REQUIRE(stream.isDone());
  CHECK(stream.deviceName() == "SM-X133");
  CHECK(stream.codecId() == StreamIntro::CODEC_H264);
  CHECK(stream.width() == 800U);
  CHECK(stream.height() == 1340U);
}

TEST_CASE("StreamIntro: is the same when it arrives cut at any place") {
  const auto bytes = intro();
  for (size_t cut = 0U; cut <= bytes.size(); ++cut) {
    StreamIntro stream;
    const std::span<const std::byte> all(bytes);
    size_t used = stream.feed(all.first(cut));
    CHECK(used == cut);
    used += stream.feed(all.subspan(cut));
    CHECK(used == bytes.size());
    REQUIRE(stream.isDone());
    CHECK(stream.deviceName() == "SM-X133");
    CHECK(stream.height() == 1340U);
  }
}

TEST_CASE("StreamIntro: leaves what comes after it") {
  auto bytes = intro();
  const size_t size = bytes.size();
  bytes.push_back(std::byte{9});
  bytes.push_back(std::byte{9});
  StreamIntro stream;
  CHECK(stream.feed(bytes) == size);
  CHECK(stream.isDone());
}

TEST_CASE("StreamIntro: is not done before the last byte") {
  const auto bytes = intro();
  StreamIntro stream;
  stream.feed(std::span(bytes).first(bytes.size() - 1U));
  CHECK_FALSE(stream.isDone());
}

}  // namespace iv::scrcpy
