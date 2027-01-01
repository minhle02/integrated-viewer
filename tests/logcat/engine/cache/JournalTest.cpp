#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <vector>

#include "../MemoryByteSource.h"
#include "cache/Journal.h"

namespace iv::logcat {
namespace {

BlockRecord recordOf(const uint64_t i_number) {
  BlockRecord record;
  record.packOffset = i_number * 1000U;
  record.frameSizes = {100U, 400U, 500U};
  record.sourceOffset = i_number * 20'000U;
  record.sourceBytes = 20'000U;
  record.lineCount = 150U + static_cast<uint32_t>(i_number);
  record.summary.levels = 0x1EU;
  record.earliestMs = 1000;
  record.latestMs = -1;
  record.tagBloom = 0xF0F0U;
  record.date = "11-29";
  return record;
}

std::string textOf(const std::vector<std::vector<std::byte>>& i_records) {
  std::string text;
  for (const auto& record : i_records) {
    for (const std::byte byte : record) {
      text.push_back(static_cast<char>(byte));
    }
  }
  return text;
}

JournalRead readAll(const std::string& i_text) {
  MemoryByteSource source(i_text);
  JournalRead read;
  REQUIRE(Journal::read(source, read).has_value());
  return read;
}

TEST_CASE("Journal: records come back, in order") {
  const std::string text =
      textOf({Journal::header("abc"), Journal::record(recordOf(0U)),
              Journal::record(recordOf(1U))});

  const JournalRead read = readAll(text);

  CHECK_FALSE(read.foreign);
  CHECK(read.identity == "abc");
  REQUIRE(read.records.size() == 2U);
  CHECK(read.records[0] == recordOf(0U));
  CHECK(read.records[1] == recordOf(1U));
  CHECK_FALSE(read.sealed);
  CHECK(read.goodBytes == text.size());
}

TEST_CASE("Journal: a sealed journal says so, and nothing after it counts") {
  const std::string text =
      textOf({Journal::header("abc"), Journal::record(recordOf(0U)),
              Journal::sealed(20'000U), Journal::record(recordOf(1U))});

  const JournalRead read = readAll(text);

  CHECK(read.sealed);
  CHECK(read.sealedSourceSize == 20'000U);
  CHECK(read.records.size() == 1U);
}

TEST_CASE(
    "Journal: a torn record, and one with a wrong checksum, are not read") {
  const std::string good =
      textOf({Journal::header("abc"), Journal::record(recordOf(0U))});
  const std::string next = textOf({Journal::record(recordOf(1U))});

  for (size_t cut = 1U; cut < next.size(); ++cut) {
    CAPTURE(cut);
    const JournalRead read = readAll(good + next.substr(0U, cut));
    CHECK(read.records.size() == 1U);
    CHECK(read.goodBytes == good.size());
  }

  std::string wrong = next;
  wrong[10] = static_cast<char>(static_cast<uint8_t>(wrong[10]) ^ 1U);
  const JournalRead read = readAll(good + wrong + next);
  CHECK(read.records.size() == 1U);
  CHECK(read.goodBytes == good.size());
}

TEST_CASE("Journal: a read goes on from where the last one stopped") {
  std::string text = textOf({Journal::header("abc")});
  MemoryByteSource first(text);
  JournalRead read;
  REQUIRE(Journal::read(first, read).has_value());
  CHECK(read.records.empty());

  text +=
      textOf({Journal::record(recordOf(0U)), Journal::record(recordOf(1U))});
  MemoryByteSource second(text);
  REQUIRE(Journal::read(second, read).has_value());

  CHECK(read.records.size() == 2U);
  CHECK(read.goodBytes == text.size());
}

TEST_CASE("Journal: one of another format, or not a journal, is not trusted") {
  const JournalRead other =
      readAll(textOf({Journal::header("abc", Journal::FORMAT + 1U),
                      Journal::record(recordOf(0U))}));
  CHECK(other.foreign);
  CHECK(other.records.empty());
  // Without a header.
  CHECK(readAll(textOf({Journal::record(recordOf(0U))})).foreign);
  // Empty: nothing is there yet, which is not foreign.
  CHECK_FALSE(readAll("").foreign);
  CHECK_FALSE(readAll("").identity.has_value());
}

}  // namespace
}  // namespace iv::logcat
