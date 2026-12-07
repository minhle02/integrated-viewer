#include "iv/logcat/core/FilterEvaluator.h"

#include <algorithm>
#include <format>
#include <set>
#include <utility>

#include "iv/logcat/core/ShownRow.h"

namespace iv::logcat {
namespace {

// A field that can hold a pattern: where a predicate has it, and a line. The
// whole line has no member: it is the row as shown (ShownRow).
struct Field {
  std::optional<TextMatch> Predicate::* match;
  std::string_view LogLine::* text;
};

// The shortest first, so that they are searched first.
constexpr std::array FIELDS{
    Field{&Predicate::pid, &LogLine::pid},
    Field{&Predicate::tid, &LogLine::tid},
    Field{&Predicate::tag, &LogLine::tag},
    Field{&Predicate::message, &LogLine::message},
    Field{&Predicate::line, nullptr},
};

size_t patternCount(const Predicate& i_predicate) {
  return static_cast<size_t>(
      std::ranges::count_if(FIELDS, [&i_predicate](const Field& i_field) {
        return (i_predicate.*i_field.match).has_value();
      }));
}

}  // namespace

std::string_view FilterEvaluator::textOf(const size_t i_field,
                                         LineSearch& o_search) {
  if (FIELDS.at(i_field).text != nullptr) {
    return o_search.line.*FIELDS.at(i_field).text;
  }
  if (!o_search.rowBuilt) {
    ShownRow::build(o_search.line, o_search.row);
    o_search.rowBuilt = true;
  }
  return o_search.row;
}

std::expected<FilterEvaluator, FilterError> FilterEvaluator::create(
    const std::span<const Filter> i_layer) {
  std::set<FilterId> ids;
  for (const Filter& filter : i_layer) {
    if (!ids.insert(filter.id).second) {
      return std::unexpected(
          FilterError{filter.id,
                      {base::ERROR_CODE_INVALID_ARGUMENT,
                       std::format("two filters have the id {}", filter.id)}});
    }
  }

  // isVisible needs the negative and positive filters.
  Patterns shownPatterns;
  std::vector<Rule> negatives;
  std::vector<Rule> positives;
  Patterns plainNegatives;
  Patterns plainPositives;
  bool hasPositives = false;
  for (const Filter& filter : i_layer) {
    if (!filter.enabled) {
      continue;
    }
    if (filter.kind == FILTER_KIND_COLOR) {
      continue;
    }
    const bool negative = filter.kind == FILTER_KIND_NEGATIVE;
    hasPositives = hasPositives || !negative;
    if (isPlain(filter.when)) {
      // Only its pattern is needed, not the rule.
      addRule(filter.when, filter.id,
              negative ? plainNegatives : plainPositives);
    } else {
      (negative ? negatives : positives)
          .push_back(addRule(filter.when, filter.id, shownPatterns));
    }
  }
  auto shownNegatives = compile(plainNegatives);
  if (!shownNegatives) {
    return std::unexpected(std::move(shownNegatives.error()));
  }
  auto shownPositives = compile(plainPositives);
  if (!shownPositives) {
    return std::unexpected(std::move(shownPositives.error()));
  }
  auto shown = compile(shownPatterns);
  if (!shown) {
    return std::unexpected(std::move(shown.error()));
  }
  FilterEvaluator evaluator(std::move(*shownNegatives),
                            std::move(*shownPositives), std::move(*shown));
  evaluator.m_negatives = std::move(negatives);
  evaluator.m_positives = std::move(positives);
  evaluator.m_hasPositives = hasPositives;
  return evaluator;
}

FilterEvaluator::FilterEvaluator(Matchers i_plainNegatives,
                                 Matchers i_plainPositives, Matchers i_shown)
    : m_plainNegatives(std::move(i_plainNegatives)),
      m_plainPositives(std::move(i_plainPositives)),
      m_shown(std::move(i_shown)) {}

bool FilterEvaluator::isVisible(const LogLine& i_line) {
  LineSearch search{i_line, m_shown, m_row};
  if (anyFound(m_plainNegatives, search) || anyMatches(m_negatives, search)) {
    return false;
  }
  return !m_hasPositives || anyFound(m_plainPositives, search) ||
         anyMatches(m_positives, search);
}

FilterEvaluator::Rule FilterEvaluator::addRule(const Predicate& i_predicate,
                                               const FilterId i_id,
                                               Patterns& o_patterns) {
  static_assert(FIELDS.size() == FIELD_COUNT);
  Rule rule{i_id, i_predicate.levels, {}};
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    const std::optional<TextMatch>& match = i_predicate.*FIELDS[field].match;
    if (match) {
      rule.patterns[field] = o_patterns.matches[field].size();
      o_patterns.matches[field].push_back(*match);
      o_patterns.owners[field].push_back(i_id);
    }
  }
  return rule;
}

std::expected<FilterEvaluator::Matchers, FilterError> FilterEvaluator::compile(
    const Patterns& i_patterns) {
  Matchers matchers;
  matchers.fields.reserve(FIELD_COUNT);
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    auto matcher = TextMatcher::create(i_patterns.matches[field]);
    if (!matcher) {
      return std::unexpected(
          FilterError{i_patterns.owners[field][matcher.error().index],
                      std::move(matcher.error().error)});
    }
    matchers.fields.push_back(std::move(*matcher));
  }
  return matchers;
}

bool FilterEvaluator::matches(const Rule& i_rule, LineSearch& o_search) {
  Matchers& matchers = o_search.matchers;
  // The level comes first, as it costs next to nothing.
  if (i_rule.levels != 0U &&
      (i_rule.levels & (1U << o_search.line.level)) == 0U) {
    return false;
  }
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    const std::optional<size_t> pattern = i_rule.patterns[field];
    if (!pattern) {
      continue;
    }
    // A condition on a field the line leaves empty does not match.
    const std::string_view text = textOf(field, o_search);
    if (text.empty()) {
      return false;
    }
    if (!o_search.searched[field]) {
      matchers.fields[field].findAll(text, matchers.found[field]);
      o_search.searched[field] = true;
    }
    if (matchers.found[field][*pattern] == 0U) {
      return false;
    }
  }
  return true;
}

bool FilterEvaluator::anyMatches(const std::span<const Rule> i_rules,
                                 LineSearch& o_search) {
  return std::ranges::any_of(i_rules, [&o_search](const Rule& i_rule) {
    return matches(i_rule, o_search);
  });
}

bool FilterEvaluator::isPlain(const Predicate& i_predicate) {
  return i_predicate.levels == 0U && patternCount(i_predicate) == 1U;
}

bool FilterEvaluator::anyFound(const Matchers& i_matchers,
                               LineSearch& o_search) {
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    if (i_matchers.fields[field].empty()) {
      continue;
    }
    // A condition on a field the line leaves empty does not match.
    const std::string_view text = textOf(field, o_search);
    if (!text.empty() && i_matchers.fields[field].matchesAny(text)) {
      return true;
    }
  }
  return false;
}

}  // namespace iv::logcat
