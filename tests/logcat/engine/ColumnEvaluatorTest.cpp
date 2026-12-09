// The filters evaluated on the columns of a block give the answers they give
// on its lines: the old way is the oracle.

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "BlockProcessor.h"
#include "LayerSet.h"
#include "ReadBuffer.h"
#include "cache/BlockCodec.h"
#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/LineBits.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::logcat {
namespace {

using Random = std::mt19937;

template <size_t Size>
const char* pick(Random& o_random,
                 const std::array<const char*, Size>& i_pool) {
  return i_pool.at(o_random() % Size);
}

// A block of text with logcat lines of few tags, PIDs and TIDs, lines that are
// not logcat, lines with an empty tag or message, and levels of every kind.
std::string blockText(Random& o_random, const size_t i_lines,
                      const std::string_view i_levels = "VDIWEF",
                      const bool i_ascii = false) {
  constexpr std::array<const char*, 11> TAGS = {
      "Tag0", "Tag1", "Tag2", "Tag3",        "WifiManager", "Cursor",
      "r",    "Gx3",  "",     "Ta\xC5\xBFk", "Caf\xC3\xA9"};
  constexpr std::array<const char*, 5> PIDS = {"12", "2345", "19", "290", "1"};
  constexpr std::array<const char*, 4> TIDS = {"13", "1345", "5", "21"};
  std::string text;
  for (size_t line = 0U; line < i_lines; ++line) {
    const uint32_t kind = o_random() % 14U;
    if (kind == 0U) {
      text += std::format("plain note {} a\n", o_random() % 50U);
    } else if (kind == 1U) {
      text += "--------- beginning of main\n";
    } else if (kind == 2U) {
      text += "\n";
    } else {
      // Messages of words the patterns look for: some in other cases, some with
      // the letters the engine folds beyond ASCII (U+017F and U+212A), and some
      // with other letters beyond it.
      constexpr std::array<const char*, 12> MESSAGES = {
          " message m",     " message m",         " sk m",
          " Sk m",          " \xC5\xBFk m",       " s\xE2\x84\xAA m",
          " caf\xC3\xA9 m", " connect timeout m", " connected  timeout m",
          " foo bar m",     " hello world m",     " MESSAGE m"};
      // The first eight are of ASCII.
      const char* const message =
          o_random() % 8U == 0U
              ? ""
              : MESSAGES.at(o_random() % (i_ascii ? 8U : 12U));
      text += std::format(
          "11-29 {:02}:{:02}:{:02}.{:03} {:>5} {:>5} {} {:<8}:{}{}\n",
          o_random() % 24U, o_random() % 60U, o_random() % 60U,
          o_random() % 1000U, pick(o_random, PIDS), pick(o_random, TIDS),
          i_levels[o_random() % i_levels.size()], pick(o_random, TAGS), message,
          message[0] == '\0' ? 0U : o_random() % 400U);
    }
  }
  return text;
}

// A predicate of some conditions, each from a small set of patterns, which
// find things in different places: inside one field, and across fields.
Predicate randomPredicate(Random& o_random) {
  // Some patterns are found nowhere in the text: "999", "Nothere", "zzzzqq".
  constexpr std::array<const char*, 5> PID = {"1", "^2", "9$", "[0-4]{2}",
                                              "999"};
  constexpr std::array<const char*, 3> TID = {"3", "^1", "5$"};
  constexpr std::array<const char*, 6> TAG = {"Tag1", "g[0-3]", "^Wifi",
                                              "r$",   "x",      "Nothere"};
  // Literals, alternations of up to and of more than a plan takes, patterns
  // that need atoms, patterns that are the engine's only, and some that fold
  // letters beyond ASCII.
  constexpr std::array<const char*, 21> MESSAGE = {"m1",
                                                   "[0-9]{3}",
                                                   "a|z",
                                                   "^m",
                                                   "foo",
                                                   "message",
                                                   "(?i)MESSAGE",
                                                   "\\bm1\\b",
                                                   "m1|m2",
                                                   "m1|m2|m3|m4",
                                                   "mess.ge m",
                                                   "(?i)sk",
                                                   "\xC3\xA9",
                                                   "(?i)k",
                                                   "connect\\w* timeout",
                                                   "hello.+world|foo",
                                                   "\\bfoo\\b|\\bhello\\b",
                                                   "sk|SK",
                                                   "zzzzqq",
                                                   "(?i)ZZZZQQ",
                                                   "zzzz\\w+ qqqq"};
  // Words in a part of the row, across two parts, of digits and of the date,
  // with a space at the start, of patterns that need atoms, and that fold
  // letters beyond ASCII, with a tag that has one.
  constexpr std::array<const char*, 24> LINE = {"W T",
                                                "Tag2 m",
                                                "I 4",
                                                "plain",
                                                "^11-29",
                                                ":.*m1",
                                                "Tag2",
                                                "Tag",
                                                "WifiManager",
                                                "(?i)tag3",
                                                "Tag3 message",
                                                "\\bTag1\\b",
                                                "D Tag0",
                                                "Tag0|Cursor|r",
                                                "Tag0|Cursor|r|Gx3",
                                                "tag[0-9] m",
                                                "connect\\w* timeout",
                                                " m1",
                                                "1",
                                                "11-29",
                                                "(?i)task",
                                                "Caf\xC3\xA9",
                                                "zzzzqq",
                                                "Cursor message"};
  Predicate when;
  const auto maybe = [&o_random](auto& o_field, const auto& i_pool) {
    if (o_random() % 100U < 30U) {
      o_field = TextMatch{pick(o_random, i_pool), o_random() % 2U == 0U};
    }
  };
  if (o_random() % 100U < 35U) {
    when.levels = static_cast<LevelMask>(1U + o_random() % 255U);
  }
  maybe(when.pid, PID);
  maybe(when.tid, TID);
  maybe(when.tag, TAG);
  maybe(when.message, MESSAGE);
  maybe(when.line, LINE);
  return when;
}

std::vector<Filter> randomFilters(Random& o_random, const FilterId i_firstId) {
  std::vector<Filter> filters;
  const size_t count = o_random() % 5U;
  for (size_t index = 0U; index < count; ++index) {
    Filter filter;
    filter.id = i_firstId + static_cast<FilterId>(index);
    filter.kind = static_cast<FilterKind>(o_random() % FILTER_KIND_MAX);
    filter.enabled = o_random() % 6U != 0U;
    filter.when = randomPredicate(o_random);
    filters.push_back(filter);
  }
  return filters;
}

// The block as lines, and as columns with the parts asked for.
struct Decoded {
  BlockCodec codec;
  DecodedBlock lines;
  ColumnBlock columns;
  EncodedBlock encoded;
  size_t lineCount = 0U;
};

void decode(Decoded& o_decoded, const std::string& i_text,
            const ColumnParts* const i_parts) {
  std::vector<LogLine> lines;
  std::vector<uint32_t> lengths;
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const size_t length =
        end == std::string_view::npos ? rest.size() : end + 1U;
    lines.push_back(LogLineParser::read(rest.substr(0U, end)));
    lengths.push_back(static_cast<uint32_t>(length));
    rest.remove_prefix(length);
  }
  o_decoded.lineCount = lines.size();
  auto encoded = o_decoded.codec.encode(lines, lengths, 0U);
  REQUIRE(encoded.has_value());
  o_decoded.encoded = std::move(*encoded);
  REQUIRE(o_decoded.codec.decode(o_decoded.encoded.bytes,
                                 o_decoded.encoded.record, DECODE_ALL,
                                 o_decoded.lines));
  if (i_parts != nullptr) {
    REQUIRE(o_decoded.codec.decodeColumns(o_decoded.encoded.bytes,
                                          o_decoded.encoded.record, *i_parts,
                                          o_decoded.columns));
  }
}

std::optional<std::vector<uint64_t>> randomAlive(Random& o_random,
                                                 const size_t i_lines) {
  if (o_random() % 3U == 0U) {
    return std::nullopt;
  }
  // Most of the lines, or a few: the plans are used for the one and not the
  // other.
  const bool few = o_random() % 3U == 0U;
  std::vector<uint64_t> alive = LineBits::create(i_lines);
  for (size_t line = 0U; line < i_lines; ++line) {
    if (few ? o_random() % 20U == 0U : o_random() % 4U != 0U) {
      LineBits::set(alive, line);
    }
  }
  return alive;
}

ColumnParts partsOf(const ColumnSet& i_needs) {
  ColumnParts parts;
  parts.fields = i_needs.fields;
  parts.messages = i_needs.messages;
  parts.clocks = i_needs.clocks;
  return parts;
}

}  // namespace

TEST_CASE("FilterEvaluator on columns: the answers it gives on lines") {
  const uint32_t seed = GENERATE(range(0U, 60U));
  CAPTURE(seed);
  Random random(seed);
  const std::string text = blockText(random, 250U);
  // Rounds in which some lines pass and some do not, so that the test is not
  // one of filters that do nothing, or hide everything.
  uint32_t telling = 0U;
  // Patterns on the message that were answered by a plan, so that the test is
  // not only of the engine.
  uint64_t byPlans = 0U;
  uint64_t rejected = 0U;
  uint64_t rowsByPlans = 0U;
  for (uint32_t round = 0U; round < 25U; ++round) {
    CAPTURE(round);
    const std::vector<Filter> filters = randomFilters(random, 1U);
    auto oracle = FilterEvaluator::create(filters);
    auto tested = FilterEvaluator::create(filters);
    REQUIRE(oracle.has_value());
    REQUIRE(tested.has_value());

    // Once with every column, and once with those the filters need and no
    // others: what they need is enough.
    Decoded decoded;
    const ColumnParts parts =
        round % 2U == 0U ? ColumnParts::all() : partsOf(tested->needs());
    decode(decoded, text, &parts);
    const auto alive = randomAlive(random, decoded.lineCount);

    std::vector<uint64_t> bits = LineBits::create(decoded.lineCount);
    REQUIRE(tested->evaluate(
        decoded.columns,
        alive ? std::span<const uint64_t>(*alive) : std::span<const uint64_t>{},
        bits));
    for (size_t line = 0U; line < decoded.lineCount; ++line) {
      const bool wanted = !alive || LineBits::test(*alive, line);
      const bool expected =
          wanted && oracle->isVisible(decoded.lines.lines[line]);
      CAPTURE(line, decoded.lines.lines[line].message);
      CHECK(LineBits::test(bits, line) == expected);
    }
    const uint64_t passed = LineBits::count(bits);
    telling += passed > 0U && passed < decoded.lineCount ? 1U : 0U;
    byPlans +=
        tested->messageStats().literals + tested->messageStats().candidates;
    rejected += tested->rejectedBlocks();
    rowsByPlans += tested->rowStats().literals + tested->rowStats().candidates;
  }
  CHECK(telling >= 8U);
  // All the seeds run in one process: the plans are used in many of them.
  static uint64_t byPlansInAll = 0U;
  static uint64_t rejectedInAll = 0U;
  static uint64_t rowsInAll = 0U;
  byPlansInAll += byPlans;
  rejectedInAll += rejected;
  rowsInAll += rowsByPlans;
  if (seed == 59U) {
    CHECK(byPlansInAll >= 100U);
    // Blocks decided without looking at a line, and still the same answers.
    CHECK(rejectedInAll >= 30U);
    // Patterns on the whole row answered without building its rows.
    CHECK(rowsInAll >= 100U);
  }
}

TEST_CASE("FilterEvaluator on columns: a block without a column it needs") {
  Random random(1U);
  Decoded decoded;
  const ColumnParts levelsOnly;
  decode(decoded, blockText(random, 50U), &levelsOnly);
  Predicate when;
  when.tag = TextMatch{"Tag", false};
  const std::vector<Filter> onTag{Filter{1U, FILTER_KIND_POSITIVE, true, when}};
  auto evaluator = FilterEvaluator::create(onTag);
  REQUIRE(evaluator.has_value());
  CHECK(evaluator->needs().fields == std::array<bool, 3>{false, false, true});
  CHECK_FALSE(evaluator->needs().messages);
  std::vector<uint64_t> bits = LineBits::create(decoded.lineCount);
  CHECK_FALSE(evaluator->evaluate(decoded.columns, {}, bits));

  // Filters that are not on, or are colors, need nothing.
  Filter color{2U, FILTER_KIND_COLOR, true, when};
  Filter off{3U, FILTER_KIND_POSITIVE, false, when};
  const std::vector<Filter> idleFilters{color, off};
  auto idle = FilterEvaluator::create(idleFilters);
  REQUIRE(idle.has_value());
  CHECK(idle->needs().fields == std::array<bool, 3>{false, false, false});
  CHECK(idle->evaluate(decoded.columns, {}, bits));
  CHECK(LineBits::count(bits) == decoded.lineCount);
}

namespace {

// A layer set of filters, with each layer's version 1.
LayerSet layersOf(Random& o_random) {
  LayerSet layers;
  layers.filters[LAYER_FILTERS] = randomFilters(o_random, 1U);
  // The quick filter is one positive filter, as it is sent; the search one on
  // the whole line.
  if (o_random() % 3U != 0U) {
    layers.filters[LAYER_QUICK] = {
        Filter{100U, FILTER_KIND_POSITIVE, true, randomPredicate(o_random)}};
  }
  if (o_random() % 3U == 0U) {
    Predicate search;
    search.line = TextMatch{"m1", false};
    layers.filters[LAYER_SEARCH] = {
        Filter{200U, FILTER_KIND_POSITIVE, true, search}};
  }
  layers.versions = {1U, 1U, 1U};
  return layers;
}

void checkSameBits(const LayeredBlock& i_expected, const LayeredBlock& i_got,
                   const Layer i_from) {
  for (uint8_t layer = i_from; layer < LAYER_MAX; ++layer) {
    CAPTURE(static_cast<int>(layer));
    REQUIRE(i_expected.passed[layer] != nullptr);
    REQUIRE(i_got.passed[layer] != nullptr);
    CHECK(*i_got.passed[layer] == *i_expected.passed[layer]);
    CHECK(i_got.counts[layer] == i_expected.counts[layer]);
    CHECK(i_got.versions[layer] == i_expected.versions[layer]);
  }
}

}  // namespace

TEST_CASE("BlockProcessor on columns: the bits of every layer are the same") {
  const uint32_t seed = GENERATE(range(0U, 40U));
  CAPTURE(seed);
  Random random(seed);
  const std::string text = blockText(random, 250U);
  for (uint32_t round = 0U; round < 15U; ++round) {
    CAPTURE(round);
    const LayerSet layers = layersOf(random);
    const Layer from = round % 2U == 0U ? LAYER_FILTERS : LAYER_QUICK;
    const ColumnParts parts = BlockProcessor::columnPartsFor(layers, from);
    Decoded decoded;
    decode(decoded, text, &parts);

    LayeredBlock start = BlockProcessor::index(BlockPosition{}, decoded.lines);
    ReadBuffer oracleBuffer;
    ReadBuffer testedBuffer;
    LayerRules oracleRules = BlockProcessor::rulesOf(layers, 0U);
    LayerRules testedRules = oracleRules;
    REQUIRE(BlockProcessor::compile(layers, LAYER_FILTERS, oracleBuffer,
                                    oracleRules));
    REQUIRE(BlockProcessor::compile(layers, LAYER_FILTERS, testedBuffer,
                                    testedRules));

    if (from > LAYER_FILTERS) {
      // The layers below are known, as in a recheck of the layers above.
      start = BlockProcessor::evaluate(
          start, std::span<const LogLine>(decoded.lines.lines), LAYER_FILTERS,
          oracleRules, layers.versions);
    }
    const LayeredBlock expected = BlockProcessor::evaluate(
        start, std::span<const LogLine>(decoded.lines.lines), from, oracleRules,
        layers.versions);
    const auto got = BlockProcessor::evaluate(start, decoded.columns, from,
                                              testedRules, layers.versions);
    REQUIRE(got.has_value());
    checkSameBits(expected, *got, from);
  }
}

namespace {

Filter positiveOnLevels(const LevelMask i_levels) {
  Predicate when;
  when.levels = i_levels;
  return Filter{1U, FILTER_KIND_POSITIVE, true, when};
}

constexpr LevelMask bit(const LogLevel i_level) {
  return static_cast<LevelMask>(1U << i_level);
}

}  // namespace

TEST_CASE("BlockProcessor: a layer passes nothing by the levels of a block") {
  constexpr uint8_t block = bit(LOG_LEVEL_DEBUG) | bit(LOG_LEVEL_UNKNOWN);
  const auto nothing = [](const std::vector<Filter>& i_layer) {
    return BlockProcessor::passesNothingByLevels(i_layer, block);
  };

  // Every positive filter is on levels the block has none of.
  CHECK(nothing({positiveOnLevels(bit(LOG_LEVEL_ERROR))}));
  CHECK(
      nothing({positiveOnLevels(bit(LOG_LEVEL_ERROR)),
               positiveOnLevels(bit(LOG_LEVEL_FATAL) | bit(LOG_LEVEL_INFO))}));
  // One level the block has, a filter on no level, or none that is positive:
  // some line may pass.
  CHECK_FALSE(nothing({positiveOnLevels(bit(LOG_LEVEL_DEBUG))}));
  CHECK_FALSE(nothing({positiveOnLevels(bit(LOG_LEVEL_ERROR)),
                       positiveOnLevels(bit(LOG_LEVEL_DEBUG))}));
  CHECK_FALSE(nothing({positiveOnLevels(0U)}));
  CHECK_FALSE(nothing({}));
  // A line that is not logcat has the level unknown, which counts as a level.
  CHECK_FALSE(nothing({positiveOnLevels(bit(LOG_LEVEL_UNKNOWN))}));

  // Filters that are off, or colors, or negative, are not the ones that let
  // lines through.
  Filter off = positiveOnLevels(bit(LOG_LEVEL_DEBUG));
  off.enabled = false;
  Filter color = positiveOnLevels(bit(LOG_LEVEL_DEBUG));
  color.kind = FILTER_KIND_COLOR;
  Filter negative = positiveOnLevels(bit(LOG_LEVEL_DEBUG));
  negative.kind = FILTER_KIND_NEGATIVE;
  CHECK_FALSE(nothing({off}));
  CHECK_FALSE(nothing({color, negative}));
  // They do not make a positive one possible either.
  CHECK(
      nothing({positiveOnLevels(bit(LOG_LEVEL_ERROR)), off, color, negative}));
}

TEST_CASE("BlockProcessor: a block is not looked at for a level it lacks") {
  const uint32_t seed = GENERATE(range(0U, 30U));
  CAPTURE(seed);
  Random random(seed);
  // The lines have Debug and Info only, and some are not logcat.
  const std::string text = blockText(random, 200U, "DI");
  Decoded decoded;
  const ColumnParts parts = ColumnParts::all();
  decode(decoded, text, &parts);
  const BlockRecord& record = decoded.encoded.record;
  REQUIRE((record.levels & bit(LOG_LEVEL_ERROR)) == 0U);

  LayerSet layers;
  layers.versions = {1U, 1U, 1U};
  // The quick filter wants a level the block lacks, or one it has: the layer
  // above it is searched in either case.
  const LevelMask wanted = random() % 2U == 0U
                               ? bit(LOG_LEVEL_ERROR) | bit(LOG_LEVEL_FATAL)
                               : bit(LOG_LEVEL_ERROR) | bit(LOG_LEVEL_INFO);
  layers.filters[LAYER_QUICK] = {positiveOnLevels(wanted)};
  Predicate search;
  search.message = TextMatch{"m1", false};
  layers.filters[LAYER_SEARCH] = {
      Filter{2U, FILTER_KIND_POSITIVE, true, search}};

  const LayeredBlock start =
      BlockProcessor::index(BlockPosition{}, decoded.lines);
  ReadBuffer oracleBuffer;
  ReadBuffer testedBuffer;
  LayerRules oracleRules = BlockProcessor::rulesOf(layers, 0U);
  LayerRules testedRules = oracleRules;
  REQUIRE(BlockProcessor::compile(layers, LAYER_FILTERS, oracleBuffer,
                                  oracleRules));
  BlockProcessor::excludeByLevels(layers, record, testedRules);
  const bool excluded = (wanted & record.levels) == 0U;
  CHECK(testedRules[LAYER_QUICK].covers == !excluded);
  REQUIRE(BlockProcessor::compile(layers, LAYER_FILTERS, testedBuffer,
                                  testedRules));

  // Excluded or not, what passes is what the lines say.
  const LayeredBlock expected = BlockProcessor::evaluate(
      start, std::span<const LogLine>(decoded.lines.lines), LAYER_FILTERS,
      oracleRules, layers.versions);
  const auto got = BlockProcessor::evaluate(
      start, decoded.columns, LAYER_FILTERS, testedRules, layers.versions);
  REQUIRE(got.has_value());
  checkSameBits(expected, *got, LAYER_FILTERS);
  if (excluded) {
    CHECK(got->counts[LAYER_QUICK] == 0U);
    CHECK(got->counts[LAYER_SEARCH] == 0U);
    // And nothing needs reading to know it.
    CHECK_FALSE(BlockProcessor::needsBytes(start, LAYER_QUICK, testedRules));
  }
}

namespace {

// 400 lines of messages that are known: every tenth "connect timeout x", every
// seventh (the others) "timeout", every eleventh with the letters the engine
// folds beyond ASCII, and the rest of words that have none of the patterns.
std::string knownText() {
  std::string text;
  for (uint32_t line = 0U; line < 400U; ++line) {
    std::string message = "other words here";
    if (line % 10U == 0U) {
      message = "connect timeout x";
    } else if (line % 7U == 0U) {
      message = "timeout";
    } else if (line % 11U == 0U) {
      message = line % 2U == 0U ? "s\xE2\x84\xAA ok" : "\xC5\xBFk ok";
    }
    text += std::format("11-29 09:21:04.103  1  2 D Tag: {}\n", message);
  }
  return text;
}

Filter positiveMessage(const std::string& i_pattern, const bool i_ignoreCase,
                       const FilterId i_id = 1U) {
  Predicate when;
  when.message = TextMatch{i_pattern, i_ignoreCase};
  return Filter{i_id, FILTER_KIND_POSITIVE, true, when};
}

// Evaluates on columns, checks every line against the engine's answer on the
// lines, and says how the patterns on the message were answered.
MessageStats checkedStats(
    const std::string& i_text, const std::vector<Filter>& i_filters,
    const std::optional<std::vector<uint64_t>>& i_alive = std::nullopt) {
  auto oracle = FilterEvaluator::create(i_filters);
  auto tested = FilterEvaluator::create(i_filters);
  REQUIRE(oracle.has_value());
  REQUIRE(tested.has_value());
  Decoded decoded;
  const ColumnParts all = ColumnParts::all();
  decode(decoded, i_text, &all);
  std::vector<uint64_t> bits = LineBits::create(decoded.lineCount);
  REQUIRE(tested->evaluate(decoded.columns,
                           i_alive ? std::span<const uint64_t>(*i_alive)
                                   : std::span<const uint64_t>{},
                           bits));
  size_t passed = 0U;
  for (size_t line = 0U; line < decoded.lineCount; ++line) {
    const bool wanted = !i_alive || LineBits::test(*i_alive, line);
    const bool expected =
        wanted && oracle->isVisible(decoded.lines.lines[line]);
    CAPTURE(line, decoded.lines.lines[line].message);
    CHECK(LineBits::test(bits, line) == expected);
    passed += expected ? 1U : 0U;
  }
  CHECK(passed > 0U);  // the case is not one where nothing is found
  return tested->messageStats();
}

}  // namespace

TEST_CASE(
    "FilterEvaluator on columns: a message pattern is answered by its plan") {
  const std::string text = knownText();

  // A literal: found by a search of the text.
  MessageStats stats = checkedStats(text, {positiveMessage("timeout", false)});
  CHECK(stats.literals == 1U);
  CHECK(stats.candidates == 0U);
  CHECK(stats.regexes == 0U);

  // A literal ignoring the case, with a boundary of a word, and as a negative
  // filter: the same answers, by plans too.
  stats = checkedStats(text, {positiveMessage("(?i)TIMEOUT", false)});
  CHECK(stats.literals == 1U);
  stats = checkedStats(text, {positiveMessage("\\btimeout\\b", false)});
  CHECK(stats.literals == 1U);
  Filter hiding = positiveMessage("connect", false);
  hiding.kind = FILTER_KIND_NEGATIVE;
  stats = checkedStats(text, {hiding});
  CHECK(stats.literals == 1U);

  // A pattern that needs atoms: the lines that have them are tried.
  stats = checkedStats(text, {positiveMessage("connect\\w* timeout", false)});
  CHECK(stats.candidates == 1U);
  CHECK(stats.literals == 0U);

  // Up to three literals; four are the engine's.
  stats = checkedStats(text, {positiveMessage("timeout|connect|ok", false)});
  CHECK(stats.literals == 1U);
  stats = checkedStats(text, {positiveMessage("timeout|connect|ok|x", false)});
  CHECK(stats.literals == 0U);
  CHECK(stats.regexes == 1U);

  // Patterns that no plan helps with.
  stats = checkedStats(text, {positiveMessage("t\\w+t", false)});
  CHECK(stats.regexes == 1U);
  stats = checkedStats(text, {positiveMessage("^timeout$", false)});
  CHECK(stats.regexes == 1U);

  // Several at once, as rules of one layer, and one plain: each by its plan.
  stats = checkedStats(text, {positiveMessage("timeout", false, 1U),
                              positiveMessage("connect\\w* timeout", false, 2U),
                              positiveMessage("t\\w+t", false, 3U)});
  CHECK(stats.literals >= 1U);
  CHECK(stats.candidates >= 1U);
  CHECK(stats.regexes >= 1U);
}

TEST_CASE("FilterEvaluator on columns: where the plans are not used") {
  const std::string text = knownText();

  // A few lines looked at: asking the engine for each costs less than a pass of
  // the text. Every fiftieth line.
  std::vector<uint64_t> few = LineBits::create(400U);
  for (size_t line = 0U; line < 400U; line += 50U) {
    LineBits::set(few, line);
  }
  const MessageStats sparse =
      checkedStats(text, {positiveMessage("timeout", false)}, few);
  CHECK(sparse.literals == 0U);
  CHECK(sparse.regexes == 1U);
  // More lines looked at, and the plan is used.
  std::vector<uint64_t> many = LineBits::create(400U);
  for (size_t line = 0U; line < 400U; line += 2U) {
    LineBits::set(many, line);
  }
  CHECK(
      checkedStats(text, {positiveMessage("timeout", false)}, many).literals ==
      1U);

  // An atom that is in many lines (a tenth or more): the engine is asked.
  const MessageStats busy =
      checkedStats(text, {positiveMessage("oth\\w+ words", false)});
  CHECK(busy.candidates == 0U);
  CHECK(busy.regexes == 1U);

  // The letters the engine folds beyond ASCII, in the text: a pattern that
  // ignores the case and has `s` or `k` is the engine's for the block. The
  // answers are the engine's, as the check says: it finds U+017F and U+212A.
  const MessageStats folded =
      checkedStats(text, {positiveMessage("(?i)sk ok", false)});
  CHECK(folded.literals == 0U);
  CHECK(folded.regexes == 1U);
  // Where the case counts, the engine does not fold, and the plan is used.
  CHECK(checkedStats(text, {positiveMessage("timeout", false)}).literals == 1U);
}

namespace {

// Evaluates on columns, checks every line against the engine's answer on the
// lines, and says how many lines pass and whether the block was rejected.
struct Rejection {
  size_t passed = 0U;
  uint64_t rejected = 0U;
};

Rejection checkedRejection(
    const std::string& i_text, const std::vector<Filter>& i_filters,
    const std::optional<std::vector<uint64_t>>& i_alive = std::nullopt) {
  auto oracle = FilterEvaluator::create(i_filters);
  auto tested = FilterEvaluator::create(i_filters);
  REQUIRE(oracle.has_value());
  REQUIRE(tested.has_value());
  Decoded decoded;
  const ColumnParts all = ColumnParts::all();
  decode(decoded, i_text, &all);
  std::vector<uint64_t> bits = LineBits::create(decoded.lineCount);
  REQUIRE(tested->evaluate(decoded.columns,
                           i_alive ? std::span<const uint64_t>(*i_alive)
                                   : std::span<const uint64_t>{},
                           bits));
  Rejection result;
  for (size_t line = 0U; line < decoded.lineCount; ++line) {
    const bool wanted = !i_alive || LineBits::test(*i_alive, line);
    const bool expected =
        wanted && oracle->isVisible(decoded.lines.lines[line]);
    CAPTURE(line, decoded.lines.lines[line].message);
    CHECK(LineBits::test(bits, line) == expected);
    result.passed += expected ? 1U : 0U;
  }
  result.rejected = tested->rejectedBlocks();
  return result;
}

Filter positiveOn(const std::optional<TextMatch>& i_pid,
                  const std::optional<TextMatch>& i_tag,
                  const std::optional<TextMatch>& i_message,
                  const FilterId i_id = 1U) {
  Predicate when;
  when.pid = i_pid;
  when.tag = i_tag;
  when.message = i_message;
  return Filter{i_id, FILTER_KIND_POSITIVE, true, when};
}

}  // namespace

TEST_CASE("FilterEvaluator on columns: a block no line of which can pass") {
  const std::string text = knownText();  // PID 1, tag "Tag", 400 lines
  const TextMatch absent{"zzzzqq", false};
  const TextMatch word{"timeout", false};
  const TextMatch tag{"Tag", false};
  const TextMatch noTag{"Nothere", false};
  const TextMatch noPid{"999", false};

  // A message found nowhere, by a plain positive filter: no line passes, and
  // none was looked at.
  Rejection result = checkedRejection(text, {positiveMessage("zzzzqq", false)});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 1U);

  // One that is found: it is looked at.
  result = checkedRejection(text, {positiveMessage("timeout", false)});
  CHECK(result.passed > 0U);
  CHECK(result.rejected == 0U);

  // A pattern that needs atoms, and none of them is in the block.
  result = checkedRejection(text, {positiveMessage("zzzz\\w+ qqqq", false)});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 1U);

  // Positive filters are alternatives: one that may match is enough.
  result = checkedRejection(text,
                            {positiveOn(std::nullopt, std::nullopt, absent, 1U),
                             positiveOn(std::nullopt, tag, std::nullopt, 2U)});
  CHECK(result.passed == 400U);
  CHECK(result.rejected == 0U);

  // One filter on the message and the tag asks for both.
  result = checkedRejection(text, {positiveOn(std::nullopt, tag, absent)});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 1U);
  // A message that is there, and a tag that is not: the dictionary says so.
  result = checkedRejection(text, {positiveOn(std::nullopt, noTag, word)});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 1U);
  // On the PID alone, with the dictionary of the block.
  Predicate pid;
  pid.pid = noPid;
  result =
      checkedRejection(text, {Filter{1U, FILTER_KIND_POSITIVE, true, pid}});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 1U);

  // A filter that only hides never rejects a block.
  Filter hiding = positiveMessage("zzzzqq", false);
  hiding.kind = FILTER_KIND_NEGATIVE;
  result = checkedRejection(text, {hiding});
  CHECK(result.passed == 400U);
  CHECK(result.rejected == 0U);
  // A word on the whole row that is found in no part of it: no line passes,
  // and no row was built.
  Predicate row;
  row.line = absent;
  result =
      checkedRejection(text, {Filter{1U, FILTER_KIND_POSITIVE, true, row}});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 1U);
  // Not one of digits, which may be in the date or the clock, which are not
  // looked at before the rows are built.
  row.line = TextMatch{"9999", false};
  result =
      checkedRejection(text, {Filter{1U, FILTER_KIND_POSITIVE, true, row}});
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 0U);
  // Nor a block of which few lines are looked at: the plans are not used there,
  // and nothing is known of the message.
  std::vector<uint64_t> few = LineBits::create(400U);
  for (size_t line = 0U; line < 400U; line += 50U) {
    LineBits::set(few, line);
  }
  result = checkedRejection(text, {positiveMessage("zzzzqq", false)}, few);
  CHECK(result.passed == 0U);
  CHECK(result.rejected == 0U);
}

namespace {

// What a check of the rows says: how many lines pass, and what the plans did.
struct RowCheck {
  size_t passed = 0U;
  MessageStats stats;
  uint64_t rejected = 0U;
};

RowCheck checkedRow(
    const std::string& i_text, const std::string& i_pattern,
    const bool i_ignoreCase = false,
    const std::optional<std::vector<uint64_t>>& i_alive = std::nullopt) {
  Predicate when;
  when.line = TextMatch{i_pattern, i_ignoreCase};
  const std::vector<Filter> filters{
      Filter{1U, FILTER_KIND_POSITIVE, true, when}};
  auto oracle = FilterEvaluator::create(filters);
  auto tested = FilterEvaluator::create(filters);
  REQUIRE(oracle.has_value());
  REQUIRE(tested.has_value());
  Decoded decoded;
  const ColumnParts all = ColumnParts::all();
  decode(decoded, i_text, &all);
  std::vector<uint64_t> bits = LineBits::create(decoded.lineCount);
  REQUIRE(tested->evaluate(decoded.columns,
                           i_alive ? std::span<const uint64_t>(*i_alive)
                                   : std::span<const uint64_t>{},
                           bits));
  RowCheck check;
  for (size_t line = 0U; line < decoded.lineCount; ++line) {
    const bool wanted = !i_alive || LineBits::test(*i_alive, line);
    const bool expected =
        wanted && oracle->isVisible(decoded.lines.lines[line]);
    CAPTURE(i_pattern, line, decoded.lines.lines[line].message);
    CHECK(LineBits::test(bits, line) == expected);
    check.passed += expected ? 1U : 0U;
  }
  check.stats = tested->rowStats();
  check.rejected = tested->rejectedBlocks();
  return check;
}

}  // namespace

TEST_CASE(
    "FilterEvaluator on columns: a pattern on the whole row, by its parts") {
  const std::string text = knownText();  // PID 1, TID 2, level D, tag "Tag"

  // A word in the tag, which every line has: found in the dictionary, with no
  // row built.
  RowCheck check = checkedRow(text, "Tag");
  CHECK(check.passed == 400U);
  CHECK(check.stats.literals == 1U);
  CHECK(check.stats.regexes == 0U);
  // The same in the message, ignoring the case, and with a boundary of a word.
  check = checkedRow(text, "(?i)TIMEOUT");
  CHECK(check.passed > 0U);
  CHECK(check.stats.literals == 1U);
  check = checkedRow(text, "\\btimeout\\b");
  CHECK(check.stats.literals == 1U);
  // The level, which is one letter of the row.
  check = checkedRow(text, "\\bD\\b");
  CHECK(check.passed == 400U);
  CHECK(check.stats.literals == 1U);
  // Nowhere in the row: the block is rejected.
  check = checkedRow(text, "zzzzqq");
  CHECK(check.passed == 0U);
  CHECK(check.rejected == 1U);

  // Across two parts, with a space: narrowed by its longest word, and then the
  // engine says on the rows that have it.
  check = checkedRow(text, "D Tag");
  CHECK(check.passed == 400U);
  CHECK(check.stats.literals == 1U);
  check = checkedRow(text, "Tag timeout");  // the tag and the message after it
  CHECK(check.passed > 0U);
  CHECK(check.passed < 400U);
  CHECK(check.stats.literals == 1U);
  check = checkedRow(text, "2 D Tag");  // the TID, the level and the tag
  CHECK(check.passed == 400U);
  // A space at its start, and digits, but the letter `D` is a word that is not
  // of the date or the clock: the rows with it are asked.
  check = checkedRow(text, " 1 2 D");
  CHECK(check.passed == 400U);
  CHECK(check.stats.literals == 1U);

  // A pattern that needs atoms: the rows that have its words are asked.
  check = checkedRow(text, "connect\\w* timeout");
  CHECK(check.stats.candidates + check.stats.regexes == 1U);

  // Of digits, which may be of the date or the clock, or of a PID: not helped,
  // and the rows are built.
  for (const char* const digits : {"1", "09:21", "11-29", "04.103"}) {
    check = checkedRow(text, digits);
    CAPTURE(digits);
    CHECK(check.stats.literals == 0U);
    CHECK(check.stats.regexes == 1U);
    CHECK(check.rejected == 0U);
  }
  // A few lines looked at: the plans are not used.
  std::vector<uint64_t> few = LineBits::create(400U);
  for (size_t line = 0U; line < 400U; line += 50U) {
    LineBits::set(few, line);
  }
  check = checkedRow(text, "Tag", false, few);
  CHECK(check.stats.literals == 0U);
  CHECK(check.stats.regexes == 1U);
}

TEST_CASE("FilterEvaluator on columns: a tag with letters the engine folds") {
  // "Taſk" has U+017F, which `(?i)task` finds, and the others have not. A
  // search of ASCII would not find it, so a block with one is the engine's.
  std::string text;
  for (uint32_t line = 0U; line < 200U; ++line) {
    text += std::format("11-29 09:21:04.103  1  2 D {}: hello {}\n",
                        line % 5U == 0U ? "Ta\xC5\xBFk" : "Tag", line);
  }
  RowCheck check = checkedRow(text, "(?i)task");
  CHECK(check.passed == 40U);  // the engine finds the long s
  CHECK(check.stats.literals == 0U);
  CHECK(check.stats.regexes == 1U);
  // Where the case counts, and without `s` or `k` that fold, the plan is used.
  check = checkedRow(text, "Tag");
  CHECK(check.passed == 160U);
  CHECK(check.stats.literals == 1U);
}

}  // namespace iv::logcat
