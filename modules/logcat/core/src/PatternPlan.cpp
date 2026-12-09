#include "iv/logcat/core/PatternPlan.h"

#include <re2/filtered_re2.h>
#include <re2/re2.h>

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

namespace iv::logcat {
namespace {

bool isAscii(const char i_char) { return static_cast<uint8_t>(i_char) < 0x80U; }

bool isLetterOrDigit(const char i_char) {
  return (i_char >= '0' && i_char <= '9') || (i_char >= 'a' && i_char <= 'z') ||
         (i_char >= 'A' && i_char <= 'Z');
}

// A character that stands for itself in the engine's syntax: all but those
// that mean something, and the backslash, which is looked at apart.
bool isPlainChar(const char i_char) {
  switch (i_char) {
    case '\\':
    case '^':
    case '$':
    case '.':
    case '|':
    case '?':
    case '*':
    case '+':
    case '(':
    case ')':
    case '[':
    case ']':
    case '{':
    case '}':
      return false;
    default:
      return true;
  }
}

// What follows a backslash to make a character itself: any ASCII character
// that is not of a word, as the engine has it. A letter or a digit after it
// is a class, or a flag, or a number; an underscore is of a word.
bool isEscapableChar(const char i_char) {
  return isAscii(i_char) && !isLetterOrDigit(i_char) && i_char != '_' &&
         static_cast<uint8_t>(i_char) >= 0x20U && i_char != 0x7F;
}

// One branch of an alternation of literals, or nothing if it is more than
// that.
std::optional<PlanLiteral> literalOf(const std::string_view i_branch,
                                     const bool i_caseless) {
  PlanLiteral literal;
  literal.caseless = i_caseless;
  std::string_view rest = i_branch;
  if (rest.starts_with("\\b")) {
    literal.boundaryBefore = true;
    rest.remove_prefix(2U);
  }
  while (!rest.empty()) {
    if (rest.starts_with("\\b")) {
      // Only at the end: one inside would need the neighbours looked at too.
      if (rest.size() != 2U) {
        return std::nullopt;
      }
      literal.boundaryAfter = true;
      break;
    }
    if (rest.front() == '\\') {
      if (rest.size() < 2U || !isEscapableChar(rest[1])) {
        return std::nullopt;
      }
      literal.bytes.push_back(rest[1]);
      rest.remove_prefix(2U);
    } else if (isPlainChar(rest.front())) {
      literal.bytes.push_back(rest.front());
      rest.remove_prefix(1U);
    } else {
      return std::nullopt;
    }
  }
  if (literal.bytes.empty()) {
    return std::nullopt;  // it matches everywhere
  }
  // The engine folds the case of letters beyond ASCII too.
  if (literal.caseless &&
      std::ranges::any_of(literal.bytes,
                          [](const char i_char) { return !isAscii(i_char); })) {
    return std::nullopt;
  }
  return literal;
}

// The literals of a pattern that is only literals, or nothing.
std::optional<std::vector<PlanLiteral>> recognize(const TextMatch& i_match) {
  std::string_view pattern = i_match.pattern;
  bool caseless = i_match.ignoreCase;
  if (pattern.starts_with("(?i)")) {
    caseless = true;
    pattern.remove_prefix(4U);
  }
  std::vector<PlanLiteral> literals;
  size_t start = 0U;
  size_t at = 0U;
  while (true) {
    const bool end = at >= pattern.size();
    if (!end && pattern[at] == '\\') {
      at +=
          2U;  // an escaped character is not a bar; a lone backslash is the end
      continue;
    }
    if (end || pattern[at] == '|') {
      const size_t stop = std::min(at, pattern.size());
      auto literal = literalOf(pattern.substr(start, stop - start), caseless);
      if (!literal || literals.size() == PatternPlan::MOST_LITERALS) {
        return std::nullopt;
      }
      literals.push_back(std::move(*literal));
      if (end) {
        break;
      }
      start = at + 1U;
    }
    ++at;
  }
  return literals;
}

// Whether letters a caseless search of ASCII would not find are in the engine's
// folding of these bytes: `s` and `k`.
bool foldsBeyondAscii(const std::string_view i_bytes) {
  return std::ranges::any_of(i_bytes, [](const char i_char) {
    return i_char == 's' || i_char == 'S' || i_char == 'k' || i_char == 'K';
  });
}

}  // namespace

struct PatternPlan::Filter {
  explicit Filter(const int i_shortestAtom) : filter(i_shortestAtom) {}
  re2::FilteredRE2 filter;
};

PatternPlan::PatternPlan() = default;
PatternPlan::PatternPlan(PatternPlan&& i_other) noexcept = default;
PatternPlan& PatternPlan::operator=(PatternPlan&& i_other) noexcept = default;
PatternPlan::~PatternPlan() = default;

PatternPlan PatternPlan::of(const TextMatch& i_match) {
  PatternPlan plan;
  if (auto literals = recognize(i_match)) {
    plan.m_kind = PLAN_LITERALS;
    plan.m_literals = std::move(*literals);
    plan.m_needsAsciiText =
        std::ranges::any_of(plan.m_literals, [](const PlanLiteral& i_literal) {
          return i_literal.caseless && foldsBeyondAscii(i_literal.bytes);
        });
    return plan;
  }

  auto filter = std::make_unique<Filter>(SHORTEST_ATOM);
  re2::RE2::Options options;
  options.set_log_errors(false);
  options.set_never_capture(true);
  options.set_case_sensitive(!i_match.ignoreCase);
  int id = 0;
  if (filter->filter.Add(i_match.pattern, options, &id) != re2::RE2::NoError) {
    return plan;
  }
  std::vector<std::string> atoms;
  filter->filter.Compile(&atoms);
  // A pattern with no atom passes every text, and one whose atoms are not of
  // ASCII cannot be looked for by a search that folds the case of ASCII only.
  const bool usable = !atoms.empty() &&
                      std::ranges::all_of(atoms, [](const std::string& i_atom) {
                        return std::ranges::all_of(i_atom, isAscii);
                      });
  if (!usable) {
    return plan;
  }
  plan.m_kind = PLAN_PREFILTER;
  plan.m_atoms = std::move(atoms);
  plan.m_filter = std::move(filter);
  // A flag may be set in the pattern, as well as by i_match: any is enough to
  // say that the atoms may be folded beyond ASCII by the engine.
  const bool mayFold = i_match.ignoreCase || i_match.pattern.contains("(?");
  plan.m_needsAsciiText =
      mayFold && std::ranges::any_of(plan.m_atoms, foldsBeyondAscii);
  return plan;
}

bool PatternPlan::potentialMatch(
    const std::span<const int> i_foundAtoms) const {
  if (!m_filter) {
    return true;  // nothing is known
  }
  const std::vector<int> atoms(i_foundAtoms.begin(), i_foundAtoms.end());
  std::vector<int> passed;
  m_filter->filter.AllPotentials(atoms, &passed);
  return !passed.empty();
}

}  // namespace iv::logcat
