#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "../MemoryFileSystem.h"
#include "cache/PlanSource.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {

// Reads everything, writing each result as "file@offset/size:bytes" or
// "file!code".
std::vector<std::string> readAll(PlanSource& o_reader) {
  std::vector<std::string> results;
  std::vector<std::byte> buffer;
  while (true) {
    const auto result = o_reader.next(buffer);
    if (!result) {
      results.push_back(
          std::format("{}!{}", result.error().fileIndex,
                      static_cast<uint32_t>(result.error().error.code)));
      continue;
    }
    const auto next = result.value_or(std::nullopt);
    if (!next) {
      return results;
    }
    std::string text;
    for (const std::byte byte : next->bytes) {
      text += static_cast<char>(byte);
    }
    results.push_back(std::format("{}@{}/{}:{}", next->fileIndex, next->offset,
                                  next->fileSize, text));
  }
}

std::string failure(const uint32_t i_file, const base::ErrorCode i_code) {
  return std::format("{}!{}", i_file, static_cast<uint32_t>(i_code));
}

TEST_CASE("PlanSource reads the files in order, block by block") {
  MemoryFileSystem files;
  files.add("a", "one\ntwo\n");
  files.add("b", "three");
  PlanSource reader(
      files, ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a", "b"}), 5U);

  const std::vector<std::string> expected{"0@0/8:one\n", "0@4/8:two\n",
                                          "1@0/5:three"};
  CHECK(readAll(reader) == expected);
  std::vector<std::byte> buffer;
  CHECK_FALSE(reader.next(buffer).value_or(std::nullopt).has_value());
}

TEST_CASE("PlanSource passes over empty files") {
  MemoryFileSystem files;
  files.add("empty", "");
  files.add("a", "one\n");

  PlanSource some(
      files,
      ports::FileRefs::of(ports::VOLUME_ID_FILES, {"empty", "a", "empty"}), 8U);
  CHECK(readAll(some) == std::vector<std::string>{"1@0/4:one\n"});
  PlanSource allEmpty(
      files, ports::FileRefs::of(ports::VOLUME_ID_FILES, {"empty", "empty"}),
      8U);
  CHECK(readAll(allEmpty).empty());
  PlanSource noFiles(files, ports::FileRefs::of(ports::VOLUME_ID_FILES, {}),
                     8U);
  CHECK(readAll(noFiles).empty());
}

TEST_CASE("PlanSource ends a file whose cache it writes, if it gave no text") {
  MemoryFileSystem files;
  files.add("empty", "");
  files.add("a", "one\n");
  PlanSource reader(
      files,
      ports::FileRefs::of(ports::VOLUME_ID_FILES, {"empty", "a", "empty"}), 8U);
  FilePlan written;
  written.splitDates = true;
  for (const uint32_t file : {0U, 1U}) {
    reader.setPlan(file, written);
  }

  // The first empty file gives its end, a unit of no bytes. The file with text
  // does not, nor does the empty file whose cache is not written.
  CHECK(readAll(reader) == std::vector<std::string>{"0@0/0:", "1@0/4:one\n"});
}

TEST_CASE("PlanSource goes on after a file that is missing") {
  MemoryFileSystem files;
  files.add("a", "one\n");
  files.add("b", "two\n");
  PlanSource reader(
      files,
      ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a", "gone", "b", "gone"}),
      8U);

  const std::vector<std::string> expected{
      "0@0/4:one\n", failure(1U, base::ERROR_CODE_NOT_FOUND), "2@0/4:two\n",
      failure(3U, base::ERROR_CODE_NOT_FOUND)};
  CHECK(readAll(reader) == expected);
}

TEST_CASE("PlanSource goes on after a file that stops being readable") {
  MemoryFileSystem files;
  files.add("bad", "one\ntwo\nthree\n");
  files.failFrom("bad", 4U);
  files.add("b", "four\n");
  PlanSource reader(
      files, ports::FileRefs::of(ports::VOLUME_ID_FILES, {"bad", "b"}), 4U);

  const std::vector<std::string> expected{
      "0@0/14:one\n", failure(0U, base::ERROR_CODE_IO), "1@0/5:four\n"};
  CHECK(readAll(reader) == expected);
}

}  // namespace
}  // namespace iv::logcat
