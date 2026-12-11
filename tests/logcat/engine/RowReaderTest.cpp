#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "BlockProcessor.h"
#include "LayeredText.h"
#include "MemoryFileSystem.h"
#include "RowReader.h"

namespace iv::logcat {
namespace {

constexpr std::string_view CONTENT =
    "11-29 09:21:04.103  1  2 D Tag: one\n"
    "11-29 09:21:04.103  1  2 D Tag: two\n";

// Both rows of CONTENT, as one block of the first file.
std::vector<RowLocation> bothRows() {
  const auto block = std::make_shared<const FilteredBlock>(
      filteredBlockOf(BlockPosition{0U, 0U, 0U}, CONTENT));
  return {RowLocation{block, 0U}, RowLocation{block, 1U}};
}

TEST_CASE("RowReader reports a file that is gone") {
  MemoryFileSystem files;
  RowReader reader(files, {{ports::VOLUME_ID_FILES, "gone"}});

  const RowBatch batch = reader.read(bothRows());

  REQUIRE(batch.error.has_value());
  const FileError error = batch.error.value_or(FileError{});
  CHECK(error.fileIndex == 0U);
  CHECK(error.error.code == base::ERROR_CODE_NOT_FOUND);
  CHECK(batch.rows.empty());
}

TEST_CASE("RowReader reads a line changed in place as it is now") {
  MemoryFileSystem files;
  std::string changed(CONTENT);
  changed.replace(0U, 5U, "-----");  // same length, but not a log line
  files.add("a", changed);
  RowReader reader(files, {{ports::VOLUME_ID_FILES, "a"}});

  const RowBatch batch = reader.read(bothRows());

  // Every line is a row, so a line that is no longer logcat is read as one
  // with only a message.
  CHECK_FALSE(batch.error.has_value());
  REQUIRE(batch.rows.size() == 2U);
  CHECK(batch.rows[0].level == LOG_LEVEL_UNKNOWN);
  CHECK(batch.rows[0].line == changed.substr(0U, changed.find('\n')));
  CHECK(batch.rows[1].level == LOG_LEVEL_DEBUG);
}

}  // namespace
}  // namespace iv::logcat
