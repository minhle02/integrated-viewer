#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MemoryByteSource.h"
#include "iv/logcat/engine/BlockReader.h"

namespace iv::logcat {
namespace {

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text += static_cast<char>(byte);
  }
  return text;
}

// Reads everything and returns the blocks as text, checking their offsets.
std::vector<std::string> readBlocks(BlockReader& o_reader) {
  std::vector<std::string> blocks;
  std::vector<std::byte> buffer;
  uint64_t expectedOffset = 0U;
  while (true) {
    const auto result = o_reader.next(buffer);
    REQUIRE(result.has_value());
    const auto block = result.value_or(std::nullopt);
    if (!block) {
      return blocks;
    }
    CHECK(block->offset == expectedOffset);
    REQUIRE_FALSE(block->bytes.empty());
    const std::string text = textOf(block->bytes);
    expectedOffset += text.size();
    blocks.push_back(text);
  }
}

std::vector<std::string> blocksOf(const std::string_view i_content,
                                  const size_t i_blockSize) {
  MemoryByteSource source{std::string(i_content)};
  BlockReader reader(source, i_blockSize);
  return readBlocks(reader);
}

TEST_CASE("BlockReader returns no block for an empty source") {
  CHECK(blocksOf("", 8U).empty());
}

TEST_CASE("BlockReader keeps a line that crosses a block boundary whole") {
  const std::vector<std::string> expected{"one\ntwo\n", "three\n"};

  CHECK(blocksOf("one\ntwo\nthree\n", 10U) == expected);
}

TEST_CASE("BlockReader returns a last line without a newline") {
  const std::vector<std::string> expected{"one\n", "two"};

  CHECK(blocksOf("one\ntwo", 5U) == expected);
}

TEST_CASE("BlockReader returns a line longer than a block whole") {
  // The buffer grows to fit the long line, and then has room for "b" too.
  const std::vector<std::string> expected{"a\n", "0123456789abcdefghij\nb\n"};

  const auto blocks = blocksOf("a\n0123456789abcdefghij\nb\n", 4U);

  CHECK(blocks == expected);
}

TEST_CASE("BlockReader does not split carriage return and newline") {
  const std::vector<std::string> expected{"ab\r\n", "cd\r\n"};

  CHECK(blocksOf("ab\r\ncd\r\n", 5U) == expected);
}

TEST_CASE("BlockReader loses nothing, whatever the sizes") {
  const size_t blockSize = GENERATE(size_t{1}, size_t{7}, size_t{64});
  const size_t readSize = GENERATE(size_t{1}, size_t{3}, size_t{1000});
  CAPTURE(blockSize, readSize);

  std::string content;
  for (size_t number = 0U; number < 100U; ++number) {
    content += std::string(number * 13U % 31U, 'x') + "\n";
  }
  content += "last";
  MemoryByteSource source(content);
  source.limitReads(readSize);
  BlockReader reader(source, blockSize);

  std::string joined;
  const std::vector<std::string> blocks = readBlocks(reader);
  for (size_t index = 0U; index < blocks.size(); ++index) {
    if (index + 1U < blocks.size()) {
      CHECK(blocks[index].back() == '\n');
    }
    joined += blocks[index];
  }

  CHECK(joined == content);
}

TEST_CASE("BlockReader keeps earlier blocks valid in other buffers") {
  MemoryByteSource source("one\ntwo\nthree\n");
  BlockReader reader(source, 6U);
  std::vector<std::byte> firstBuffer;
  std::vector<std::byte> secondBuffer;
  std::vector<std::byte> thirdBuffer;

  const auto first = reader.next(firstBuffer).value_or(std::nullopt);
  const auto second = reader.next(secondBuffer).value_or(std::nullopt);
  const auto third = reader.next(thirdBuffer).value_or(std::nullopt);

  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  REQUIRE(third.has_value());
  CHECK(textOf(first.value_or(Block{}).bytes) == "one\n");
  CHECK(textOf(second.value_or(Block{}).bytes) == "two\n");
  CHECK(textOf(third.value_or(Block{}).bytes) == "three\n");
}

TEST_CASE("BlockReader goes back to the block size after a long line") {
  MemoryByteSource source("0123456789\nab\ncd\nef\n");
  BlockReader reader(source, 4U);
  std::vector<std::byte> buffer;

  REQUIRE(reader.next(buffer).has_value());
  CHECK(buffer.size() > 4U);
  while (reader.next(buffer).value_or(std::nullopt)) {
  }

  CHECK(buffer.size() == 4U);
}

TEST_CASE("BlockReader passes on a read error") {
  MemoryByteSource source("one\ntwo\nthree\n");
  source.failFrom(8U);
  BlockReader reader(source, 8U);

  std::vector<std::byte> buffer;
  const auto first = reader.next(buffer);
  REQUIRE(first.has_value());
  const auto second = reader.next(buffer);

  REQUIRE_FALSE(second.has_value());
  CHECK(second.error().code == base::ERROR_CODE_IO);
}

}  // namespace
}  // namespace iv::logcat
