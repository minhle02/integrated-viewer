#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "iv/logcat/core/FilterEvaluator.h"

namespace iv::logcat {
namespace {

LogLine lineOf(const std::string_view i_tag, const std::string_view i_message,
               const LogLevel i_level = LOG_LEVEL_INFO,
               const std::string_view i_pid = "100",
               const std::string_view i_tid = "101") {
  return LogLine{.time = "11-29 09:21:04.103",
                 .pid = i_pid,
                 .tid = i_tid,
                 .level = i_level,
                 .levelText = {},  // filters use the level itself
                 .tag = i_tag,
                 .message = i_message};
}

Predicate messageIs(const std::string& i_pattern) {
  Predicate predicate;
  predicate.message = TextMatch{i_pattern, false};
  return predicate;
}

Predicate tagIs(const std::string& i_pattern) {
  Predicate predicate;
  predicate.tag = TextMatch{i_pattern, false};
  return predicate;
}

Predicate pidIs(const std::string& i_pattern) {
  Predicate predicate;
  predicate.pid = TextMatch{i_pattern, false};
  return predicate;
}

Predicate tidIs(const std::string& i_pattern) {
  Predicate predicate;
  predicate.tid = TextMatch{i_pattern, false};
  return predicate;
}

Filter positive(const FilterId i_id, Predicate i_when) {
  return Filter{i_id, FILTER_KIND_POSITIVE, true, std::move(i_when)};
}
Filter negative(const FilterId i_id, Predicate i_when) {
  return Filter{i_id, FILTER_KIND_NEGATIVE, true, std::move(i_when)};
}
Filter color(const FilterId i_id, Predicate i_when) {
  return Filter{i_id, FILTER_KIND_COLOR, true, std::move(i_when)};
}

FilterEvaluator evaluatorOf(const FilterSet& i_filters) {
  auto evaluator = FilterEvaluator::create(i_filters);
  REQUIRE(evaluator.has_value());
  return std::move(*evaluator);
}

FilterEvaluator evaluatorOf(std::vector<Filter> i_filters) {
  return evaluatorOf(FilterSet{std::move(i_filters), {}});
}

using Ids = std::vector<FilterId>;

TEST_CASE("Filters: without any, every line is shown and nothing matches") {
  FilterEvaluator evaluator = evaluatorOf(FilterSet{});
  const LogLine line = lineOf("Tag", "message");

  CHECK(evaluator.isVisible(line));
  CHECK(evaluator.matchingFilters(line).empty());
}

TEST_CASE("Filters: all conditions of a filter must match") {
  Predicate when;
  when.levels = (1U << LOG_LEVEL_WARNING) | (1U << LOG_LEVEL_ERROR);
  when.pid = TextMatch{"^(7|100)$", false};
  when.tid = TextMatch{"^101$", false};
  when.tag = TextMatch{"Net", false};
  when.message = TextMatch{"lost", false};
  FilterEvaluator evaluator = evaluatorOf({positive(1U, when)});

  CHECK(evaluator.isVisible(lineOf("Network", "link lost", LOG_LEVEL_ERROR)));
  CHECK(evaluator.isVisible(
      lineOf("Network", "link lost", LOG_LEVEL_WARNING, "7")));
  // Each of these fails one condition.
  CHECK_FALSE(
      evaluator.isVisible(lineOf("Network", "link lost", LOG_LEVEL_INFO)));
  CHECK_FALSE(
      evaluator.isVisible(lineOf("Network", "link lost", LOG_LEVEL_FATAL)));
  CHECK_FALSE(evaluator.isVisible(
      lineOf("Network", "link lost", LOG_LEVEL_ERROR, "8")));
  CHECK_FALSE(evaluator.isVisible(
      lineOf("Network", "link lost", LOG_LEVEL_ERROR, "100", "1")));
  CHECK_FALSE(
      evaluator.isVisible(lineOf("Audio", "link lost", LOG_LEVEL_ERROR)));
  CHECK_FALSE(
      evaluator.isVisible(lineOf("Network", "link found", LOG_LEVEL_ERROR)));
}

TEST_CASE("Filters: a pid or tid pattern is found anywhere in the number") {
  // Alone it is a plain filter. With a level it is not.
  const LevelMask levels = GENERATE(LevelMask{0U}, LevelMask{0xFFU});
  const bool onPid = GENERATE(true, false);
  CAPTURE(levels, onPid);
  const auto evaluatorFor = [levels, onPid](const std::string& i_pattern) {
    Predicate when;
    when.levels = levels;
    (onPid ? when.pid : when.tid) = TextMatch{i_pattern, false};
    return evaluatorOf({positive(1U, when)});
  };
  const auto line = [onPid](const std::string_view i_number) {
    return lineOf("Tag", "message", LOG_LEVEL_INFO, onPid ? i_number : "5",
                  onPid ? "5" : i_number);
  };

  FilterEvaluator loose = evaluatorFor("12");
  CHECK(loose.isVisible(line("12")));
  CHECK(loose.isVisible(line("1277")));
  CHECK(loose.isVisible(line("312")));
  CHECK_FALSE(loose.isVisible(line("21")));

  FilterEvaluator exact = evaluatorFor("^12$");
  CHECK(exact.isVisible(line("12")));
  CHECK_FALSE(exact.isVisible(line("1277")));
  CHECK_FALSE(exact.isVisible(line("312")));
}

TEST_CASE("Filters: a condition on an empty field does not match") {
  const char* const pattern = GENERATE("^$", ".*", "");
  CAPTURE(pattern);
  FilterEvaluator byTag = evaluatorOf({positive(1U, tagIs(pattern))});
  FilterEvaluator byMessage = evaluatorOf({positive(1U, messageIs(pattern))});
  FilterEvaluator byPid = evaluatorOf({positive(1U, pidIs(pattern))});
  FilterEvaluator byTid = evaluatorOf({positive(1U, tidIs(pattern))});

  CHECK_FALSE(byTag.isVisible(lineOf("", "message")));
  CHECK_FALSE(byMessage.isVisible(lineOf("Tag", "")));
  CHECK_FALSE(byPid.isVisible(lineOf("Tag", "message", LOG_LEVEL_INFO, "")));
  CHECK_FALSE(
      byTid.isVisible(lineOf("Tag", "message", LOG_LEVEL_INFO, "100", "")));
}

TEST_CASE("Filters: any matching negative filter hides a line") {
  FilterEvaluator evaluator = evaluatorOf(
      {negative(1U, messageIs("noise")), negative(2U, tagIs("Chatty"))});

  CHECK(evaluator.isVisible(lineOf("Tag", "signal")));
  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "noise")));
  CHECK_FALSE(evaluator.isVisible(lineOf("Chatty", "signal")));
}

TEST_CASE("Filters: with positive filters, a line must match one") {
  FilterEvaluator evaluator = evaluatorOf(
      {positive(1U, messageIs("error")), positive(2U, tagIs("Net"))});

  CHECK(evaluator.isVisible(lineOf("Tag", "an error")));
  CHECK(evaluator.isVisible(lineOf("Net", "fine")));
  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "fine")));
}

TEST_CASE("Filters: negative filters win over positive ones") {
  FilterEvaluator evaluator = evaluatorOf(
      {positive(1U, messageIs("error")), negative(2U, tagIs("Chatty"))});

  CHECK(evaluator.isVisible(lineOf("Tag", "error")));
  CHECK_FALSE(evaluator.isVisible(lineOf("Chatty", "error")));
}

TEST_CASE("Filters: every matching color and positive filter is listed") {
  FilterEvaluator evaluator = evaluatorOf(
      {positive(5U, messageIs("disk")), color(2U, messageIs("error")),
       negative(7U, messageIs("noise")), positive(3U, messageIs("error")),
       color(9U, tagIs("Net"))});

  // In the order of the set, whatever their kind or id.
  CHECK(evaluator.matchingFilters(lineOf("Net", "disk error")) ==
        Ids{5U, 2U, 3U, 9U});
  CHECK(evaluator.matchingFilters(lineOf("Tag", "error")) == Ids{2U, 3U});
  CHECK(evaluator.matchingFilters(lineOf("Tag", "fine")).empty());
  // Negative filters only hide.
  CHECK(evaluator.matchingFilters(lineOf("Tag", "noise")).empty());
}

TEST_CASE("Filters: color filters do not change which lines are shown") {
  FilterEvaluator evaluator = evaluatorOf(
      {positive(1U, messageIs("error")), color(2U, messageIs("disk"))});

  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "disk")));
  CHECK(evaluator.isVisible(lineOf("Tag", "error")));
}

TEST_CASE("Filters: disabled filters take no part") {
  std::vector<Filter> filters{
      positive(1U, messageIs("wanted")), negative(2U, messageIs("unwanted")),
      color(3U, messageIs("wanted")), positive(4U, messageIs("("))};
  for (Filter& filter : filters) {
    filter.enabled = false;
  }
  FilterEvaluator evaluator = evaluatorOf(std::move(filters));
  const LogLine line = lineOf("Tag", "unwanted");

  CHECK(evaluator.isVisible(line));
  CHECK(evaluator.matchingFilters(line).empty());
}

TEST_CASE("Filters: the quick filter narrows what the others show") {
  Predicate quick;
  quick.pid = TextMatch{"^100$", false};
  quick.message = TextMatch{"DISK", true};
  FilterEvaluator evaluator =
      evaluatorOf(FilterSet{{positive(1U, messageIs("error"))}, quick});

  CHECK(evaluator.isVisible(lineOf("Tag", "disk error")));
  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "disk fine")));  // positive
  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "net error")));  // message
  CHECK_FALSE(evaluator.isVisible(
      lineOf("Tag", "disk error", LOG_LEVEL_INFO, "9")));  // pid
}

TEST_CASE("Filters: a filter without conditions matches every line") {
  FilterEvaluator hidesAll = evaluatorOf({negative(1U, Predicate{})});

  CHECK_FALSE(hidesAll.isVisible(lineOf("Tag", "message")));
  CHECK_FALSE(hidesAll.isVisible(lineOf("", "")));
}

TEST_CASE("Filters: a repeated id is rejected, also on a disabled filter") {
  Filter second = negative(7U, messageIs("b"));
  second.enabled = false;

  const auto evaluator = FilterEvaluator::create(
      FilterSet{{positive(7U, messageIs("a")), second}, {}});

  REQUIRE_FALSE(evaluator.has_value());
  CHECK(evaluator.error().filterId == std::optional<FilterId>(7U));
  CHECK(evaluator.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
}

TEST_CASE("Filters: an invalid pattern is reported with its filter") {
  // In a tag, a message, a color filter and the quick filter.
  const uint32_t where = GENERATE(0U, 1U, 2U, 3U);
  CAPTURE(where);
  FilterSet filters{{positive(1U, messageIs("fine")), negative(2U, tagIs("ok")),
                     color(3U, messageIs("ok"))},
                    {}};
  const TextMatch invalid{"(", false};
  if (where == 0U) {
    filters.filters[1].when.tag = invalid;
  } else if (where == 1U) {
    filters.filters[0].when.message = invalid;
  } else if (where == 2U) {
    filters.filters[2].when.message = invalid;
  } else {
    filters.quick = messageIs("(");
  }
  const std::optional<FilterId> expected[] = {2U, 1U, 3U, std::nullopt};

  const auto evaluator = FilterEvaluator::create(filters);

  REQUIRE_FALSE(evaluator.has_value());
  CHECK(evaluator.error().filterId == expected[where]);
  CHECK(evaluator.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
}

// The rules again, written the plainest way: each condition by itself.
class Reference {
 public:
  static bool matches(const Predicate& i_when, const LogLine& i_line) {
    return (i_when.levels == 0U ||
            (i_when.levels & (1U << i_line.level)) != 0U) &&
           found(i_when.pid, i_line.pid) && found(i_when.tid, i_line.tid) &&
           found(i_when.tag, i_line.tag) &&
           found(i_when.message, i_line.message);
  }

  static bool isVisible(const FilterSet& i_set, const LogLine& i_line) {
    bool anyPositive = false;
    bool positiveMatched = false;
    for (const Filter& filter : i_set.filters) {
      if (!filter.enabled || filter.kind == FILTER_KIND_COLOR) {
        continue;
      }
      const bool matched = matches(filter.when, i_line);
      if (filter.kind == FILTER_KIND_NEGATIVE && matched) {
        return false;
      }
      if (filter.kind == FILTER_KIND_POSITIVE) {
        anyPositive = true;
        positiveMatched = positiveMatched || matched;
      }
    }
    return (!anyPositive || positiveMatched) && matches(i_set.quick, i_line);
  }

  static Ids matchingFilters(const FilterSet& i_set, const LogLine& i_line) {
    Ids ids;
    for (const Filter& filter : i_set.filters) {
      if (filter.enabled && filter.kind != FILTER_KIND_NEGATIVE &&
          matches(filter.when, i_line)) {
        ids.push_back(filter.id);
      }
    }
    return ids;
  }

 private:
  static bool found(const std::optional<TextMatch>& i_match,
                    const std::string_view i_text) {
    if (!i_match) {
      return true;
    }
    const auto matcher = TextMatcher::create(std::vector<TextMatch>{*i_match});
    return !i_text.empty() && matcher && matcher->matchesAny(i_text);
  }
};

// Filters and lines made of few values, so that matches are common.
class Random {
 public:
  explicit Random(const uint32_t i_seed) : m_engine(i_seed) {}

  std::string word() {
    static const char* const words[] = {"",     "disk",  "net",   "Error",
                                        "lost", "retry", "audio", "ok 42"};
    return words[number(8U)];
  }

  std::string_view id() {
    static const char* const ids[] = {"1", "12", "312"};
    return ids[number(3U)];
  }

  Predicate predicate() {
    static const char* const patterns[] = {"disk", "net|lost", "error", "^re",
                                           "\\d+", "y$",       "a.d",   "o"};
    Predicate when;
    if (number(4U) == 0U) {
      when.levels = static_cast<LevelMask>(number(256U));
    }
    static const char* const idPatterns[] = {"1", "^12$", "2$", "^3"};
    if (number(6U) == 0U) {
      when.pid = TextMatch{idPatterns[number(4U)], false};
    }
    if (number(8U) == 0U) {
      when.tid = TextMatch{idPatterns[number(4U)], false};
    }
    if (number(3U) == 0U) {
      when.tag = TextMatch{patterns[number(8U)], number(2U) == 0U};
    }
    if (number(2U) == 0U) {
      when.message = TextMatch{patterns[number(8U)], number(2U) == 0U};
    }
    return when;
  }

  FilterSet filters() {
    FilterSet set;
    const uint32_t count = number(8U);
    for (uint32_t id = 0U; id < count; ++id) {
      set.filters.push_back(Filter{id, static_cast<FilterKind>(number(3U)),
                                   number(5U) != 0U, predicate()});
    }
    if (number(3U) == 0U) {
      set.quick = predicate();
    }
    return set;
  }

  uint32_t number(const uint32_t i_below) {
    return static_cast<uint32_t>(m_engine()) % i_below;
  }

 private:
  std::mt19937 m_engine;
};

TEST_CASE("Filters: random sets agree with the plain reading of the rules") {
  const uint32_t seed = GENERATE(range(0U, 300U));
  CAPTURE(seed);
  Random random(seed);
  const FilterSet filters = random.filters();
  FilterEvaluator evaluator = evaluatorOf(filters);

  for (uint32_t index = 0U; index < 60U; ++index) {
    const std::string tag = random.word();
    const std::string message = random.word() + " " + random.word();
    const LogLine line = lineOf(
        tag, index % 7U == 0U ? std::string_view{} : std::string_view{message},
        static_cast<LogLevel>(1U + random.number(7U)), random.id(),
        random.id());
    CAPTURE(index, tag, line.message);

    CHECK(evaluator.isVisible(line) == Reference::isVisible(filters, line));
    CHECK(evaluator.matchingFilters(line) ==
          Reference::matchingFilters(filters, line));
  }
}

}  // namespace
}  // namespace iv::logcat
