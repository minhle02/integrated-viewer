#include "iv/logcat/core/FilterEvaluator.h"

#include <algorithm>
#include <format>
#include <set>
#include <utility>

namespace iv::logcat {

std::expected<FilterEvaluator, FilterError> FilterEvaluator::create(
    const FilterSet& i_filters) {
  std::set<FilterId> ids;
  for (const Filter& filter : i_filters.filters) {
    if (!ids.insert(filter.id).second) {
      return std::unexpected(
          FilterError{filter.id,
                      {base::ERROR_CODE_INVALID_ARGUMENT,
                       std::format("two filters have the id {}", filter.id)}});
    }
  }

  // isVisible needs the quick, negative and positive filters.
  Patterns shownPatterns;
  std::optional<Rule> quick;
  const Predicate& narrow = i_filters.quick;
  if (narrow.levels != 0U || !narrow.pids.empty() || !narrow.tids.empty() ||
      narrow.tag || narrow.message) {
    quick = addRule(narrow, std::nullopt, shownPatterns);
  }
  std::vector<Rule> negatives;
  std::vector<Rule> positives;
  Patterns plainNegatives;
  Patterns plainPositives;
  bool hasPositives = false;
  // colorFilterOf needs the color filters, then the positive ones.
  Patterns coloredPatterns;
  std::vector<Rule> colorOrder;
  for (const Filter& filter : i_filters.filters) {
    if (!filter.enabled) {
      continue;
    }
    if (filter.kind == FILTER_KIND_COLOR) {
      colorOrder.push_back(addRule(filter.when, filter.id, coloredPatterns));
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
  for (const Filter& filter : i_filters.filters) {
    if (filter.enabled && filter.kind == FILTER_KIND_POSITIVE) {
      colorOrder.push_back(addRule(filter.when, filter.id, coloredPatterns));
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
  auto colored = compile(coloredPatterns);
  if (!colored) {
    return std::unexpected(std::move(colored.error()));
  }
  FilterEvaluator evaluator(std::move(*shownNegatives),
                            std::move(*shownPositives), std::move(*shown),
                            std::move(*colored));
  evaluator.m_quick = std::move(quick);
  evaluator.m_negatives = std::move(negatives);
  evaluator.m_positives = std::move(positives);
  evaluator.m_hasPositives = hasPositives;
  evaluator.m_colorOrder = std::move(colorOrder);
  return evaluator;
}

FilterEvaluator::FilterEvaluator(Matchers i_plainNegatives,
                                 Matchers i_plainPositives, Matchers i_shown,
                                 Matchers i_colored)
    : m_plainNegatives(std::move(i_plainNegatives)),
      m_plainPositives(std::move(i_plainPositives)),
      m_shown(std::move(i_shown)),
      m_colored(std::move(i_colored)) {}

bool FilterEvaluator::isVisible(const LogLine& i_line) {
  LineSearch search{i_line, m_shown};
  // The quick filter first: it often rejects a line without any text search.
  if (m_quick && !matches(*m_quick, search)) {
    return false;
  }
  if (anyFound(m_plainNegatives, i_line) || anyMatches(m_negatives, search)) {
    return false;
  }
  return !m_hasPositives || anyFound(m_plainPositives, i_line) ||
         anyMatches(m_positives, search);
}

std::optional<FilterId> FilterEvaluator::colorFilterOf(const LogLine& i_line) {
  LineSearch search{i_line, m_colored};
  for (const Rule& rule : m_colorOrder) {
    if (matches(rule, search)) {
      return rule.id;
    }
  }
  return std::nullopt;
}

FilterEvaluator::Rule FilterEvaluator::addRule(
    const Predicate& i_predicate, const std::optional<FilterId> i_id,
    Patterns& o_patterns) {
  Rule rule{i_id.value_or(0U), i_predicate.levels, i_predicate.pids,
            i_predicate.tids,  std::nullopt,       std::nullopt};
  if (i_predicate.tag) {
    rule.tagPattern = o_patterns.tags.size();
    o_patterns.tags.push_back(*i_predicate.tag);
    o_patterns.tagOwners.push_back(i_id);
  }
  if (i_predicate.message) {
    rule.messagePattern = o_patterns.messages.size();
    o_patterns.messages.push_back(*i_predicate.message);
    o_patterns.messageOwners.push_back(i_id);
  }
  return rule;
}

std::expected<FilterEvaluator::Matchers, FilterError> FilterEvaluator::compile(
    const Patterns& i_patterns) {
  auto tag = TextMatcher::create(i_patterns.tags);
  if (!tag) {
    return std::unexpected(FilterError{i_patterns.tagOwners[tag.error().index],
                                       std::move(tag.error().error)});
  }
  auto message = TextMatcher::create(i_patterns.messages);
  if (!message) {
    return std::unexpected(
        FilterError{i_patterns.messageOwners[message.error().index],
                    std::move(message.error().error)});
  }
  return Matchers{std::move(*tag), std::move(*message), {}, {}};
}

bool FilterEvaluator::matches(const Rule& i_rule, LineSearch& o_search) {
  const LogLine& line = o_search.line;
  Matchers& matchers = o_search.matchers;
  // The number checks come first, as they cost next to nothing.
  if (i_rule.levels != 0U && (i_rule.levels & (1U << line.level)) == 0U) {
    return false;
  }
  if (!i_rule.pids.empty() &&
      std::ranges::find(i_rule.pids, line.pid) == i_rule.pids.end()) {
    return false;
  }
  if (!i_rule.tids.empty() &&
      std::ranges::find(i_rule.tids, line.tid) == i_rule.tids.end()) {
    return false;
  }
  // A condition on a field the line leaves empty does not match.
  if (i_rule.tagPattern) {
    if (line.tag.empty()) {
      return false;
    }
    if (!o_search.tagSearched) {
      matchers.tag.findAll(line.tag, matchers.tagFound);
      o_search.tagSearched = true;
    }
    if (matchers.tagFound[*i_rule.tagPattern] == 0U) {
      return false;
    }
  }
  if (i_rule.messagePattern) {
    if (line.message.empty()) {
      return false;
    }
    if (!o_search.messageSearched) {
      matchers.message.findAll(line.message, matchers.messageFound);
      o_search.messageSearched = true;
    }
    if (matchers.messageFound[*i_rule.messagePattern] == 0U) {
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
  return i_predicate.levels == 0U && i_predicate.pids.empty() &&
         i_predicate.tids.empty() &&
         i_predicate.tag.has_value() != i_predicate.message.has_value();
}

bool FilterEvaluator::anyFound(const Matchers& i_matchers,
                               const LogLine& i_line) {
  // A condition on a field the line leaves empty does not match.
  return (!i_line.tag.empty() && i_matchers.tag.matchesAny(i_line.tag)) ||
         (!i_line.message.empty() &&
          i_matchers.message.matchesAny(i_line.message));
}

}  // namespace iv::logcat
