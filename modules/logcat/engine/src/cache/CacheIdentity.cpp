#include "CacheIdentity.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <vector>

namespace iv::logcat {
namespace {

constexpr uint64_t EDGE_BYTES = 1000U;

// FNV-1a, 64 bits.
class Hash {
 public:
  void add(const std::span<const std::byte> i_bytes) {
    for (const std::byte byte : i_bytes) {
      m_value ^= static_cast<uint8_t>(byte);
      m_value *= 1'099'511'628'211ULL;
    }
  }
  void add(const uint64_t i_value) {
    std::array<std::byte, 8> bytes{};
    for (size_t index = 0U; index < bytes.size(); ++index) {
      bytes.at(index) =
          static_cast<std::byte>((i_value >> (8U * index)) & 0xFFU);
    }
    add(bytes);
  }
  uint64_t value() const { return m_value; }

 private:
  uint64_t m_value = 14'695'981'039'346'656'037ULL;
};

std::expected<void, base::Error> readAt(ports::ByteSource& i_source,
                                        const uint64_t i_offset,
                                        std::vector<std::byte>& o_bytes) {
  size_t filled = 0U;
  while (filled < o_bytes.size()) {
    const auto count =
        i_source.read(i_offset + filled, std::span(o_bytes).subspan(filled));
    if (!count) {
      return std::unexpected(count.error());
    }
    if (*count == 0U) {
      o_bytes.resize(filled);
      break;
    }
    filled += *count;
  }
  return {};
}

}  // namespace

std::expected<std::string, base::Error> CacheIdentity::of(
    ports::FileSystem& i_files, const std::filesystem::path& i_path) {
  const auto info = i_files.info(i_path);
  if (!info) {
    return std::unexpected(info.error());
  }
  auto source = i_files.open(i_path);
  if (!source) {
    return std::unexpected(source.error());
  }
  Hash hash;
  hash.add(info->size);
  hash.add(static_cast<uint64_t>(info->modifiedMs));
  const uint64_t edge = std::min(EDGE_BYTES, info->size);
  std::vector<std::byte> bytes(static_cast<size_t>(edge));
  for (const uint64_t offset : {uint64_t{0}, info->size - edge}) {
    bytes.resize(static_cast<size_t>(edge));
    if (auto read = readAt(**source, offset, bytes); !read) {
      return std::unexpected(read.error());
    }
    hash.add(bytes);
  }
  return std::format("{:016x}", hash.value());
}

std::string CacheIdentity::ofCapture(const std::filesystem::path& i_path) {
  return i_path.filename().string();
}

}  // namespace iv::logcat
