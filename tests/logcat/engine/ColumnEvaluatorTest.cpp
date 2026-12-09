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
                      const std::string_view i_levels = "VDIWEF") {
  constexpr std::array<const char*, 9> TAGS = {
      "Tag0", "Tag1", "Tag2", "Tag3", "WifiManager", "Cursor", "r", "Gx3", ""};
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
      const char* const message = o_random() % 8U == 0U ? "" : " message m";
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
  constexpr std::array<const char*, 4> PID = {"1", "^2", "9$", "[0-4]{2}"};
  constexpr std::array<const char*, 3> TID = {"3", "^1", "5$"};
  constexpr std::array<const char*, 5> TAG = {"Tag1", "g[0-3]", "^Wifi", "r$",
                                              "x"};
  constexpr std::array<const char*, 5> MESSAGE = {"m1", "[0-9]{3}", "a|z", "^m",
                                                  "foo"};
  constexpr std::array<const char*, 6> LINE = {"W T",   "Tag2 m", "I 4",
                                               "plain", "^11-29", ":.*m1"};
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
  std::vector<uint64_t> alive = LineBits::create(i_lines);
  for (size_t line = 0U; line < i_lines; ++line) {
    if (o_random() % 4U != 0U) {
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
  }
  CHECK(telling >= 8U);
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

}  // namespace iv::logcat
