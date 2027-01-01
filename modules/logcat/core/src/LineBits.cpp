#include "iv/logcat/core/LineBits.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>

namespace iv::logcat {
namespace {

constexpr uint64_t BITS_PER_WORD = 64U;

uint64_t maskOf(const uint64_t i_line) {
  return uint64_t{1} << (i_line % BITS_PER_WORD);
}

}  // namespace

std::vector<uint64_t> LineBits::create(const uint64_t i_lineCount) {
  const uint64_t words = (i_lineCount + BITS_PER_WORD - 1U) / BITS_PER_WORD;
  return std::vector<uint64_t>(static_cast<size_t>(words), 0U);
}

std::vector<uint64_t> LineBits::createSet(const uint64_t i_lineCount) {
  std::vector<uint64_t> bits = create(i_lineCount);
  std::ranges::fill(bits, ~uint64_t{0});
  if (i_lineCount % BITS_PER_WORD != 0U) {
    bits.back() = maskOf(i_lineCount) - 1U;
  }
  return bits;
}

void LineBits::set(std::vector<uint64_t>& o_bits, const uint64_t i_line) {
  const size_t word = static_cast<size_t>(i_line / BITS_PER_WORD);
  assert(word < o_bits.size());
  o_bits[word] |= maskOf(i_line);
}

bool LineBits::test(const std::span<const uint64_t> i_bits,
                    const uint64_t i_line) {
  const size_t word = static_cast<size_t>(i_line / BITS_PER_WORD);
  return word < i_bits.size() && (i_bits[word] & maskOf(i_line)) != 0U;
}

uint64_t LineBits::countBefore(const std::span<const uint64_t> i_bits,
                               const uint64_t i_line) {
  const size_t fullWords = static_cast<size_t>(
      std::min<uint64_t>(i_line / BITS_PER_WORD, i_bits.size()));
  uint64_t total = 0U;
  for (const uint64_t word : i_bits.first(fullWords)) {
    total += static_cast<uint64_t>(std::popcount(word));
  }
  if (fullWords < i_bits.size()) {
    // The bits of the last word that are below i_line.
    const uint64_t below = maskOf(i_line) - 1U;
    total += static_cast<uint64_t>(std::popcount(i_bits[fullWords] & below));
  }
  return total;
}

uint64_t LineBits::count(const std::span<const uint64_t> i_bits) {
  return countBefore(i_bits, i_bits.size() * BITS_PER_WORD);
}

std::optional<uint64_t> LineBits::findNth(
    const std::span<const uint64_t> i_bits, const uint64_t i_index) {
  uint64_t remaining = i_index;
  for (size_t index = 0U; index < i_bits.size(); ++index) {
    uint64_t word = i_bits[index];
    const uint64_t inWord = static_cast<uint64_t>(std::popcount(word));
    if (remaining >= inWord) {
      remaining -= inWord;
      continue;
    }
    for (; remaining > 0U; --remaining) {
      word &= word - 1U;  // clears the lowest set bit
    }
    return index * BITS_PER_WORD +
           static_cast<uint64_t>(std::countr_zero(word));
  }
  return std::nullopt;
}

}  // namespace iv::logcat
