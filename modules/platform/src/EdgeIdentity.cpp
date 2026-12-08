#include "EdgeIdentity.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <vector>

#include "iv/base/Hash.h"

namespace iv::platform {
namespace {

constexpr uint64_t EDGE_BYTES = 1000U;

// Reads the bytes from i_offset on, fewer if the source ends first.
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

std::expected<std::string, base::Error> edgeIdentity(
    ports::ByteSource& i_source, const int64_t i_modifiedMs) {
  const uint64_t size = i_source.size();
  const uint64_t edge = std::min(EDGE_BYTES, size);
  base::Hash hash;
  std::vector<std::byte> bytes;
  for (const uint64_t offset : {uint64_t{0}, size - edge}) {
    bytes.resize(static_cast<size_t>(edge));
    if (auto read = readAt(i_source, offset, bytes); !read) {
      return std::unexpected(read.error());
    }
    hash.add(bytes);
  }
  return std::format("{}:{}:{}", size, i_modifiedMs, hash.hex());
}

}  // namespace iv::platform
