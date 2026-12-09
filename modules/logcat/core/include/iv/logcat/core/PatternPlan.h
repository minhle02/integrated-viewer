#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// How a pattern can be matched without running the regular expression engine
// on all of a text.
enum PlanKind : uint8_t {
  // The pattern is only literals: one, or an alternation of a few. A hit of a
  // literal, with its boundaries, is the answer.
  PLAN_LITERALS = 0,
  // The pattern needs some literals (atoms) in a text to match, which are
  // looked for first. Only a text that has them is tried with the engine.
  PLAN_PREFILTER,
  // Nothing is known that is cheaper: the engine is run on the text.
  PLAN_REGEX,
};

// One literal of a PLAN_LITERALS pattern. It matches where its bytes are in
// the text, as the engine would match them.
struct PlanLiteral {
  std::string bytes;
  // ASCII letters match in either case. A literal with a byte of 0x80 or more
  // is never caseless: the engine folds those letters too.
  bool caseless = false;
  // `\b` at its start, or end: there must be a boundary of a word there, that
  // is, one side is one of [0-9A-Za-z_] and the other is not, or is the end of
  // the text. As in the engine, only ASCII letters are of a word.
  bool boundaryBefore = false;
  bool boundaryAfter = false;
};

// What is known of a pattern that lets texts be looked at less than the engine
// would: made once for a pattern, and the same for every text.
//
// The engine stays the authority. A plan gives its answer, or says no more
// than the engine would: a text it rules out cannot match.
class PatternPlan {
 public:
  // An alternation of more literals than this is not a PLAN_LITERALS pattern:
  // a pass of the text for each would cost more than it saves.
  static constexpr size_t MOST_LITERALS = 8U;
  // An atom shorter than this is in nearly every text, and is not used.
  static constexpr int SHORTEST_ATOM = 3;

  // The plan of a pattern the engine accepts: a pattern it does not accept is
  // given PLAN_REGEX.
  static PatternPlan of(const TextMatch& i_match);

  PatternPlan(PatternPlan&& i_other) noexcept;
  PatternPlan& operator=(PatternPlan&& i_other) noexcept;
  ~PatternPlan();

  PlanKind kind() const { return m_kind; }

  // For PLAN_LITERALS: the pattern matches where any of them does.
  std::span<const PlanLiteral> literals() const { return m_literals; }

  // For PLAN_PREFILTER: the atoms, each in lower case, of ASCII only, and at
  // least SHORTEST_ATOM bytes. They are looked for ignoring the case of ASCII
  // letters, which finds every text they are in and more.
  std::span<const std::string> atoms() const { return m_atoms; }

  // For PLAN_PREFILTER: whether a text in which exactly the atoms at these
  // indices were found could be matched by the pattern. False means it cannot,
  // true that the engine must say.
  bool potentialMatch(std::span<const int> i_foundAtoms) const;

  // Whether the plan is the engine's answer only for a text of ASCII bytes
  // only. The engine folds the case of the letters `s` and `k` also onto U+017F
  // and U+212A, which a search of ASCII does not find: a text with a byte of
  // 0x80 or more must be given to the engine whole if this is true.
  bool needsAsciiText() const { return m_needsAsciiText; }

 private:
  struct Filter;

  PatternPlan();

  PlanKind m_kind = PLAN_REGEX;
  std::vector<PlanLiteral> m_literals;
  std::vector<std::string> m_atoms;
  bool m_needsAsciiText = false;
  std::unique_ptr<Filter> m_filter;
};

}  // namespace iv::logcat
