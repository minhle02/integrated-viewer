#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace iv::logcat {

// Puts together text that arrives in pieces of any size, so that it can be
// taken in whole lines. It does no I/O.
class LineAssembler {
 public:
  void add(const std::span<const std::byte> i_bytes);

  // The whole lines waiting, each ending with '\n'. Valid until the next call
  // that is not const.
  std::span<const std::byte> lines() const;

  // Forgets those lines.
  void takeLines();

  // The line that has no '\n' yet, which follows lines(). Valid as lines() is.
  std::span<const std::byte> unfinished() const;

 private:
  std::vector<std::byte> m_bytes;
  size_t m_lineBytes = 0U;  // of m_bytes, up to its last '\n'
};

}  // namespace iv::logcat
