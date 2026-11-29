#include "iv/logcat/engine/Engine.h"

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "iv/logcat/core/LineCounter.h"

namespace iv::logcat {
namespace {

constexpr size_t CHUNK_SIZE_BYTES = size_t{1} << 20U;

}  // namespace

Engine::Engine(const Ports i_ports) : m_ports(i_ports) {}

std::expected<FileSummary, base::Error> Engine::summarize(
    const std::filesystem::path& i_path) const {
  const auto source = m_ports.files.open(i_path);
  if (!source) {
    return std::unexpected(source.error());
  }

  std::vector<std::byte> buffer(CHUNK_SIZE_BYTES);
  LineCounter counter;
  uint64_t offset = 0U;
  while (true) {
    const auto readCount = (*source)->read(offset, buffer);
    if (!readCount) {
      return std::unexpected(readCount.error());
    }
    if (*readCount == 0U) {
      break;
    }
    counter.feed(std::span<const std::byte>(buffer).first(*readCount));
    offset += *readCount;
  }
  return FileSummary{offset, counter.lineCount()};
}

}  // namespace iv::logcat
