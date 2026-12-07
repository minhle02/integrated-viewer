#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "BlockProcessor.h"
#include "BlockReader.h"
#include "LayeredText.h"
#include "MemoryByteSource.h"
#include "RowMap.h"
#include "iv/logcat/api/RowText.h"

namespace iv::logcat {
namespace {

// A file in memory, and what a simple reading of the whole of it would show.
struct TestFile {
  std::string content;
  std::vector<uint64_t> visibleLines;
  std::vector<std::string> messages;  // one per visible line
  uint64_t lineCount = 0U;
};

struct FileSpec {
  uint32_t number;
  uint32_t lineCount;
};

TestFile makeFile(const FileSpec& i_spec) {
  TestFile file;
  for (uint32_t number = 0U; number < i_spec.lineCount; ++number) {
    // Runs of hidden lines long enough to leave whole blocks without rows.
    if (number % 7U == 0U || (number >= 100U && number < 160U)) {
      file.content += "11-29 09:21:04.103  1  2 D Tag: hidden\n";
      continue;
    }
    const std::string message =
        std::format("file {} line {}", i_spec.number, number);
    file.content +=
        std::format("11-29 09:21:04.103  1  2 D Tag: {}\n", message);
    file.visibleLines.push_back(number);
    file.messages.push_back(message);
  }
  file.lineCount = i_spec.lineCount;
  return file;
}

// Splits a file into blocks the way a load does.
std::vector<std::shared_ptr<const FilteredBlock>> loadBlocks(
    const uint32_t i_file, const std::string& i_content,
    const size_t i_blockSize) {
  MemoryByteSource source(i_content);
  BlockReader reader(source, i_blockSize);
  std::vector<std::shared_ptr<const FilteredBlock>> blocks;
  std::vector<std::byte> buffer;
  uint64_t firstLine = 0U;
  while (true) {
    const auto result = reader.next(buffer);
    REQUIRE(result.has_value());
    const auto next = result.value_or(std::nullopt);
    if (!next) {
      return blocks;
    }
    const std::string_view text(
        reinterpret_cast<const char*>(next->bytes.data()), next->bytes.size());
    Predicate hidden;
    hidden.message = TextMatch{"^hidden$", false};
    auto block = std::make_shared<const FilteredBlock>(
        filteredBlockOf(BlockPosition{i_file, next->offset, firstLine}, text,
                        {Filter{1U, FILTER_KIND_NEGATIVE, true, hidden}}));
    firstLine += block->lines->lineCount();
    blocks.push_back(std::move(block));
  }
}

TEST_CASE("RowMap is empty before anything is added") {
  const RowMap map(2U);

  CHECK(map.rowCount() == 0U);
  CHECK_FALSE(map.find(0U).has_value());
  CHECK_FALSE(map.rowOf(LineId{0U, 0U}).has_value());
  CHECK_FALSE(map.rowOf(LineId{9U, 0U}).has_value());
}

TEST_CASE("RowMap finds every row of several files, in file order") {
  const size_t blockSize = GENERATE(size_t{200}, size_t{4000}, size_t{100000});
  CAPTURE(blockSize);

  const std::vector<TestFile> files{makeFile({0U, 300U}), makeFile({1U, 5U}),
                                    makeFile({2U, 200U})};
  RowMap map(3U);
  // Files finish in any order.
  for (const uint32_t file : {2U, 0U, 1U}) {
    for (auto& block : loadBlocks(file, files[file].content, blockSize)) {
      map.add(std::move(block));
    }
  }

  uint64_t row = 0U;
  for (uint32_t file = 0U; file < files.size(); ++file) {
    MemoryByteSource source(files[file].content);
    for (size_t index = 0U; index < files[file].visibleLines.size(); ++index) {
      CAPTURE(file, index, row);
      const auto found = map.find(row);
      REQUIRE(found.has_value());
      const RowLocation location = found.value_or(RowLocation{});
      const std::vector<uint64_t> lines{location.line};
      const auto rows =
          BlockProcessor::readRows(source, *location.block, lines);
      REQUIRE(rows.has_value());
      const auto read = rows.value_or(std::vector<Row>{});
      REQUIRE(read.size() == 1U);

      CHECK(read[0].id.segment == file);
      CHECK(read[0].id.line == files[file].visibleLines[index]);
      CHECK(RowText::of(read[0], read[0].message) ==
            files[file].messages[index]);
      CHECK(map.rowOf(read[0].id) == std::optional<uint64_t>(row));
      ++row;
    }
  }
  CHECK(map.rowCount() == row);
  CHECK_FALSE(map.find(row).has_value());
}

TEST_CASE("RowMap gives a hidden line the row of the next visible one") {
  const TestFile file = makeFile({0U, 300U});
  RowMap map(1U);
  for (auto& block : loadBlocks(0U, file.content, 500U)) {
    map.add(std::move(block));
  }

  // Line 130 is inside the hidden run. Line 160 is the first one after it.
  CHECK(map.rowOf(LineId{0U, 130U}) == map.rowOf(LineId{0U, 160U}));
  CHECK_FALSE(map.rowOf(LineId{0U, file.lineCount}).has_value());
}

TEST_CASE("RowMap rows move down when an earlier file arrives") {
  const TestFile first = makeFile({0U, 50U});
  const TestFile second = makeFile({1U, 50U});
  RowMap map(2U);
  for (auto& block : loadBlocks(1U, second.content, 100000U)) {
    map.add(std::move(block));
  }
  const RowMap snapshot = map;
  CHECK(map.rowOf(LineId{1U, 1U}) == std::optional<uint64_t>(0U));

  for (auto& block : loadBlocks(0U, first.content, 100000U)) {
    map.add(std::move(block));
  }

  CHECK(map.rowOf(LineId{1U, 1U}) ==
        std::optional<uint64_t>(first.visibleLines.size()));
  CHECK(snapshot.rowCount() == second.visibleLines.size());
}

}  // namespace
}  // namespace iv::logcat
