#pragma once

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
// which ones do. Negative and positive ones are searched apart.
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

  // The filter whose color a shown line takes: the first color filter that
  // matches, or else the first positive filter that does.
  std::optional<FilterId> colorFilterOf(const LogLine& i_line);

 private:
  // A filter's predicate, its patterns held by the matchers.
  struct Rule {
    FilterId id = 0U;
    LevelMask levels = 0U;
    std::vector<uint32_t> pids;
    std::vector<uint32_t> tids;
    std::optional<size_t> tagPattern;      // index in the tag matcher
    std::optional<size_t> messagePattern;  // index in the message matcher
  };

  // The patterns of some rules, and which of them were last found.
  struct Matchers {
    TextMatcher tag;
    TextMatcher message;
    std::vector<uint8_t> tagFound;
    std::vector<uint8_t> messageFound;
  };

  // The search of one line. A field is searched when a rule first needs it.
  struct LineSearch {
    const LogLine& line;
    Matchers& matchers;
    bool tagSearched = false;
    bool messageSearched = false;
  };

  // Gathers the patterns of rules before they are compiled.
  struct Patterns {
    std::vector<TextMatch> tags;
    std::vector<TextMatch> messages;
    std::vector<std::optional<FilterId>> tagOwners;  // who each one came from
    std::vector<std::optional<FilterId>> messageOwners;
  };

  FilterEvaluator(Matchers i_plainNegatives, Matchers i_plainPositives,
                  Matchers i_shown, Matchers i_colored);

  static Rule addRule(const Predicate& i_predicate,
                      const std::optional<FilterId> i_id, Patterns& o_patterns);
  static std::expected<Matchers, FilterError> compile(
      const Patterns& i_patterns);
  static bool matches(const Rule& i_rule, LineSearch& o_search);
  static bool anyMatches(const std::span<const Rule> i_rules,
                         LineSearch& o_search);
  // Whether a predicate is a pattern on the tag or message, and nothing else.
  static bool isPlain(const Predicate& i_predicate);
  // Whether any pattern is found in the line, of plain filters.
  static bool anyFound(const Matchers& i_matchers, const LogLine& i_line);

  // For isVisible: the plain filters, and all the others.
  Matchers m_plainNegatives;
  Matchers m_plainPositives;
  Matchers m_shown;
  std::optional<Rule> m_quick;
  std::vector<Rule> m_negatives;
  std::vector<Rule> m_positives;
  bool m_hasPositives = false;  // plain or not

  Matchers m_colored;  // for colorFilterOf
  // The color filters, then the positive ones: the first that matches wins.
  std::vector<Rule> m_colorOrder;
};

}  // namespace iv::logcat
