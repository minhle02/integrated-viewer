#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {

// Why a list of filters cannot be used.
struct FilterError {
  std::optional<FilterId> filterId;  // the filter at fault, if one is
  base::Error error;
};

// The filters of one layer compiled to be used on lines. Patterns are searched
// together, so the cost hardly grows with the number of filters.
//
// To decide whether a line passes, filters that are one pattern and nothing
// else are only asked "does any match?", which is much cheaper than asking
// which ones do. Negative and positive ones are searched apart. Color filters
// take no part: they never show or hide a line.
//
// One thread at a time may use it, as with TextMatcher.
class FilterEvaluator {
 public:
  // Fails on a repeated id, or on a pattern that is not valid. Disabled and
  // color filters take no part, and their patterns are not checked. A negative
  // match hides a line, and if there are positive filters one of them must
  // match. No filters let every line through.
  static std::expected<FilterEvaluator, FilterError> create(
      std::span<const Filter> i_layer);

  // Whether the layer lets the line through.
  bool isVisible(const LogLine& i_line);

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

  // The patterns of some rules, and which of them were last found.
  struct Matchers {
    std::vector<TextMatcher> fields;  // one per field
    PerField<std::vector<uint8_t>> found;
  };

  // The search of one line. A field is searched when a rule first needs it,
  // and the row as shown is built then.
  struct LineSearch {
    const LogLine& line;
    Matchers& matchers;
    std::string& row;
    bool rowBuilt = false;
    PerField<bool> searched{};
  };

  // Gathers the patterns of rules before they are compiled.
  struct Patterns {
    PerField<std::vector<TextMatch>> matches;
    // Who each one came from.
    PerField<std::vector<FilterId>> owners;
  };

  FilterEvaluator(Matchers i_plainNegatives, Matchers i_plainPositives,
                  Matchers i_shown);

  static Rule addRule(const Predicate& i_predicate, const FilterId i_id,
                      Patterns& o_patterns);
  static std::expected<Matchers, FilterError> compile(
      const Patterns& i_patterns);
  static bool matches(const Rule& i_rule, LineSearch& o_search);
  static bool anyMatches(const std::span<const Rule> i_rules,
                         LineSearch& o_search);
  // Whether a predicate is one pattern, and nothing else.
  static bool isPlain(const Predicate& i_predicate);
  // Whether any pattern is found in the line, of plain filters.
  static bool anyFound(const Matchers& i_matchers, LineSearch& o_search);
  // A field's text, the row as shown built if it is that one.
  static std::string_view textOf(size_t i_field, LineSearch& o_search);

  // For isVisible: the plain filters, and all the others.
  Matchers m_plainNegatives;
  Matchers m_plainPositives;
  Matchers m_shown;
  std::vector<Rule> m_negatives;
  std::vector<Rule> m_positives;
  bool m_hasPositives = false;  // plain or not
  std::string m_row;            // the row as shown, kept to not allocate
};

}  // namespace iv::logcat
