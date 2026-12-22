#include "iv/logcat/core/FilterMarker.h"

#include <string_view>
#include <utility>

#include "iv/logcat/core/LogLineReconstructor.h"

namespace iv::logcat {
namespace {

// A field that can hold a pattern: where a predicate has it, and a line. The
// whole line has no member: it is the search line (LogLineReconstructor).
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

}  // namespace

std::expected<FilterMarker, FilterError> FilterMarker::create(
    const std::span<const Filter> i_filters) {
  Patterns patterns;
  std::vector<Rule> rules;
  for (const Filter& filter : i_filters) {
    if (filter.enabled) {
      rules.push_back(addRule(filter, patterns));
    }
  }
  auto matchers = compile(patterns);
  if (!matchers) {
    return std::unexpected(std::move(matchers.error()));
  }
  return FilterMarker(std::move(*matchers), std::move(rules));
}

FilterMarker::FilterMarker(Matchers i_matchers, std::vector<Rule> i_rules)
    : m_matchers(std::move(i_matchers)), m_rules(std::move(i_rules)) {}

std::vector<FilterId> FilterMarker::matching(const LogLine& i_line) {
  LineSearch search{i_line, m_matchers, m_row};
  std::vector<FilterId> ids;
  for (const Rule& rule : m_rules) {
    if (matches(rule, search)) {
      ids.push_back(rule.id);
    }
  }
  return ids;
}

FilterMarker::Rule FilterMarker::addRule(const Filter& i_filter,
                                         Patterns& o_patterns) {
  static_assert(FIELDS.size() == FIELD_COUNT);
  Rule rule{i_filter.id, i_filter.when.levels, {}};
  for (size_t field = 0U; field < FIELD_COUNT; ++field) {
    const std::optional<TextMatch>& match = i_filter.when.*FIELDS[field].match;
    if (match) {
      rule.patterns[field] = o_patterns.matches[field].size();
      o_patterns.matches[field].push_back(*match);
      o_patterns.owners[field].push_back(i_filter.id);
    }
  }
  return rule;
}

std::expected<FilterMarker::Matchers, FilterError> FilterMarker::compile(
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

bool FilterMarker::matches(const Rule& i_rule, LineSearch& o_search) {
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
    std::string_view text = o_search.row;
    if (FIELDS.at(field).text != nullptr) {
      text = o_search.line.*FIELDS.at(field).text;
    } else if (!o_search.rowBuilt) {
      LogLineReconstructor::build(o_search.line, o_search.row);
      o_search.rowBuilt = true;
      text = o_search.row;
    }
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

}  // namespace iv::logcat
