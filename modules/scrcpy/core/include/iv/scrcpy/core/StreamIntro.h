#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace iv::scrcpy {

// The start of the video channel: 1 dummy byte that shows the connection works,
// 64 bytes of the device's name, then the codec and the size of the first
// pictures, as 3 numbers of 32 bits.
class StreamIntro {
 public:
  // The codec id of H.264: "h264".
  static constexpr uint32_t CODEC_H264 = 0x68323634U;

  // Takes what arrived. Returns how many of its bytes were the intro: the rest
  // is packets.
  size_t feed(const std::span<const std::byte> i_bytes);

  bool isDone() const;

  // Valid once isDone().
  const std::string& deviceName() const;
  uint32_t codecId() const;
  uint32_t width() const;
  uint32_t height() const;

 private:
  static constexpr size_t NAME_SIZE = 64U;
  static constexpr size_t SIZE = 1U + NAME_SIZE + 12U;

  std::array<std::byte, SIZE> m_bytes = {};
  size_t m_have = 0U;
  std::string m_name;
};

}  // namespace iv::scrcpy
