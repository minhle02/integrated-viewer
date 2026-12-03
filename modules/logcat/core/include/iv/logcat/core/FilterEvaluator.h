#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {

// Why a FilterSet cannot be used.
struct FilterError {
  std::optional<FilterId> filterId;  // empty: the quick filter
  base::Error error;
};

// A FilterSet compiled to be used on lines. Patterns are searched together, so
// the cost hardly grows with the number of filters.
//
// To decide whether a line is shown, filters that are one pattern and nothing
// else are only asked "does any match?", which is much cheaper than asking
// which ones do. Negative and positive ones are searched apart. The quick
// filter has one pattern a field, so it is asked the same cheap question.
//
// One thread at a time may use it, as with TextMatcher.
class FilterEvaluator {
 public:
  // Fails on a repeated id, or on a pattern that is not valid. Disabled filters
  // take no part, and their patterns are not checked.
  static std::expected<FilterEvaluator, FilterError> create(
      const FilterSet& i_filters);

  // Whether the filters show the line.
  bool isVisible(const LogLine& i_line);

  // The color and positive filters that match the line, in the order of the
  // set. Which of them colors the line is for the UI to decide.
  std::vector<FilterId> matchingFilters(const LogLine& i_line);

 private:
  // The fields a pattern can be on: pid, tid, tag and message.
  static constexpr size_t FIELD_COUNT = 4U;
  template <class Value>
  using PerField = std::array<Value, FIELD_COUNT>;

  // A filter's predicate, its patterns held by the matchers.
  struct Rule {
    FilterId id = 0U;
    LevelMask levels = 0U;
    // Where each pattern is in the matcher of its field.
    PerField<std::optional<size_t>> patterns;
  };

  // The patterns of some rules, and which of them were last found.
  struct Matchers {
    std::vector<TextMatcher> fields;  // one per field
    PerField<std::vector<uint8_t>> found;
  };

  // The search of one line. A field is searched when a rule first needs it.
  struct LineSearch {
    const LogLine& line;
    Matchers& matchers;
    PerField<bool> searched{};
  };

  // Gathers the patterns of rules before they are compiled.
  struct Patterns {
    PerField<std::vector<TextMatch>> matches;
    // Who each one came from.
    PerField<std::vector<std::optional<FilterId>>> owners;
  };

  FilterEvaluator(Matchers i_plainNegatives, Matchers i_plainPositives,
                  Matchers i_shown, Matchers i_matching);

  static Rule addRule(const Predicate& i_predicate,
                      const std::optional<FilterId> i_id, Patterns& o_patterns);
  static std::expected<Matchers, FilterError> compile(
      const Patterns& i_patterns);
  static bool matches(const Rule& i_rule, LineSearch& o_search);
  static bool anyMatches(const std::span<const Rule> i_rules,
                         LineSearch& o_search);
  // Whether the line meets every condition of the quick filter, if there is
  // one.
  bool passesQuick(const LogLine& i_line) const;
  // Whether a predicate is one pattern, and nothing else.
  static bool isPlain(const Predicate& i_predicate);
  // Whether any pattern is found in the line, of plain filters.
  static bool anyFound(const Matchers& i_matchers, const LogLine& i_line);

  // For isVisible: the quick filter, the plain filters, and all the others.
  std::optional<Rule> m_quick;
  Matchers m_quickPatterns;  // a field's pattern alone, if it has one
  Matchers m_plainNegatives;
  Matchers m_plainPositives;
  Matchers m_shown;
  std::vector<Rule> m_negatives;
  std::vector<Rule> m_positives;
  bool m_hasPositives = false;  // plain or not

  Matchers m_matching;                // for matchingFilters
  std::vector<Rule> m_matchingRules;  // the color and positive filters
};

}  // namespace iv::logcat
