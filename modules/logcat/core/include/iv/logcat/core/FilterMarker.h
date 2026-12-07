#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {

// Filters compiled to say which of them match a line. Whether a filter shows,
// hides or colors does not matter here: the kind is ignored. Patterns are
// searched together, so the cost hardly grows with the number of filters.
//
// One thread at a time may use it, as with TextMatcher.
class FilterMarker {
 public:
  // Fails on a pattern that is not valid. Disabled filters take no part, and
  // their patterns are not checked.
  static std::expected<FilterMarker, FilterError> create(
      std::span<const Filter> i_filters);

  // The ids of the filters that match the line, in the order they were given.
  std::vector<FilterId> matching(const LogLine& i_line);

 private:
  // The fields a pattern can be on: pid, tid, tag, message and the whole row
  // as shown.
  static constexpr size_t FIELD_COUNT = 5U;
  template <class Value>
  using PerField = std::array<Value, FIELD_COUNT>;

  // A filter's predicate, its patterns held by the matchers.
  struct Rule {
    FilterId id = 0U;
    LevelMask levels = 0U;
    // Where each pattern is in the matcher of its field.
    PerField<std::optional<size_t>> patterns;
  };

  // The patterns of the rules, and which of them were last found.
  struct Matchers {
    std::vector<TextMatcher> fields;  // one per field
    PerField<std::vector<uint8_t>> found;
  };

  // The search of one line. A field is searched when a rule first needs it.
  struct LineSearch {
    const LogLine& line;
    Matchers& matchers;
    std::string& row;  // the row as shown, built when first needed
    bool rowBuilt = false;
    PerField<bool> searched{};
  };

  // Gathers the patterns of the rules before they are compiled.
  struct Patterns {
    PerField<std::vector<TextMatch>> matches;
    // Who each one came from.
    PerField<std::vector<FilterId>> owners;
  };

  FilterMarker(Matchers i_matchers, std::vector<Rule> i_rules);

  static Rule addRule(const Filter& i_filter, Patterns& o_patterns);
  static std::expected<Matchers, FilterError> compile(
      const Patterns& i_patterns);
  static bool matches(const Rule& i_rule, LineSearch& o_search);

  Matchers m_matchers;
  std::vector<Rule> m_rules;  // the enabled filters, in order
  std::string m_row;          // kept to not allocate for each line
};

}  // namespace iv::logcat
