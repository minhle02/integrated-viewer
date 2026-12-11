#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <string>

#include "BlockList.h"
#include "LayeredText.h"

namespace iv::logcat {
namespace {

// Which file a block is of, where in it, and how many lines it has.
struct BlockSpec {
  uint32_t file = 0U;
  uint64_t offset = 0U;
  uint32_t lines = 0U;
};

LayeredBlock blockOf(const BlockSpec& i_spec) {
  std::string text;
  for (uint32_t line = 0U; line < i_spec.lines; ++line) {
    text += "11-29 09:21:04.103  1  2 D Tag: message\n";
  }
  return layeredBlockOf(BlockPosition{i_spec.file, i_spec.offset, 0U}, text);
}

TEST_CASE("BlockList numbers the lines of each file") {
  BlockList blocks(3U);
  blocks.commit(blockOf({0U, 0U, 2U}), false);
  blocks.commit(blockOf({0U, 82U, 3U}), false);
  const BlockChange last = blocks.commit(blockOf({2U, 0U, 4U}), false);

  CHECK(blocks.size() == 3U);
  CHECK(blocks.at(1U)->position.firstLine == 2U);
  CHECK(last.index == 2U);
  CHECK(last.before == nullptr);
  CHECK(last.after->position.firstLine == 0U);
  CHECK(blocks.lastFile() == 2U);
  CHECK(blocks.fileStart(2U) == 5U);
  CHECK(blocks.lineCount() == 9U);
  CHECK(blocks.addedSize() == last.after->byteCount);
}

TEST_CASE("BlockList puts what comes after a tail in its place") {
  BlockList blocks(1U);
  blocks.commit(blockOf({0U, 0U, 2U}), false);
  const BlockChange tail = blocks.commit(blockOf({0U, 82U, 1U}), true);
  const BlockChange longer = blocks.commit(blockOf({0U, 82U, 3U}), false);

  CHECK(blocks.size() == 2U);
  CHECK(longer.index == 1U);
  CHECK(longer.before == tail.after);
  CHECK(longer.after == blocks.at(1U));
  CHECK(longer.after->position.firstLine == 2U);
  CHECK(blocks.lineCount() == 5U);

  // The one that was whole is not replaced by the next.
  blocks.commit(blockOf({0U, 82U + longer.after->byteCount, 1U}), false);
  CHECK(blocks.size() == 3U);
}

TEST_CASE("BlockList knows a block that was replaced") {
  BlockList blocks(1U);
  const BlockChange tail = blocks.commit(blockOf({0U, 0U, 1U}), true);
  CHECK(blocks.isCurrent(0U, *tail.after));

  blocks.commit(blockOf({0U, 0U, 2U}), false);
  CHECK_FALSE(blocks.isCurrent(0U, *tail.after));
}

}  // namespace
}  // namespace iv::logcat
