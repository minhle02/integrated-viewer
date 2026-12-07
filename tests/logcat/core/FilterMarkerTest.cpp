#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/logcat/core/FilterMarker.h"

namespace iv::logcat {
namespace {

LogLine lineOf(const std::string_view i_tag, const std::string_view i_message,
               const LogLevel i_level = LOG_LEVEL_INFO,
               const std::string_view i_pid = "100",
               const std::string_view i_tid = "101",
               const std::string_view i_text = {}) {
  return LogLine{.date = "11-29",
                 .clockTime = "09:21:04.103",
                 .pid = i_pid,
                 .tid = i_tid,
                 .level = i_level,
                 .levelText = {},  // filters use the level itself
                 .tag = i_tag,
                 .message = i_message,
                 .text = i_text};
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

FilterMarker markerOf(const std::vector<Filter>& i_filters) {
  auto marker = FilterMarker::create(i_filters);
  REQUIRE(marker.has_value());
  return std::move(*marker);
}

using Ids = std::vector<FilterId>;

TEST_CASE("FilterMarker: a line pattern is found in the whole line") {
  Predicate when;
  when.line = TextMatch{"101 I Tag: mess", false};
  FilterMarker marker = markerOf({positive(1U, when)});
  const std::string_view text = "11-29 09:21:04.103  100  101 I Tag: message";

  CHECK(marker.matching(lineOf("Tag", "message", LOG_LEVEL_INFO, "100", "101",
                               text)) == Ids{1U});
  CHECK(marker.matching(lineOf("Tag", "message")).empty());
}

TEST_CASE("FilterMarker: without any filter nothing matches") {
  FilterMarker marker = markerOf({});

  CHECK(marker.matching(lineOf("Tag", "message")).empty());
}

TEST_CASE("FilterMarker: all conditions of a filter must match") {
  Predicate when;
  when.levels = (1U << LOG_LEVEL_WARNING) | (1U << LOG_LEVEL_ERROR);
  when.pid = TextMatch{"^(7|100)$", false};
  when.tid = TextMatch{"^101$", false};
  when.tag = TextMatch{"Net", false};
  when.message = TextMatch{"lost", false};
  FilterMarker marker = markerOf({color(1U, when)});

  CHECK(marker.matching(lineOf("Network", "link lost", LOG_LEVEL_ERROR)) ==
        Ids{1U});
  CHECK(marker.matching(
            lineOf("Network", "link lost", LOG_LEVEL_WARNING, "7")) == Ids{1U});
  // Each of these fails one condition.
  CHECK(
      marker.matching(lineOf("Network", "link lost", LOG_LEVEL_INFO)).empty());
  CHECK(marker.matching(lineOf("Network", "link lost", LOG_LEVEL_ERROR, "8"))
            .empty());
  CHECK(
      marker
          .matching(lineOf("Network", "link lost", LOG_LEVEL_ERROR, "100", "1"))
          .empty());
  CHECK(marker.matching(lineOf("Audio", "link lost", LOG_LEVEL_ERROR)).empty());
  CHECK(marker.matching(lineOf("Network", "link found", LOG_LEVEL_ERROR))
            .empty());
}

TEST_CASE("FilterMarker: a condition on an empty field does not match") {
  const char* const pattern = GENERATE("^$", ".*", "");
  CAPTURE(pattern);
  FilterMarker byTag = markerOf({color(1U, tagIs(pattern))});
  FilterMarker byMessage = markerOf({color(1U, messageIs(pattern))});
  FilterMarker byPid = markerOf({color(1U, pidIs(pattern))});
  FilterMarker byTid = markerOf({color(1U, tidIs(pattern))});

  CHECK(byTag.matching(lineOf("", "message")).empty());
  CHECK(byMessage.matching(lineOf("Tag", "")).empty());
  CHECK(byPid.matching(lineOf("Tag", "message", LOG_LEVEL_INFO, "")).empty());
  CHECK(byTid.matching(lineOf("Tag", "message", LOG_LEVEL_INFO, "100", ""))
            .empty());
}

TEST_CASE("FilterMarker: every matching filter is listed, in the given order") {
  FilterMarker marker =
      markerOf({positive(5U, messageIs("disk")), color(2U, messageIs("error")),
                negative(7U, messageIs("noise")),
                positive(3U, messageIs("error")), color(9U, tagIs("Net"))});

  // In the order of the filters, whatever their kind or id.
  CHECK(marker.matching(lineOf("Net", "disk error")) == Ids{5U, 2U, 3U, 9U});
  CHECK(marker.matching(lineOf("Tag", "error")) == Ids{2U, 3U});
  CHECK(marker.matching(lineOf("Tag", "fine")).empty());
  // The kind does not matter: a negative filter is listed too.
  CHECK(marker.matching(lineOf("Tag", "noise")) == Ids{7U});
}

TEST_CASE("FilterMarker: a filter without conditions matches every line") {
  FilterMarker marker = markerOf({color(1U, Predicate{})});

  CHECK(marker.matching(lineOf("Tag", "message")) == Ids{1U});
  CHECK(marker.matching(lineOf("", "")) == Ids{1U});
}

TEST_CASE("FilterMarker: one marker serves any number of lines") {
  FilterMarker marker =
      markerOf({color(1U, messageIs("disk")), color(2U, tagIs("Net"))});

  CHECK(marker.matching(lineOf("Net", "disk")) == Ids{1U, 2U});
  CHECK(marker.matching(lineOf("Tag", "fine")).empty());
  CHECK(marker.matching(lineOf("Tag", "disk")) == Ids{1U});
  CHECK(marker.matching(lineOf("Net", "fine")) == Ids{2U});
}

TEST_CASE("FilterMarker: disabled filters take no part") {
  std::vector<Filter> filters{
      positive(1U, messageIs("wanted")), negative(2U, messageIs("wanted")),
      color(3U, messageIs("wanted")), positive(4U, messageIs("("))};
  for (Filter& filter : filters) {
    filter.enabled = false;
  }
  FilterMarker marker = markerOf(filters);

  CHECK(marker.matching(lineOf("Tag", "wanted")).empty());
}

TEST_CASE("FilterMarker: an invalid pattern is reported with its filter") {
  // In a tag, a message and a color filter.
  const uint32_t where = GENERATE(0U, 1U, 2U);
  CAPTURE(where);
  std::vector<Filter> filters{positive(1U, messageIs("fine")),
                              negative(2U, tagIs("ok")),
                              color(3U, messageIs("ok"))};
  const TextMatch invalid{"(", false};
  if (where == 0U) {
    filters[1].when.tag = invalid;
  } else if (where == 1U) {
    filters[0].when.message = invalid;
  } else {
    filters[2].when.message = invalid;
  }
  const FilterId expected[] = {2U, 1U, 3U};

  const auto marker = FilterMarker::create(filters);

  REQUIRE_FALSE(marker.has_value());
  CHECK(marker.error().filterId == std::optional<FilterId>(expected[where]));
  CHECK(marker.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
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

  static Ids matching(const std::vector<Filter>& i_filters,
                      const LogLine& i_line) {
    Ids ids;
    for (const Filter& filter : i_filters) {
      if (filter.enabled && matches(filter.when, i_line)) {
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

  std::vector<Filter> filters() {
    std::vector<Filter> filters;
    const uint32_t count = number(8U);
    filters.reserve(count);
    for (uint32_t id = 0U; id < count; ++id) {
      filters.push_back(Filter{id, static_cast<FilterKind>(number(3U)),
                               number(5U) != 0U, predicate()});
    }
    return filters;
  }

  uint32_t number(const uint32_t i_below) {
    return static_cast<uint32_t>(m_engine()) % i_below;
  }

 private:
  std::mt19937 m_engine;
};

TEST_CASE(
    "FilterMarker: random sets agree with the plain reading of the rules") {
  const uint32_t seed = GENERATE(range(0U, 300U));
  CAPTURE(seed);
  Random random(seed);
  const std::vector<Filter> filters = random.filters();
  FilterMarker marker = markerOf(filters);

  for (uint32_t index = 0U; index < 60U; ++index) {
    const std::string tag = random.word();
    const std::string message = random.word() + " " + random.word();
    const LogLine line = lineOf(
        tag, index % 7U == 0U ? std::string_view{} : std::string_view{message},
        static_cast<LogLevel>(1U + random.number(7U)), random.id(),
        random.id());
    CAPTURE(index, tag, line.message);

    CHECK(marker.matching(line) == Reference::matching(filters, line));
  }
}

}  // namespace
}  // namespace iv::logcat
