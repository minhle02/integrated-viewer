#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// Which TextMatch is wrong, and why.
struct TextMatchError {
  size_t index = 0U;
  base::Error error;
};

// TextMatches compiled together, so that a text is searched once for all of
// them. A pattern is found anywhere in the text, which may hold any bytes.
//
// One thread at a time may use a matcher. Threads sharing one hold each other
// up badly, so give each thread its own.
class TextMatcher {
 public:
  // The matcher, or the first pattern that is not right.
  static std::expected<TextMatcher, TextMatchError> create(
      const std::span<const TextMatch> i_matches);
  // Each compiled pattern, and all of them joined, may use i_memoryBudget
  // bytes. Tests lower it.
  static std::expected<TextMatcher, TextMatchError> create(
      const std::span<const TextMatch> i_matches, const size_t i_memoryBudget);

  TextMatcher(TextMatcher&& i_other) noexcept;
  TextMatcher& operator=(TextMatcher&& i_other) noexcept;
  ~TextMatcher();

  // Whether it has no pattern. Cheap: it is asked once a line.
  bool empty() const { return m_empty; }

  // Whether any of the patterns is found. False if there are none.
  bool matchesAny(const std::string_view i_text) const;

  // Which patterns are found: o_found gets one entry per TextMatch, in the
  // order given, 1 if it is found and 0 if not.
  void findAll(const std::string_view i_text,
               std::vector<uint8_t>& o_found) const;

 private:
  struct Compiled;

  explicit TextMatcher(std::unique_ptr<Compiled> i_compiled);

  std::unique_ptr<Compiled> m_compiled;
  bool m_empty;  // known at once, so that asking is not a call
};

}  // namespace iv::logcat
