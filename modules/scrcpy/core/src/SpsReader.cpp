#include "iv/scrcpy/core/SpsReader.h"

#include <format>
#include <vector>

namespace iv::scrcpy {
namespace {

constexpr uint8_t NAL_TYPE_MASK = 0x1FU;
constexpr uint8_t NAL_TYPE_SPS = 7U;
// The most that a field may count: far above any real video.
constexpr uint32_t LARGEST_COUNT = 1U << 16U;

// Reads bits, and the numbers of H.264 that are not a whole number of bytes.
// Past the end it gives zeros, and says so.
class BitReader {
 public:
  explicit BitReader(const std::span<const uint8_t> i_bytes)
      : m_bytes(i_bytes) {}

  uint32_t bit() {
    if (m_at >= m_bytes.size() * 8U) {
      m_overrun = true;
      return 0U;
    }
    const uint32_t value =
        (static_cast<uint32_t>(m_bytes[m_at / 8U]) >> (7U - m_at % 8U)) & 1U;
    ++m_at;
    return value;
  }

  uint32_t bits(const uint32_t i_count) {
    uint32_t value = 0U;
    for (uint32_t index = 0U; index < i_count; ++index) {
      value = (value << 1U) | bit();
    }
    return value;
  }

  // Exp-Golomb, unsigned: ue(v).
  uint32_t ue() {
    uint32_t zeros = 0U;
    while (bit() == 0U && !m_overrun) {
      ++zeros;
      if (zeros > 31U) {
        m_overrun = true;
        return 0U;
      }
    }
    if (m_overrun) {
      return 0U;
    }
    return (uint32_t{1} << zeros) - 1U + bits(zeros);
  }

  // Exp-Golomb, signed: se(v).
  int32_t se() {
    const uint32_t code = ue();
    const auto magnitude = static_cast<int32_t>((code + 1U) / 2U);
    return (code % 2U) == 1U ? magnitude : -magnitude;
  }

  bool overrun() const { return m_overrun; }

 private:
  std::span<const uint8_t> m_bytes;
  size_t m_at = 0U;  // in bits
  bool m_overrun = false;
};

// The payload of the first SPS, with the emulation prevention bytes taken out:
// 0x03 after two zeros is not data. Without the NAL header byte.
std::optional<std::vector<uint8_t>> findSps(
    const std::span<const std::byte> i_config) {
  const size_t size = i_config.size();
  const auto at = [&](const size_t i_index) {
    return static_cast<uint8_t>(i_config[i_index]);
  };
  for (size_t index = 0U; index + 3U < size; ++index) {
    if (at(index) != 0U || at(index + 1U) != 0U || at(index + 2U) != 1U) {
      continue;
    }
    const size_t start = index + 3U;
    if ((at(start) & NAL_TYPE_MASK) != NAL_TYPE_SPS) {
      continue;
    }
    std::vector<uint8_t> payload;
    uint32_t zeros = 0U;
    for (size_t next = start + 1U; next < size; ++next) {
      const uint8_t byte = at(next);
      // The next start code ends this unit.
      if (zeros >= 2U && byte <= 1U) {
        break;
      }
      if (zeros >= 2U && byte == 3U) {
        zeros = 0U;
        continue;
      }
      payload.push_back(byte);
      zeros = byte == 0U ? zeros + 1U : 0U;
    }
    // A unit that ends in zeros had them as the start code's.
    while (!payload.empty() && payload.back() == 0U) {
      payload.pop_back();
    }
    return payload;
  }
  return std::nullopt;
}

// A list of scaling factors, which are read and left out.
void skipScalingList(BitReader& o_bits, const uint32_t i_size) {
  int32_t last = 8;
  int32_t next = 8;
  for (uint32_t index = 0U; index < i_size; ++index) {
    if (next != 0) {
      next = (last + o_bits.se() + 256) % 256;
    }
    last = next == 0 ? last : next;
  }
}

bool hasChromaFields(const uint32_t i_profile) {
  switch (i_profile) {
    case 100U:
    case 110U:
    case 122U:
    case 244U:
    case 44U:
    case 83U:
    case 86U:
    case 118U:
    case 128U:
    case 138U:
    case 139U:
    case 134U:
    case 135U:
      return true;
    default:
      return false;
  }
}

}  // namespace

std::optional<SpsInfo> SpsReader::read(
    const std::span<const std::byte> i_config) {
  const auto payload = findSps(i_config);
  if (!payload || payload->size() < 4U) {
    return std::nullopt;
  }
  BitReader bits(*payload);
  const uint32_t profile = bits.bits(8U);
  const uint32_t constraints = bits.bits(8U);
  const uint32_t level = bits.bits(8U);
  bits.ue();  // the id of this SPS

  uint32_t chroma = 1U;  // 4:2:0, unless the profile says otherwise
  bool separatePlanes = false;
  if (hasChromaFields(profile)) {
    chroma = bits.ue();
    if (chroma == 3U) {
      separatePlanes = bits.bit() == 1U;
    }
    bits.ue();   // bit depth of luma
    bits.ue();   // bit depth of chroma
    bits.bit();  // lossless
    if (bits.bit() == 1U) {
      const uint32_t lists = chroma != 3U ? 8U : 12U;
      for (uint32_t index = 0U; index < lists; ++index) {
        if (bits.bit() == 1U) {
          skipScalingList(bits, index < 6U ? 16U : 64U);
        }
      }
    }
  }
  bits.ue();  // log2 of the largest frame number
  const uint32_t orderType = bits.ue();
  if (orderType == 0U) {
    bits.ue();
  } else if (orderType == 1U) {
    bits.bit();
    bits.se();
    bits.se();
    const uint32_t cycle = bits.ue();
    if (cycle > LARGEST_COUNT) {
      return std::nullopt;
    }
    for (uint32_t index = 0U; index < cycle; ++index) {
      bits.se();
    }
  }
  bits.ue();   // reference frames
  bits.bit();  // gaps in frame numbers
  const uint32_t widthInUnits = bits.ue() + 1U;
  const uint32_t heightInUnits = bits.ue() + 1U;
  const bool onlyFrames = bits.bit() == 1U;
  if (!onlyFrames) {
    bits.bit();  // adaptive frames and fields
  }
  bits.bit();  // direct 8x8
  uint32_t left = 0U;
  uint32_t right = 0U;
  uint32_t top = 0U;
  uint32_t bottom = 0U;
  if (bits.bit() == 1U) {
    left = bits.ue();
    right = bits.ue();
    top = bits.ue();
    bottom = bits.ue();
  }
  if (bits.overrun() || widthInUnits > LARGEST_COUNT ||
      heightInUnits > LARGEST_COUNT) {
    return std::nullopt;
  }

  // The crop is in units of what the chroma samples cover.
  const uint32_t array = separatePlanes ? 0U : chroma;
  const uint32_t unitX = array == 1U || array == 2U ? 2U : 1U;
  const uint32_t unitY = (array == 1U ? 2U : 1U) * (onlyFrames ? 1U : 2U);
  const uint32_t fullWidth = widthInUnits * 16U;
  const uint32_t fullHeight = heightInUnits * 16U * (onlyFrames ? 1U : 2U);
  const uint32_t cropX = unitX * (left + right);
  const uint32_t cropY = unitY * (top + bottom);
  if (cropX >= fullWidth || cropY >= fullHeight) {
    return std::nullopt;
  }
  return SpsInfo{
      fullWidth - cropX, fullHeight - cropY,
      std::format("avc1.{:02x}{:02x}{:02x}", profile, constraints, level)};
}

}  // namespace iv::scrcpy
