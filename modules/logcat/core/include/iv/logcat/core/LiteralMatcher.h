#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/logcat/core/PatternPlan.h"

namespace iv::logcat {

// Where a literal is in a text, and which of the literals given it is.
struct LiteralHit {
  size_t begin = 0U;
  size_t end = 0U;  // one past its last byte
  size_t literal = 0U;
};

// Finds byte strings in a text, as a PLAN_LITERALS pattern means them: the
// bytes exactly, or with ASCII letters in either case, and with a boundary of a
// word where the literal says so. A boundary is as the regular expression
// engine has it, of ASCII characters only, and the ends of the text, and a
// newline, are not of a word.
//
// The text may be many lines joined by '\n', as the messages of a block are:
// a literal with a '\n' in it is never found, and a boundary at the end of a
// line is the one the line has by itself. A hit therefore never crosses
// lines, and the lines that hold a hit are those a search of each line would
// find.
//
// Plain C++ with memchr and word-wide comparisons. It does not allocate when
// searching, and one matcher may be used by many threads, each with its own
// Scan.
class LiteralMatcher {
 public:
  // The literals are copied. More than a few make a pass of the text for each.
  explicit LiteralMatcher(std::span<const PlanLiteral> i_literals);

  size_t literalCount() const { return m_literals.size(); }

  // The byte of a literal that is searched for, and where it is in the literal.
  struct Probe {
    uint8_t byte = 0U;
    size_t at = 0U;
    bool fold = false;  // a letter, found in either case; byte is lower case
  };

  // The hits in a text, one after another, found as they are asked for. A text
  // of some size is sampled first, to search for the byte of each literal that
  // is least often in it.
  class Scan {
   public:
    // A text of at least this many bytes is sampled in this many parts of this
    // size.
    static constexpr size_t SAMPLE_FROM = size_t{16U} * 1024U;
    static constexpr size_t SAMPLE_PARTS = 4U;
    static constexpr size_t SAMPLE_PART = 1024U;

    // The next hit of any literal, by where it begins and then by literal, or
    // nothing when there is none left. Hits of different literals may overlap,
    // and one literal may be found at overlapping places ("aa" in "aaa").
    std::optional<LiteralHit> next();

    // Goes on from this offset: a hit that begins before it is not given. For
    // a caller that has what it wanted of a line and goes to the next. It does
    // not go back.
    void skipTo(size_t i_offset);

    // The same for one literal: for a caller that has found it in a line and
    // wants the others in it.
    void skipLiteralTo(size_t i_literal, size_t i_offset);

   private:
    friend class LiteralMatcher;
    Scan(const LiteralMatcher& i_matcher, std::string_view i_text);

    // Makes the next hit of a literal known, if it is not.
    void find(size_t i_literal);

    static constexpr size_t NONE = static_cast<size_t>(-1);

    const LiteralMatcher* m_matcher;
    std::string_view m_text;
    std::vector<Probe> m_probes;  // for each literal
    // For each literal: where to look from, where its next hit begins (NONE if
    // there is none), and whether that is known yet.
    std::vector<size_t> m_from;
    std::vector<size_t> m_begin;
    std::vector<bool> m_known;
  };

  Scan scan(const std::string_view i_text) const { return Scan(*this, i_text); }

  // Whether any literal is in the text.
  bool contains(std::string_view i_text) const;

 private:
  // What is worked out once for a literal.
  struct Prepared {
    PlanLiteral literal;
    // The byte searched for when nothing is known of the text: the one that is
    // least common in logs.
    Probe probe;
    bool never = false;  // it has a '\n' in it
  };

  // The probe at a place of a literal.
  static Probe probeAt(const PlanLiteral& i_literal, size_t i_at);

  // The first place from i_from where the literal begins, or Scan::NONE.
  static size_t findBegin(const Prepared& i_literal, const Probe& i_probe,
                          std::string_view i_text, size_t i_from);

  std::vector<Prepared> m_literals;
};

}  // namespace iv::logcat
