#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace iv::logcat {

// Counts lines in text delivered in chunks of any size. A final line without a
// newline still counts.
class LineCounter {
 public:
  void feed(const std::span<const std::byte> i_chunk);
  uint64_t lineCount() const;

 private:
  uint64_t m_newlineCount = 0U;
  bool m_hasPartialLine = false;
};

}  // namespace iv::logcat
