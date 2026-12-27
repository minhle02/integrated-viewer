#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// A part of a text, in bytes.
struct MatchSpan {
  uint32_t offset = 0U;
  uint32_t length = 0U;
};

// One place a pattern is found, with where each of its capture groups is in it,
// in the order of their '('. A group with no part in the match has none.
struct GroupMatch {
  MatchSpan whole;
  std::vector<std::optional<MatchSpan>> groups;
};

// Where a pattern is found in a text, to highlight it. It reads patterns as
// TextMatcher does, which only says whether. One thread at a time may use it.
class TextFinder {
 public:
  // The finder, or what is wrong with the pattern.
  static std::expected<TextFinder, base::Error> create(
      const TextMatch& i_match);

  TextFinder(TextFinder&& i_other) noexcept;
  TextFinder& operator=(TextFinder&& i_other) noexcept;
  ~TextFinder();

  // Appends each place the pattern is found, in order and none over another.
  // Matches of nothing are left out, and no more than MOST are looked for.
  void find(const std::string_view i_text,
            std::vector<MatchSpan>& o_spans) const;

  // As find, from i_from on, and with the capture groups of each match.
  void findGroups(const std::string_view i_text, const size_t i_from,
                  std::vector<GroupMatch>& o_matches) const;

  static constexpr uint32_t MOST = 32U;

 private:
  struct Compiled;

  explicit TextFinder(std::unique_ptr<Compiled> i_compiled);

  std::unique_ptr<Compiled> m_compiled;
};

}  // namespace iv::logcat
