#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cache/BlockCodec.h"
#include "cache/Bytes.h"
#include "iv/logcat/core/LogLineParser.h"

namespace iv::logcat {
namespace {

struct Parsed {
  std::vector<LogLine> lines;
  std::vector<uint32_t> lengths;
};

Parsed parse(const std::string_view i_text) {
  Parsed parsed;
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const size_t length =
        end == std::string_view::npos ? rest.size() : end + 1U;
    parsed.lines.push_back(LogLineParser::read(rest.substr(0U, end)));
    parsed.lengths.push_back(static_cast<uint32_t>(length));
    rest.remove_prefix(length);
  }
  return parsed;
}

constexpr std::string_view EMULATOR =
    "--------- beginning of main\n"
    "12-06 00:03:18.043  4349  4349 V WifiManager: registerTrafficState\n"
    "12-06 00:03:18.043  4628  4628 E crash_dump64: failed: Bad address\n"
    "12-06 00:03:18.044   645   856 D ConnectivityService: NetReassign [c 0]\n"
    "    at com.android.Foo.bar(Foo.java:12)\r\n"
    "12-06 00:03:17.999  4597  4597 I wpa_supplicant: earlier, as it happens\n"
    "12-06 00:03:18.044  4597  4597 W Tag     :     indented\n"
    "12-06 00:03:18.044  4597  4597 W : no tag\n"
    "12-06 23:59:59.999  4597  4597 F Tag     :\n"
    "--------- beginning of crash";

// Clocks that are kept as written.
constexpr std::string_view TEXT_CLOCKS =
    "2026-12-06 00:03:18.043123  4349  4349 V Usec: one\n"
    "2026-12-06 00:03:18.043124  4349  4349 V Usec: two\n"
    "2026-12-06 00:61:18.043  4349  4349 V Odd: three\n";

std::string random(const uint32_t i_seed) {
  std::mt19937 generator(i_seed);
  std::string text;
  for (uint32_t line = 0U; line < 300U; ++line) {
    if (generator() % 13U == 0U) {
      text += std::format("plain {}\n", generator());
      continue;
    }
    text += std::format(
        "11-29 {:02}:{:02}:{:02}.{:03} {:5} {:5} {} T{:<7}: m{}\n",
        generator() % 24U, generator() % 60U, generator() % 60U,
        generator() % 1000U, generator() % 70000U, generator() % 70000U,
        "VDIWEF"[generator() % 6U], generator() % 40U, generator());
  }
  return text;
}

// A block encoded, and the same decoded as whole lines, for comparing.
struct Block {
  Parsed parsed;
  EncodedBlock encoded;
  DecodedBlock lines;
};

Block makeBlock(const std::string_view i_text, BlockCodec& o_codec) {
  Block block;
  block.parsed = parse(i_text);
  auto encoded = o_codec.encode(block.parsed.lines, block.parsed.lengths, 777U);
  REQUIRE(encoded.has_value());
  block.encoded = std::move(*encoded);
  REQUIRE(o_codec.decode(block.encoded.bytes, block.encoded.record, DECODE_ALL,
                         block.lines));
  return block;
}

// Whether the line made from the columns is the one decode makes, for the
// fields that were decoded, and empty for those that were not.
void checkLine(const ColumnBlock& i_columns, const DecodedBlock& i_lines,
               const size_t i_index) {
  CAPTURE(i_index);
  std::array<char, CLOCK_TEXT_SIZE> clock{};
  const LogLine got = i_columns.line(i_index, clock);
  const LogLine& want = i_lines.lines[i_index];
  const ColumnParts& parts = i_columns.parts;
  const bool logcat = want.level != LOG_LEVEL_UNKNOWN;
  CHECK(got.level == want.level);
  CHECK(got.date == (logcat ? want.date : std::string_view{}));
  CHECK(got.levelText == want.levelText);
  CHECK(got.pid == (parts.fields[COLUMN_PID] ? want.pid : std::string_view{}));
  CHECK(got.tid == (parts.fields[COLUMN_TID] ? want.tid : std::string_view{}));
  CHECK(got.tag == (parts.fields[COLUMN_TAG] ? want.tag : std::string_view{}));
  CHECK(got.clockTime == (parts.clocks ? want.clockTime : std::string_view{}));
  CHECK(got.message == (parts.messages ? want.message : std::string_view{}));
  CHECK(got.text == (parts.messages ? want.text : std::string_view{}));
}

void checkBlock(const ColumnBlock& i_columns, const Block& i_block,
                const ColumnParts& i_parts) {
  REQUIRE(i_columns.lineCount == i_block.parsed.lines.size());
  CHECK(i_columns.sourceOffset == 777U);
  CHECK(i_columns.parts.messages == i_parts.messages);
  for (size_t index = 0U; index < i_columns.lineCount; ++index) {
    checkLine(i_columns, i_block.lines, index);
    CHECK(i_columns.levels[index] == i_block.lines.lines[index].level);
  }
  if (i_parts.lengths) {
    CHECK(i_columns.lengths == i_block.lines.lengths);
  } else {
    CHECK(i_columns.lengths.empty());
  }
  for (size_t field = 0U; field < COLUMN_FIELD_MAX; ++field) {
    CHECK(i_columns.numbers[field].size() ==
          (i_parts.fields[field] ? i_columns.lineCount : 0U));
  }
}

ColumnParts partsOf(const uint32_t i_bits) {
  ColumnParts parts;
  parts.fields = {(i_bits & 1U) != 0U, (i_bits & 2U) != 0U,
                  (i_bits & 4U) != 0U};
  parts.messages = (i_bits & 8U) != 0U;
  parts.clocks = (i_bits & 16U) != 0U;
  parts.lengths = (i_bits & 32U) != 0U;
  return parts;
}

}  // namespace

TEST_CASE("ColumnBlock: every line is the one decode makes") {
  const std::string text =
      GENERATE(std::string(EMULATOR), std::string(TEXT_CLOCKS),
               std::string("just text\n\nmore\n"), std::string(), random(1U),
               random(2U));
  BlockCodec codec;
  const Block block = makeBlock(text, codec);
  ColumnBlock columns;
  REQUIRE(codec.decodeColumns(block.encoded.bytes, block.encoded.record,
                              ColumnParts::all(), columns));
  checkBlock(columns, block, ColumnParts::all());
  CHECK(columns.date == block.encoded.record.date);
}

TEST_CASE("ColumnBlock: any set of columns decodes, and only those") {
  const uint32_t bits = GENERATE(range(0U, 64U));
  const std::string text =
      GENERATE(std::string(EMULATOR), std::string(TEXT_CLOCKS), random(3U));
  CAPTURE(bits);
  const ColumnParts parts = partsOf(bits);
  BlockCodec codec;
  const Block block = makeBlock(text, codec);
  ColumnBlock columns;
  REQUIRE(codec.decodeColumns(block.encoded.bytes, block.encoded.record, parts,
                              columns));
  checkBlock(columns, block, parts);
}

TEST_CASE("ColumnBlock: it decodes from the frames its columns need") {
  BlockCodec codec;
  const Block block = makeBlock(EMULATOR, codec);
  ColumnParts parts = ColumnParts::all();
  parts.messages = false;
  const uint64_t needed = BlockCodec::bytesFor(block.encoded.record, parts);
  CHECK(needed < block.encoded.record.packBytes());
  CHECK(BlockCodec::bytesFor(block.encoded.record, ColumnParts::all()) ==
        block.encoded.record.packBytes());
  const std::span<const std::byte> prefix =
      std::span<const std::byte>(block.encoded.bytes)
          .first(static_cast<size_t>(needed));

  ColumnBlock columns;
  REQUIRE(codec.decodeColumns(prefix, block.encoded.record, parts, columns));
  checkBlock(columns, block, parts);
  // The messages are not in them.
  CHECK_FALSE(codec.decodeColumns(prefix, block.encoded.record,
                                  ColumnParts::all(), columns));
}

TEST_CASE("ColumnBlock: a block decoded into again keeps nothing of the last") {
  BlockCodec codec;
  const Block big = makeBlock(random(4U), codec);
  const Block small = makeBlock(EMULATOR, codec);
  ColumnBlock columns;
  REQUIRE(codec.decodeColumns(big.encoded.bytes, big.encoded.record,
                              ColumnParts::all(), columns));
  const ColumnParts levelsOnly;
  REQUIRE(codec.decodeColumns(small.encoded.bytes, small.encoded.record,
                              levelsOnly, columns));
  checkBlock(columns, small, levelsOnly);
  CHECK(columns.messages.empty());
  CHECK(columns.clockMs.empty());
  CHECK(columns.messageStarts.empty());
}

TEST_CASE("ColumnBlock: damaged bytes are found, and not read past") {
  BlockCodec codec;
  const Block block = makeBlock(EMULATOR, codec);
  ColumnBlock columns;

  std::vector<std::byte> bytes = block.encoded.bytes;
  bytes[bytes.size() / 2U] ^= std::byte{0x5A};
  CHECK_FALSE(codec.decodeColumns(bytes, block.encoded.record,
                                  ColumnParts::all(), columns));

  bytes = block.encoded.bytes;
  bytes.pop_back();
  CHECK_FALSE(codec.decodeColumns(bytes, block.encoded.record,
                                  ColumnParts::all(), columns));

  BlockRecord wrong = block.encoded.record;
  wrong.lineCount += 1U;
  CHECK_FALSE(codec.decodeColumns(block.encoded.bytes, wrong,
                                  ColumnParts::all(), columns));
}

TEST_CASE("ByteReader: varints are passed without being read") {
  std::vector<std::byte> bytes;
  ByteWriter writer(bytes);
  for (const uint64_t value : {0ULL, 127ULL, 128ULL, 300ULL, 1ULL << 40U}) {
    writer.varint(value);
  }
  writer.varint(42U);
  ByteReader reader(bytes);
  reader.skipVarints(5U);
  CHECK_FALSE(reader.failed());
  CHECK(reader.varint() == 42U);
  ByteReader past(bytes);
  past.skipVarints(7U);
  CHECK(past.failed());
}

}  // namespace iv::logcat
