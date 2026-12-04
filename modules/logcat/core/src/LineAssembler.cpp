#include "iv/logcat/core/LineAssembler.h"

#include <algorithm>
#include <iterator>
#include <ranges>

namespace iv::logcat {
namespace {

constexpr std::byte NEWLINE{'\n'};

}  // namespace

void LineAssembler::add(const std::span<const std::byte> i_bytes) {
  const size_t before = m_bytes.size();
  m_bytes.insert(m_bytes.end(), i_bytes.begin(), i_bytes.end());
  // Only the new bytes can end a line.
  const auto backwards = std::views::reverse(i_bytes);
  const auto found = std::ranges::find(backwards, NEWLINE);
  if (found != backwards.end()) {
    m_lineBytes =
        before + static_cast<size_t>(std::distance(found, backwards.end()));
  }
}

std::span<const std::byte> LineAssembler::lines() const {
  return std::span<const std::byte>(m_bytes).first(m_lineBytes);
}

void LineAssembler::takeLines() {
  m_bytes.erase(m_bytes.begin(),
                m_bytes.begin() + static_cast<std::ptrdiff_t>(m_lineBytes));
  m_lineBytes = 0U;
}

std::span<const std::byte> LineAssembler::unfinished() const {
  return std::span<const std::byte>(m_bytes).subspan(m_lineBytes);
}

}  // namespace iv::logcat
