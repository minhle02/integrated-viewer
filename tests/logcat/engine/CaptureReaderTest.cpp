#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "CaptureReader.h"
#include "MemoryTempFileStore.h"

namespace iv::logcat {
namespace {

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

// Reads until the reader has no more for now, checking that each block starts
// where the last one ended.
std::string readAll(CaptureReader& o_reader, uint64_t& o_offset) {
  std::string text;
  std::vector<std::byte> buffer;
  while (true) {
    const auto block = o_reader.next(buffer);
    REQUIRE(block.has_value());
    if (!*block) {
      return text;
    }
    CHECK((*block)->fileIndex == 0U);
    CHECK((*block)->offset == o_offset);
    o_offset += (*block)->bytes.size();
    text += textOf((*block)->bytes);
  }
}

TEST_CASE("CaptureReader goes on from where it was as the file grows") {
  MemoryTempFileStore store;
  auto file = store.create();
  REQUIRE(file.has_value());
  CaptureReader reader(store, {ports::VOLUME_ID_CAPTURES, (*file)->path()},
                       16U);
  uint64_t offset = 0U;
  CHECK(readAll(reader, offset).empty());  // nothing yet, and nothing opened

  std::string all;
  // Short lines, lines longer than a block, and several at once.
  for (const std::string piece :
       {"one\n", "two\nthree\n", "a line that is longer than a block\n",
        "x\ny\nz\nand more than sixteen bytes of them\n", "last, unfinished"}) {
    const auto appended = (*file)->append(std::as_bytes(std::span(piece)));
    REQUIRE(appended.has_value());
    all += piece;
    reader.extendTo(all.size());

    CHECK(readAll(reader, offset) == piece);
    CHECK(offset == all.size());
  }
}

TEST_CASE("CaptureReader reads no further than it is told") {
  MemoryTempFileStore store;
  auto file = store.create();
  REQUIRE(file.has_value());
  const std::string text = "one\ntwo\nthree\n";
  REQUIRE((*file)->append(std::as_bytes(std::span(text))).has_value());
  CaptureReader reader(store, {ports::VOLUME_ID_CAPTURES, (*file)->path()},
                       1024U);
  uint64_t offset = 0U;

  reader.extendTo(8U);
  CHECK(readAll(reader, offset) == "one\ntwo\n");

  reader.extendTo(text.size());
  CHECK(readAll(reader, offset) == "three\n");
}

TEST_CASE("CaptureReader fails once if the file is not as long as said") {
  MemoryTempFileStore store;
  auto file = store.create();
  REQUIRE(file.has_value());
  const std::string text = "one\n";
  REQUIRE((*file)->append(std::as_bytes(std::span(text))).has_value());
  CaptureReader reader(store, {ports::VOLUME_ID_CAPTURES, (*file)->path()},
                       1024U);
  reader.extendTo(100U);
  std::vector<std::byte> buffer;

  const auto broken = reader.next(buffer);
  REQUIRE_FALSE(broken.has_value());
  CHECK(broken.error().error.message == "the capture is shorter than it was");

  reader.extendTo(200U);
  const auto after = reader.next(buffer);
  REQUIRE(after.has_value());
  CHECK_FALSE(after->has_value());
}

TEST_CASE("CaptureReader reports a file that cannot be opened") {
  MemoryTempFileStore store;
  CaptureReader reader(store, {ports::VOLUME_ID_CAPTURES, "missing"}, 1024U);
  std::vector<std::byte> buffer;
  reader.extendTo(10U);

  const auto block = reader.next(buffer);

  REQUIRE_FALSE(block.has_value());
  CHECK(block.error().error.code == base::ERROR_CODE_NOT_FOUND);
}

}  // namespace
}  // namespace iv::logcat
