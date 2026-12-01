#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "MemoryFileSystem.h"
#include "NoFilters.h"
#include "iv/logcat/engine/BlockProcessor.h"
#include "iv/logcat/engine/RowView.h"

namespace iv::logcat {
namespace {

// Where a block of the only file starts, and how many rows it has.
struct BlockSpec {
  uint64_t firstLine = 0U;
  uint32_t rowCount = 0U;
};

// A block of a line that does not parse, then rows.
std::shared_ptr<const FilteredBlock> blockOf(const BlockSpec& i_spec) {
  std::string text = "--------- beginning of main\n";
  for (uint32_t row = 0U; row < i_spec.rowCount; ++row) {
    text += "11-29 09:21:04.103  1  2 D Tag: message\n";
  }
  FilterEvaluator filters = noFilters();
  return std::make_shared<const FilteredBlock>(
      BlockProcessor::filterBlock(BlockPosition{0U, 0U, i_spec.firstLine},
                                  std::as_bytes(std::span(text)), filters));
}

// The job there must be.
RowJob jobOf(std::optional<RowJob> i_job) {
  REQUIRE(i_job.has_value());
  // The default is never used: REQUIRE has already stopped an empty job.
  return std::move(i_job).value_or(RowJob{});
}

// A view of one file, whose rows are only chosen, never read.
class OneFile {
 public:
  RowView& view() { return m_view; }

 private:
  MemoryFileSystem m_files;
  RowView m_view{1U, std::make_unique<RowReader>(
                         m_files, std::vector<std::filesystem::path>{"a"},
                         std::make_shared<const FilterSet>())};
};

TEST_CASE("RowView has nothing to read until rows are asked for") {
  OneFile file;
  file.view().add(blockOf({0U, 5U}));

  CHECK(file.view().rowCount() == 5U);
  CHECK_FALSE(file.view().next(ROW_GROWTH_OPEN).has_value());
}

TEST_CASE("RowView reads for one fetch at a time, and the newest waits") {
  OneFile file;
  file.view().add(blockOf({0U, 5U}));
  file.view().fetch(FetchRows{uint64_t{0}, 2U});

  RowJob first = jobOf(file.view().next(ROW_GROWTH_OPEN));
  CHECK(first.selection.firstRow == 0U);
  CHECK(first.selection.locations.size() == 2U);

  // The reader is out: two more fetches wait, and the later one stays.
  file.view().fetch(FetchRows{uint64_t{1}, 2U});
  file.view().fetch(FetchRows{uint64_t{3}, 2U});
  CHECK_FALSE(file.view().next(ROW_GROWTH_OPEN).has_value());

  file.view().done(std::move(first.reader));
  RowJob second = jobOf(file.view().next(ROW_GROWTH_OPEN));
  CHECK(second.selection.firstRow == 3U);
  file.view().done(std::move(second.reader));
  CHECK_FALSE(file.view().next(ROW_GROWTH_OPEN).has_value());
}

TEST_CASE("RowView waits for a line only while rows may still be added") {
  OneFile file;
  file.view().add(blockOf({0U, 5U}));  // lines 0 to 5
  file.view().fetch(FetchRows{LineId{0U, 8U}, 2U});

  CHECK_FALSE(file.view().next(ROW_GROWTH_OPEN).has_value());

  SECTION("it arrives") {
    file.view().add(blockOf({6U, 5U}));  // lines 6 to 11, of which 6 is hidden
    const RowJob job = jobOf(file.view().next(ROW_GROWTH_OPEN));
    CHECK(job.selection.anchorRow == std::optional<uint64_t>(6U));
    CHECK(job.selection.firstRow == 6U);
  }
  SECTION("nothing more is coming") {
    const RowJob job = jobOf(file.view().next(ROW_GROWTH_DONE));
    // The last page, and no row for the line.
    CHECK_FALSE(job.selection.anchorRow.has_value());
    CHECK(job.selection.firstRow == 3U);
    CHECK(job.selection.locations.size() == 2U);
  }
}

}  // namespace
}  // namespace iv::logcat
