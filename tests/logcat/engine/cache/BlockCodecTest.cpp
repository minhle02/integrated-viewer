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
#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/LogcatLine.h"

namespace iv::logcat {
namespace {

// Lines of a text, parsed, with their lengths in it.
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

// The fields that are kept.
void checkSame(const LogLine& i_decoded, const LogLine& i_parsed,
               const bool i_messages) {
  CHECK(i_decoded.level == i_parsed.level);
  CHECK(i_decoded.date == i_parsed.date);
  CHECK(i_decoded.clockTime == i_parsed.clockTime);
  CHECK(i_decoded.pid == i_parsed.pid);
  CHECK(i_decoded.tid == i_parsed.tid);
  CHECK(i_decoded.levelText == i_parsed.levelText);
  CHECK(i_decoded.tag == i_parsed.tag);
  if (i_messages) {
    CHECK(i_decoded.message == i_parsed.message);
  } else {
    CHECK(i_decoded.message.empty());
  }
}

DecodedBlock roundTrip(const std::string_view i_text, const DecodePart i_part,
                       const uint64_t i_offset = 0U) {
  const Parsed parsed = parse(i_text);
  BlockCodec codec;
  const auto encoded = codec.encode(parsed.lines, parsed.lengths, i_offset);
  REQUIRE(encoded.has_value());
  DecodedBlock decoded;
  REQUIRE(codec.decode(encoded->bytes, encoded->record, i_part, decoded));
  REQUIRE(decoded.lines.size() == parsed.lines.size());
  for (size_t index = 0U; index < parsed.lines.size(); ++index) {
    CAPTURE(index, parsed.lines[index].text);
    checkSame(decoded.lines[index], parsed.lines[index], i_part == DECODE_ALL);
  }
  CHECK(decoded.lengths == parsed.lengths);
  CHECK(decoded.sourceOffset == i_offset);
  return decoded;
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

TEST_CASE("BlockCodec: every field and length comes back") {
  const DecodePart part = GENERATE(DECODE_ALL, DECODE_COLUMNS);
  const DecodedBlock decoded = roundTrip(EMULATOR, part, 4096U);

  // A line that is not logcat is its message, and nothing else.
  CHECK(decoded.lines[0].clockTime.empty());
  CHECK(decoded.lines[0].date.empty());
  if (part == DECODE_ALL) {
    CHECK(decoded.lines[0].text == "--------- beginning of main");
  }
}

TEST_CASE("BlockCodec: logcat lines are rebuilt byte for byte") {
  const Parsed parsed = parse(EMULATOR);
  BlockCodec codec;
  const auto encoded = codec.encode(parsed.lines, parsed.lengths, 0U);
  REQUIRE(encoded.has_value());
  DecodedBlock decoded;
  REQUIRE(codec.decode(encoded->bytes, encoded->record, DECODE_ALL, decoded));
  std::string rebuilt;
  LogcatLine::build(decoded.lines[1], rebuilt);
  CHECK(rebuilt ==
        "12-06 00:03:18.043  4349  4349 V WifiManager: registerTrafficState");
}

TEST_CASE("BlockCodec: the record sums the block up") {
  const Parsed parsed = parse(EMULATOR);
  BlockCodec codec;
  const auto encoded = codec.encode(parsed.lines, parsed.lengths, 100U);
  REQUIRE(encoded.has_value());
  const BlockRecord& record = encoded->record;

  CHECK(record.lineCount == parsed.lines.size());
  CHECK(record.sourceOffset == 100U);
  CHECK(record.sourceBytes == EMULATOR.size());
  CHECK(record.packBytes() == encoded->bytes.size());
  CHECK(record.date == "12-06");
  // Not that of the first line: the clock went back after it.
  CHECK(record.earliestMs == 197'999);
  CHECK(record.latestMs == 86'399'999);
  CHECK(record.summary.levels ==
        ((1U << LOG_LEVEL_UNKNOWN) | (1U << LOG_LEVEL_VERBOSE) |
         (1U << LOG_LEVEL_DEBUG) | (1U << LOG_LEVEL_INFO) |
         (1U << LOG_LEVEL_WARNING) | (1U << LOG_LEVEL_ERROR) |
         (1U << LOG_LEVEL_FATAL)));
  CHECK(record.tagBloom != 0U);
}

TEST_CASE(
    "BlockCodec: clocks not written as HH:MM:SS.mmm are kept as written") {
  roundTrip(
      "2026-12-06 00:03:18.043123  4349  4349 V Usec: one\n"
      "2026-12-06 00:03:18.043124  4349  4349 V Usec: two\n"
      "2026-12-06 00:61:18.043  4349  4349 V Odd: three\n",
      DECODE_ALL);
}

TEST_CASE("BlockCodec: a block with no line, or none that is logcat") {
  roundTrip("", DECODE_ALL);
  roundTrip("just text\n\nmore text\n", DECODE_ALL);
}

TEST_CASE("BlockCodec: random lines come back") {
  const uint32_t seed = GENERATE(range(0U, 20U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  std::string text;
  for (uint32_t line = 0U; line < 500U; ++line) {
    if (random() % 13U == 0U) {
      text += std::format("plain {}\n", random());
      continue;
    }
    text +=
        std::format("11-29 {:02}:{:02}:{:02}.{:03} {:5} {:5} {} T{:<7}: m{}\n",
                    random() % 24U, random() % 60U, random() % 60U,
                    random() % 1000U, random() % 70000U, random() % 70000U,
                    "VDIWEF"[random() % 6U], random() % 40U, random());
  }
  roundTrip(text, DECODE_ALL);
}

TEST_CASE("BlockCodec: a block holds one date") {
  const Parsed parsed = parse(
      "11-29 23:59:59.999  1  2 I A: x\n11-30 00:00:00.000  1  2 I A: y\n");
  BlockCodec codec;
  CHECK_FALSE(codec.encode(parsed.lines, parsed.lengths, 0U).has_value());
}

TEST_CASE("BlockCodec: the columns decode from their frames alone") {
  const Parsed parsed = parse(EMULATOR);
  BlockCodec codec;
  const auto encoded = codec.encode(parsed.lines, parsed.lengths, 0U);
  REQUIRE(encoded.has_value());
  const uint64_t needed = BlockCodec::bytesFor(encoded->record, DECODE_COLUMNS);
  CHECK(needed < encoded->record.packBytes());
  CHECK(BlockCodec::bytesFor(encoded->record, DECODE_ALL) ==
        encoded->record.packBytes());
  const std::span<const std::byte> columns =
      std::span<const std::byte>(encoded->bytes)
          .first(static_cast<size_t>(needed));

  DecodedBlock decoded;
  REQUIRE(codec.decode(columns, encoded->record, DECODE_COLUMNS, decoded));
  REQUIRE(decoded.lines.size() == parsed.lines.size());
  for (size_t index = 0U; index < parsed.lines.size(); ++index) {
    checkSame(decoded.lines[index], parsed.lines[index], false);
  }
  // The messages are not in them.
  CHECK_FALSE(codec.decode(columns, encoded->record, DECODE_ALL, decoded));
}

TEST_CASE("BlockCodec: damaged bytes are found, and not read past") {
  const Parsed parsed = parse(EMULATOR);
  BlockCodec codec;
  const auto encoded = codec.encode(parsed.lines, parsed.lengths, 0U);
  REQUIRE(encoded.has_value());
  DecodedBlock decoded;

  std::vector<std::byte> bytes = encoded->bytes;
  bytes[bytes.size() / 2U] ^= std::byte{0x5A};
  CHECK_FALSE(codec.decode(bytes, encoded->record, DECODE_ALL, decoded));

  bytes = encoded->bytes;
  bytes.pop_back();
  CHECK_FALSE(codec.decode(bytes, encoded->record, DECODE_ALL, decoded));

  BlockRecord wrong = encoded->record;
  wrong.lineCount += 1U;
  CHECK_FALSE(codec.decode(encoded->bytes, wrong, DECODE_ALL, decoded));
}

}  // namespace
}  // namespace iv::logcat
