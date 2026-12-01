#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MemoryFileSystem.h"
#include "NoFilters.h"
#include "iv/logcat/engine/BlockProcessor.h"
#include "iv/logcat/engine/RowReader.h"

namespace iv::logcat {
namespace {

constexpr std::string_view CONTENT =
    "11-29 09:21:04.103  1  2 D Tag: one\n"
    "11-29 09:21:04.103  1  2 D Tag: two\n";

// Both rows of CONTENT, as one block of the first file.
std::vector<RowLocation> bothRows() {
  FilterEvaluator filters = noFilters();
  const auto block = std::make_shared<const FilteredBlock>(
      BlockProcessor::filterBlock(BlockPosition{0U, 0U, 0U},
                                  std::as_bytes(std::span(CONTENT)), filters));
  return {RowLocation{block, 0U}, RowLocation{block, 1U}};
}

TEST_CASE("RowReader reports a file that is gone") {
  MemoryFileSystem files;
  RowReader reader(files, {"gone"}, std::make_shared<const FilterSet>());

  const RowBatch batch = reader.read(bothRows());

  REQUIRE(batch.error.has_value());
  const FileError error = batch.error.value_or(FileError{});
  CHECK(error.fileIndex == 0U);
  CHECK(error.error.code == base::ERROR_CODE_NOT_FOUND);
  CHECK(batch.rows.empty());
}

TEST_CASE("RowReader reports a line that no longer parses") {
  MemoryFileSystem files;
  std::string changed(CONTENT);
  changed.replace(0U, 5U, "-----");  // same length, but not a log line
  files.add("a", changed);
  RowReader reader(files, {"a"}, std::make_shared<const FilterSet>());

  const RowBatch batch = reader.read(bothRows());

  REQUIRE(batch.error.has_value());
  CHECK(batch.error.value_or(FileError{}).error.code == base::ERROR_CODE_IO);
  CHECK(batch.rows.empty());
}

}  // namespace
}  // namespace iv::logcat
