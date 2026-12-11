#include <algorithm>
#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "iv/platform/BrowserFileSystem.h"

// In BrowserTestFiles.js.
extern "C" uint32_t ivTestAddFile(const char* i_text, const uint32_t i_length);

namespace iv::platform {
namespace {

PickedFile addBytes(const std::string& i_bytes) {
  const auto size = static_cast<uint32_t>(i_bytes.size());
  return {ivTestAddFile(i_bytes.data(), size), size};
}

std::string asString(const std::span<const std::byte> i_bytes) {
  std::string text(i_bytes.size(), '\0');
  std::ranges::transform(i_bytes, text.begin(), [](const std::byte i_byte) {
    return static_cast<char>(i_byte);
  });
  return text;
}

TEST_CASE("PickedFiles keeps the name in the path it gives") {
  PickedFiles files;
  const auto first = files.add({3U, 6U}, "main.log");
  const auto second = files.add({4U, 7U}, "main.log");

  REQUIRE(first.filename() == "main.log");
  REQUIRE(first != second);
  // A file that is not found reads as zeroes, which these do not match.
  REQUIRE(files.find(first).value_or(PickedFile{}).size == 6U);
  REQUIRE(files.find(second).value_or(PickedFile{}).browserId == 4U);
  REQUIRE_FALSE(files.find("/picked/5/main.log").has_value());
}

TEST_CASE("BrowserFileSystem refuses a path that was not picked") {
  const PickedFiles files;
  BrowserFileSystem fileSystem(files);

  const auto source =
      fileSystem.open({ports::VOLUME_ID_FILES, "/picked/0/missing.log"});

  REQUIRE_FALSE(source.has_value());
  REQUIRE(source.error().code == base::ERROR_CODE_NOT_FOUND);
}

TEST_CASE("BrowserFileSystem reads from any offset") {
  PickedFiles files;
  const auto path = files.add(addBytes("abcdef"), "six.log");
  BrowserFileSystem fileSystem(files);
  const auto source = fileSystem.open({ports::VOLUME_ID_FILES, path});
  REQUIRE(source.has_value());
  REQUIRE((*source)->size() == 6U);

  std::array<std::byte, 4> buffer{};
  const auto middle = (*source)->read(1U, buffer);
  REQUIRE(middle.has_value());
  REQUIRE(asString(std::span(buffer).first(*middle)) == "bcde");

  const auto tail = (*source)->read(4U, buffer);
  REQUIRE(tail.has_value());
  REQUIRE(asString(std::span(buffer).first(*tail)) == "ef");

  const auto past = (*source)->read(6U, buffer);
  REQUIRE(past.has_value());
  REQUIRE(*past == 0U);
}

TEST_CASE("BrowserFileSystem: the identity is of the size and the edges") {
  const std::string text(5000U, 'a');
  std::string edge = text;
  edge[4500] = 'b';
  std::string middle = text;
  middle[2500] = 'b';
  PickedFiles files;
  const auto first = files.add(addBytes(text), "a.log");
  const auto edged = files.add(addBytes(edge), "a.log");
  const auto middled = files.add(addBytes(middle), "a.log");
  const auto longer = files.add(addBytes(text + "a"), "a.log");
  BrowserFileSystem fileSystem(files);
  const auto identityOf = [&fileSystem](const std::filesystem::path& i_path) {
    const auto identity = fileSystem.identity({ports::VOLUME_ID_FILES, i_path});
    REQUIRE(identity.has_value());
    return *identity;
  };

  CHECK(identityOf(edged) != identityOf(first));
  CHECK(identityOf(longer) != identityOf(first));
  CHECK(identityOf(middled) == identityOf(first));  // the middle is not read
  CHECK_FALSE(
      fileSystem.identity({ports::VOLUME_ID_FILES, "/picked/0/missing.log"})
          .has_value());
}

TEST_CASE("BrowserFileSystem reports a read that fails") {
  PickedFiles files;
  // No File under this id, as when the browser can no longer read one.
  const auto gone = files.add({1000000U, 6U}, "gone.log");
  // Shorter than when it was picked.
  const auto shortened = files.add({addBytes("").browserId, 6U}, "short.log");
  BrowserFileSystem fileSystem(files);
  std::array<std::byte, 4> buffer{};

  for (const auto& path : {gone, shortened}) {
    const auto source = fileSystem.open({ports::VOLUME_ID_FILES, path});
    REQUIRE(source.has_value());
    const auto read = (*source)->read(0U, buffer);
    REQUIRE_FALSE(read.has_value());
    REQUIRE(read.error().code == base::ERROR_CODE_IO);
  }
}

TEST_CASE("BrowserFileSystem answers several threads at once") {
  constexpr uint32_t THREAD_COUNT = 6U;
  constexpr uint32_t READ_COUNT = 50U;
  constexpr size_t FILE_SIZE = size_t{1} << 20U;
  std::string bytes(FILE_SIZE, ' ');
  for (size_t index = 0U; index < bytes.size(); ++index) {
    bytes[index] = static_cast<char>('a' + (index % 23U));
  }
  PickedFiles files;
  const auto path = files.add(addBytes(bytes), "large.log");
  BrowserFileSystem fileSystem(files);

  std::atomic<uint32_t> wrong = 0U;
  {
    std::vector<std::jthread> threads;
    threads.reserve(THREAD_COUNT);
    for (uint32_t thread = 0U; thread < THREAD_COUNT; ++thread) {
      threads.emplace_back([&fileSystem, &path, &bytes, &wrong, thread] {
        const auto source = fileSystem.open({ports::VOLUME_ID_FILES, path});
        std::vector<std::byte> buffer(4096U);
        for (uint32_t read = 0U; read < READ_COUNT; ++read) {
          const size_t offset = ((thread * 7919U) + (read * 104729U)) %
                                (bytes.size() - buffer.size());
          const auto count = (*source)->read(offset, buffer);
          if (!count || *count != buffer.size() ||
              asString(buffer) != bytes.substr(offset, buffer.size())) {
            ++wrong;
          }
        }
      });
    }
  }  // joins them

  REQUIRE(wrong == 0U);
}

}  // namespace
}  // namespace iv::platform
