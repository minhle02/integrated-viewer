#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "iv/scrcpy/core/SpsReader.h"

namespace iv::scrcpy {
namespace {

// Writes the bits of an SPS, so that a test can make one of any shape.
// The low i_count bits of a value.
struct Field {
  uint32_t value = 0U;
  uint32_t count = 0U;
};

class BitWriter {
 public:
  void bits(const Field& i_field) {
    for (uint32_t index = i_field.count; index > 0U; --index) {
      push(((i_field.value >> (index - 1U)) & 1U) != 0U);
    }
  }

  void ue(const uint32_t i_value) {
    const uint32_t code = i_value + 1U;
    uint32_t length = 0U;
    while ((code >> (length + 1U)) != 0U) {
      ++length;
    }
    bits({0U, length});
    bits({code, length + 1U});
  }

  void se(const int32_t i_value) {
    ue(i_value > 0 ? static_cast<uint32_t>(2 * i_value - 1)
                   : static_cast<uint32_t>(-2 * i_value));
  }

  // The stop bit, and zeros to the end of the byte.
  std::vector<uint8_t> finish() {
    push(true);
    while (m_used != 0U) {
      push(false);
    }
    return m_bytes;
  }

 private:
  void push(const bool i_bit) {
    if (m_used == 0U) {
      m_bytes.push_back(0U);
    }
    if (i_bit) {
      m_bytes.back() = static_cast<uint8_t>(m_bytes.back() | (0x80U >> m_used));
    }
    m_used = (m_used + 1U) % 8U;
  }

  std::vector<uint8_t> m_bytes;
  uint32_t m_used = 0U;
};

struct Shape {
  uint32_t profile = 66U;
  uint32_t constraints = 0xC0U;
  uint32_t level = 31U;
  uint32_t widthInUnits = 50U;  // 16 pixels each
  uint32_t heightInUnits = 84U;
  bool onlyFrames = true;
  uint32_t chroma = 1U;
  bool scalingMatrix = false;
  uint32_t orderType = 0U;
  uint32_t cropLeft = 0U;
  uint32_t cropRight = 0U;
  uint32_t cropTop = 0U;
  uint32_t cropBottom = 0U;
};

// An SPS NAL unit after a start code, with emulation prevention bytes.
std::vector<std::byte> sps(const Shape& i_shape, const bool i_longStartCode) {
  BitWriter bits;
  bits.bits({i_shape.profile, 8U});
  bits.bits({i_shape.constraints, 8U});
  bits.bits({i_shape.level, 8U});
  bits.ue(0U);
  const bool high = i_shape.profile >= 100U;
  if (high) {
    bits.ue(i_shape.chroma);
    if (i_shape.chroma == 3U) {
      bits.bits({0U, 1U});
    }
    bits.ue(0U);
    bits.ue(0U);
    bits.bits({0U, 1U});
    bits.bits({i_shape.scalingMatrix ? 1U : 0U, 1U});
    if (i_shape.scalingMatrix) {
      const uint32_t lists = i_shape.chroma != 3U ? 8U : 12U;
      for (uint32_t index = 0U; index < lists; ++index) {
        if (index == 1U) {
          // A list of 16 numbers that ends early: delta -8 makes the next
          // scale 0, which ends the list.
          bits.bits({1U, 1U});
          bits.se(-8);
        } else if (index == 6U) {
          // A list of 64.
          bits.bits({1U, 1U});
          for (uint32_t number = 0U; number < 64U; ++number) {
            bits.se(1);
          }
        } else {
          bits.bits({0U, 1U});
        }
      }
    }
  }
  bits.ue(4U);  // log2 of the frame number
  bits.ue(i_shape.orderType);
  if (i_shape.orderType == 0U) {
    bits.ue(4U);
  } else if (i_shape.orderType == 1U) {
    bits.bits({0U, 1U});
    bits.se(-3);
    bits.se(5);
    bits.ue(2U);
    bits.se(1);
    bits.se(-1);
  }
  bits.ue(4U);  // reference frames
  bits.bits({0U, 1U});
  bits.ue(i_shape.widthInUnits - 1U);
  bits.ue(i_shape.heightInUnits - 1U);
  bits.bits({i_shape.onlyFrames ? 1U : 0U, 1U});
  if (!i_shape.onlyFrames) {
    bits.bits({0U, 1U});
  }
  bits.bits({1U, 1U});  // direct 8x8
  const bool crop = (i_shape.cropLeft | i_shape.cropRight | i_shape.cropTop |
                     i_shape.cropBottom) != 0U;
  bits.bits({crop ? 1U : 0U, 1U});
  if (crop) {
    bits.ue(i_shape.cropLeft);
    bits.ue(i_shape.cropRight);
    bits.ue(i_shape.cropTop);
    bits.ue(i_shape.cropBottom);
  }
  bits.bits({0U, 1U});  // no VUI

  std::vector<std::byte> out;
  if (i_longStartCode) {
    out.push_back(std::byte{0});
  }
  for (const uint8_t byte : std::vector<uint8_t>{0, 0, 1, 0x67}) {
    out.push_back(static_cast<std::byte>(byte));
  }
  uint32_t zeros = 0U;
  for (const uint8_t byte : bits.finish()) {
    if (zeros >= 2U && byte <= 3U) {
      out.push_back(std::byte{3});
      zeros = 0U;
    }
    out.push_back(static_cast<std::byte>(byte));
    zeros = byte == 0U ? zeros + 1U : 0U;
  }
  return out;
}

}  // namespace

TEST_CASE("SpsReader: reads a Baseline SPS of 800x1344") {
  const SpsInfo info = SpsReader::read(sps({}, true)).value_or(SpsInfo{});
  CHECK(info.width == 800U);
  CHECK(info.height == 1344U);
  CHECK(info.codec == "avc1.42c01f");
}

TEST_CASE("SpsReader: takes the crop off, 1080 lines from 1088") {
  Shape shape;
  shape.profile = 100U;
  shape.constraints = 0U;
  shape.level = 40U;
  shape.widthInUnits = 120U;
  shape.heightInUnits = 68U;
  shape.cropBottom = 4U;  // 4:2:0 frames: 2 lines for each unit, 8 lines
  const SpsInfo info = SpsReader::read(sps(shape, false)).value_or(SpsInfo{});
  CHECK(info.width == 1920U);
  CHECK(info.height == 1080U);
  CHECK(info.codec == "avc1.640028");
}

TEST_CASE("SpsReader: takes the crop of each side off") {
  Shape shape;
  shape.cropLeft = 2U;
  shape.cropRight = 3U;
  shape.cropTop = 1U;
  shape.cropBottom = 1U;
  const SpsInfo info = SpsReader::read(sps(shape, true)).value_or(SpsInfo{});
  CHECK(info.width == 800U - 2U * 5U);
  CHECK(info.height == 1344U - 2U * 2U);
}

TEST_CASE("SpsReader: a High profile with scaling lists") {
  Shape shape;
  shape.profile = 100U;
  shape.scalingMatrix = true;
  const SpsInfo info = SpsReader::read(sps(shape, true)).value_or(SpsInfo{});
  CHECK(info.width == 800U);
  CHECK(info.height == 1344U);
}

TEST_CASE("SpsReader: High 4:4:4 counts the crop in single pixels") {
  Shape shape;
  shape.profile = 244U;
  shape.chroma = 3U;
  shape.cropRight = 4U;
  const SpsInfo info = SpsReader::read(sps(shape, true)).value_or(SpsInfo{});
  CHECK(info.width == 796U);
}

TEST_CASE("SpsReader: a picture of fields has twice the height of its units") {
  Shape shape;
  shape.onlyFrames = false;
  shape.heightInUnits = 34U;
  shape.cropBottom = 2U;  // 4 lines for each unit, in fields
  const SpsInfo info = SpsReader::read(sps(shape, true)).value_or(SpsInfo{});
  CHECK(info.height == 34U * 32U - 8U);
}

TEST_CASE("SpsReader: the order type 1 has a list to skip") {
  Shape shape;
  shape.orderType = 1U;
  const SpsInfo info = SpsReader::read(sps(shape, true)).value_or(SpsInfo{});
  CHECK(info.width == 800U);
}

TEST_CASE("SpsReader: reads the SPS of a real encoder, 1920x1080 High 4.0") {
  // The SPS of an x264 stream, from the byte stream of the H.264 samples that
  // players use: 67 64 00 28 ...
  const std::vector<uint8_t> real = {
      0,    0,    0,    1,    0x67, 0x64, 0x00, 0x28, 0xAC, 0xD9, 0x40,
      0x78, 0x02, 0x27, 0xE5, 0xC0, 0x44, 0x00, 0x00, 0x03, 0x00, 0x04,
      0x00, 0x00, 0x03, 0x00, 0xF0, 0x3C, 0x60, 0xC6, 0x58};
  std::vector<std::byte> bytes;
  bytes.reserve(std::size(real));
  for (const uint8_t byte : real) {
    bytes.push_back(static_cast<std::byte>(byte));
  }
  const SpsInfo info = SpsReader::read(bytes).value_or(SpsInfo{});
  CHECK(info.width == 1920U);
  CHECK(info.height == 1080U);
  CHECK(info.codec == "avc1.640028");
}

TEST_CASE("SpsReader: finds the SPS after another unit, and before the PPS") {
  auto bytes = std::vector<std::byte>{std::byte{0}, std::byte{0}, std::byte{1},
                                      std::byte{0x09}, std::byte{0xF0}};
  const auto unit = sps({}, true);
  bytes.insert(bytes.end(), unit.begin(), unit.end());
  for (const uint8_t byte :
       std::vector<uint8_t>{0, 0, 0, 1, 0x68, 0xCE, 0x3C, 0x80}) {
    bytes.push_back(static_cast<std::byte>(byte));
  }
  const SpsInfo info = SpsReader::read(bytes).value_or(SpsInfo{});
  CHECK(info.width == 800U);
}

TEST_CASE("SpsReader: nothing from bytes that have no SPS, or that end early") {
  CHECK_FALSE(SpsReader::read({}).has_value());
  const std::vector<std::byte> pps = {std::byte{0}, std::byte{0}, std::byte{1},
                                      std::byte{0x68}, std::byte{0xCE}};
  CHECK_FALSE(SpsReader::read(pps).has_value());
  auto cut = sps({}, true);
  cut.resize(9U);
  CHECK_FALSE(SpsReader::read(cut).has_value());
}

}  // namespace iv::scrcpy
