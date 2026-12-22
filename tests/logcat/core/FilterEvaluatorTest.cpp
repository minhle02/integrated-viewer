#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/LogLineReconstructor.h"

namespace iv::logcat {
namespace {

// The letter of each level, by its number.
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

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
                 .levelText = LEVEL_LETTERS.substr(i_level, 1U),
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

Predicate lineIs(const std::string& i_pattern) {
  Predicate predicate;
  predicate.line = TextMatch{i_pattern, false};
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

// The evaluator of one layer.
FilterEvaluator evaluatorOf(const std::vector<Filter>& i_layer) {
  auto evaluator = FilterEvaluator::create(i_layer);
  REQUIRE(evaluator.has_value());
  return std::move(*evaluator);
}

TEST_CASE("Filters: without any, every line is shown") {
  FilterEvaluator evaluator = evaluatorOf({});

  CHECK(evaluator.isVisible(lineOf("Tag", "message")));
}

// A line that is not logcat, as LogLineParser::read gives it.
LogLine markerLine() {
  constexpr std::string_view TEXT = "--------- beginning of crash";
  LogLine line;
  line.message = TEXT;
  line.text = TEXT;
  return line;
}

// Whether one layer of these filters shows the line.
bool visible(const std::vector<Filter>& i_layer, const LogLine& i_line) {
  FilterEvaluator evaluator = evaluatorOf(i_layer);
  return evaluator.isVisible(i_line);
}

TEST_CASE("Filters: a line that is not logcat matches only on its message") {
  const LogLine marker = markerLine();

  CHECK(visible({}, marker));
  CHECK(visible({positive(1U, messageIs("crash"))}, marker));
  CHECK(visible({positive(1U, lineIs("^-+ beginning"))}, marker));
  CHECK_FALSE(visible({positive(1U, tagIs("."))}, marker));
  CHECK_FALSE(visible({positive(1U, pidIs("."))}, marker));
  CHECK_FALSE(visible({positive(1U, tidIs("."))}, marker));
  Predicate warnings;
  warnings.levels = static_cast<LevelMask>(1U << LOG_LEVEL_WARNING);
  CHECK_FALSE(visible({positive(1U, warnings)}, marker));
  // A negative filter on a field it does not have leaves it.
  CHECK(visible({negative(1U, tagIs("."))}, marker));
  CHECK_FALSE(visible({negative(1U, messageIs("crash"))}, marker));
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

TEST_CASE("Filters: color filters do not change which lines are shown") {
  FilterEvaluator evaluator = evaluatorOf(
      {positive(1U, messageIs("error")), color(2U, messageIs("disk"))});

  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "disk")));
  CHECK(evaluator.isVisible(lineOf("Tag", "error")));
}

TEST_CASE("Filters: a color filter alone shows every line") {
  FilterEvaluator evaluator = evaluatorOf({color(1U, messageIs("disk"))});

  CHECK(evaluator.isVisible(lineOf("Tag", "disk")));
  CHECK(evaluator.isVisible(lineOf("Tag", "error")));
}

TEST_CASE("Filters: the pattern of a color filter is not checked") {
  const std::vector<Filter> layer{color(1U, messageIs("(")),
                                  positive(2U, messageIs("ok"))};

  const auto evaluator = FilterEvaluator::create(layer);

  REQUIRE(evaluator.has_value());
}

TEST_CASE("Filters: disabled filters take no part") {
  std::vector<Filter> filters{
      positive(1U, messageIs("wanted")), negative(2U, messageIs("unwanted")),
      color(3U, messageIs("wanted")), positive(4U, messageIs("("))};
  for (Filter& filter : filters) {
    filter.enabled = false;
  }
  FilterEvaluator evaluator = evaluatorOf(filters);

  CHECK(evaluator.isVisible(lineOf("Tag", "unwanted")));
}

TEST_CASE("Filters: a layer of one filter is as narrow as its conditions") {
  // As the quick filter is: one positive filter with several conditions.
  Predicate quick;
  quick.pid = TextMatch{"^100$", false};
  quick.message = TextMatch{"DISK", true};
  FilterEvaluator evaluator = evaluatorOf({positive(1U, quick)});

  CHECK(evaluator.isVisible(lineOf("Tag", "disk error")));
  CHECK(evaluator.isVisible(lineOf("Tag", "disk fine")));
  CHECK_FALSE(evaluator.isVisible(lineOf("Tag", "net error")));  // message
  CHECK_FALSE(evaluator.isVisible(
      lineOf("Tag", "disk error", LOG_LEVEL_INFO, "9")));  // pid
}

TEST_CASE("Filters: a line pattern is found in the search line") {
  const std::string_view text = "11-29 09:21:04.103  100  101 I Tag: message";
  const auto line = [text](const LogLevel i_level = LOG_LEVEL_INFO) {
    return lineOf("Tag", "message", i_level, "100", "101", text);
  };
  // Alone it is a plain filter. With a level it is not.
  const LevelMask levels = GENERATE(LevelMask{0U}, LevelMask{0xFFU});
  CAPTURE(levels);
  const auto evaluatorFor = [levels](const std::string& i_pattern) {
    Predicate when = lineIs(i_pattern);
    when.levels = levels;
    return evaluatorOf({positive(1U, when)});
  };

  // Across fields, joined by one space, with ':' after the tag, and from the
  // start of the row.
  FilterEvaluator across = evaluatorFor("101 I Tag: mess");
  CHECK(across.isVisible(line()));
  FilterEvaluator start = evaluatorFor("^11-29 09:21:04.103 100 101");
  CHECK(start.isVisible(line()));
  FilterEvaluator end = evaluatorFor("age$");
  CHECK(end.isVisible(line()));
  FilterEvaluator tagEnd = evaluatorFor("Tag:");
  CHECK(tagEnd.isVisible(line()));
  // Not the row without the ':', and not the line as written: no padding.
  FilterEvaluator noColon = evaluatorFor("Tag mess");
  CHECK_FALSE(noColon.isVisible(line()));
  FilterEvaluator padded = evaluatorFor("  100");
  CHECK_FALSE(padded.isVisible(line()));
  // Built from the fields, not the text.
  CHECK_FALSE(across.isVisible(
      lineOf("Tag", "message", LOG_LEVEL_INFO, "100", "102", text)));

  const Predicate negated = lineIs("I Tag");
  FilterEvaluator hides = evaluatorOf({negative(1U, negated)});
  CHECK_FALSE(hides.isVisible(line()));
}

TEST_CASE("Filters: a filter without conditions matches every line") {
  FilterEvaluator hidesAll = evaluatorOf({negative(1U, Predicate{})});

  CHECK_FALSE(hidesAll.isVisible(lineOf("Tag", "message")));
  CHECK_FALSE(hidesAll.isVisible(lineOf("", "")));
}

TEST_CASE("Filters: a repeated id is rejected, also on a disabled filter") {
  Filter second = negative(7U, messageIs("b"));
  second.enabled = false;

  const std::vector<Filter> layer{positive(7U, messageIs("a")), second};

  const auto evaluator = FilterEvaluator::create(layer);

  REQUIRE_FALSE(evaluator.has_value());
  CHECK(evaluator.error().filterId == std::optional<FilterId>(7U));
  CHECK(evaluator.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
}

TEST_CASE("Filters: an invalid pattern is reported with its filter") {
  // In a tag, a message and a whole line.
  const uint32_t where = GENERATE(0U, 1U, 2U);
  CAPTURE(where);
  std::vector<Filter> filters{positive(1U, messageIs("fine")),
                              negative(2U, tagIs("ok"))};
  const TextMatch invalid{"(", false};
  if (where == 0U) {
    filters[1].when.tag = invalid;
  } else if (where == 1U) {
    filters[0].when.message = invalid;
  } else {
    filters[1].when.tag.reset();
    filters[1].when.line = invalid;
  }
  const std::optional<FilterId> expected[] = {2U, 1U, 2U};

  const auto evaluator = FilterEvaluator::create(filters);

  REQUIRE_FALSE(evaluator.has_value());
  CHECK(evaluator.error().filterId == expected[where]);
  CHECK(evaluator.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
}

// The rules again, written the plainest way: each condition by itself.
class Reference {
 public:
  static std::string shown(const LogLine& i_line) {
    std::string row;
    LogLineReconstructor::build(i_line, row);
    return row;
  }

  static bool matches(const Predicate& i_when, const LogLine& i_line) {
    return (i_when.levels == 0U ||
            (i_when.levels & (1U << i_line.level)) != 0U) &&
           found(i_when.pid, i_line.pid) && found(i_when.tid, i_line.tid) &&
           found(i_when.tag, i_line.tag) &&
           found(i_when.message, i_line.message) &&
           found(i_when.line, shown(i_line));
  }

  // Whether one layer lets the line through.
  static bool isVisible(const std::vector<Filter>& i_layer,
                        const LogLine& i_line) {
    bool anyPositive = false;
    bool positiveMatched = false;
    for (const Filter& filter : i_layer) {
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
    return !anyPositive || positiveMatched;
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
    if (number(5U) == 0U) {
      when.line = TextMatch{patterns[number(8U)], number(2U) == 0U};
    }
    return when;
  }

  // One layer: any number of filters of any kind.
  std::vector<Filter> filters() {
    std::vector<Filter> layer;
    const uint32_t count = number(8U);
    layer.reserve(count);
    for (uint32_t id = 0U; id < count; ++id) {
      layer.push_back(Filter{id, static_cast<FilterKind>(number(3U)),
                             number(5U) != 0U, predicate()});
    }
    return layer;
  }

  // A layer as the quick filter makes it: none, or one positive filter.
  std::vector<Filter> single() {
    if (number(3U) == 0U) {
      return {};
    }
    return {Filter{0U, FILTER_KIND_POSITIVE, true, predicate()}};
  }

  uint32_t number(const uint32_t i_below) {
    return static_cast<uint32_t>(m_engine()) % i_below;
  }

 private:
  std::mt19937 m_engine;
};

TEST_CASE("Filters: random layers agree with the plain reading of the rules") {
  const uint32_t seed = GENERATE(range(0U, 300U));
  CAPTURE(seed);
  Random random(seed);
  // The list, the quick filter and the search, each as a layer of its own.
  const std::vector<Filter> layers[] = {random.filters(), random.single(),
                                        random.single()};
  FilterEvaluator evaluators[] = {
      evaluatorOf(layers[0]), evaluatorOf(layers[1]), evaluatorOf(layers[2])};

  for (uint32_t index = 0U; index < 60U; ++index) {
    const std::string tag = random.word();
    const std::string message = random.word() + " " + random.word();
    const std::string text = std::format("11-29 {}: {}", tag, message);
    const LogLine line = lineOf(
        tag, index % 7U == 0U ? std::string_view{} : std::string_view{message},
        static_cast<LogLevel>(1U + random.number(7U)), random.id(), random.id(),
        text);
    CAPTURE(index, tag, line.message);

    for (size_t layer = 0U; layer < 3U; ++layer) {
      CAPTURE(layer);
      CHECK(evaluators[layer].isVisible(line) ==
            Reference::isVisible(layers[layer], line));
    }
  }
}

TEST_CASE("Filters: a layer may pass nothing of a block, by its levels") {
  const auto levelBit = [](const LogLevel i_level) {
    return static_cast<LevelMask>(1U << i_level);
  };
  const auto on = [](const LevelMask i_levels) {
    Predicate when;
    when.levels = i_levels;
    return when;
  };
  const BlockSummary block{static_cast<LevelMask>(levelBit(LOG_LEVEL_DEBUG) |
                                                  levelBit(LOG_LEVEL_UNKNOWN))};
  const auto mayPass = [&block](const std::vector<Filter>& i_layer) {
    return FilterEvaluator::mayPass(i_layer, block);
  };
  const Filter errors = positive(1U, on(levelBit(LOG_LEVEL_ERROR)));
  const Filter debugs = positive(2U, on(levelBit(LOG_LEVEL_DEBUG)));

  // Every positive filter is on levels the block has none of.
  CHECK_FALSE(mayPass({errors}));
  CHECK_FALSE(mayPass({errors, positive(3U, on(levelBit(LOG_LEVEL_FATAL) |
                                               levelBit(LOG_LEVEL_INFO)))}));
  // One level the block has, a filter on no level, or none that is positive:
  // some line may pass.
  CHECK(mayPass({debugs}));
  CHECK(mayPass({errors, debugs}));
  CHECK(mayPass({positive(1U, on(0U))}));
  CHECK(mayPass({}));
  // A line that is not logcat has the level unknown, which counts as a level.
  CHECK(mayPass({positive(1U, on(levelBit(LOG_LEVEL_UNKNOWN)))}));

  // Filters that are off, or colors, or negative, are not the ones that let
  // lines through.
  Filter off = debugs;
  off.enabled = false;
  const Filter marks = color(4U, on(levelBit(LOG_LEVEL_DEBUG)));
  const Filter hides = negative(5U, on(levelBit(LOG_LEVEL_DEBUG)));
  CHECK(mayPass({off}));
  CHECK(mayPass({marks, hides}));
  // They do not make a positive one possible either.
  CHECK_FALSE(mayPass({errors, off, marks, hides}));
}

TEST_CASE("Filters: no line of a block that may not pass is shown") {
  uint32_t ruledOut = 0U;
  for (uint32_t seed = 0U; seed < 1000U; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const std::vector<Filter> layer =
        seed % 2U == 0U ? random.filters() : random.single();
    FilterEvaluator evaluator = evaluatorOf(layer);
    // Few lines, so that a block often lacks the levels asked for.
    BlockSummary summary;
    bool shown = false;
    for (uint32_t index = 0U; index < 3U; ++index) {
      const std::string tag = random.word();
      const std::string message = random.word();
      const auto level = static_cast<LogLevel>(1U + random.number(7U));
      const LogLine line =
          lineOf(tag, message, level, random.id(), random.id(), message);
      summary.levels = static_cast<LevelMask>(summary.levels | (1U << level));
      shown = evaluator.isVisible(line) || shown;
    }
    const bool may = FilterEvaluator::mayPass(layer, summary);
    ruledOut += may ? 0U : 1U;
    CHECK((may || !shown));
  }
  // Or the check above said nothing.
  CHECK(ruledOut > 0U);
}

}  // namespace
}  // namespace iv::logcat
