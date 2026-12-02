#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <string_view>
#include <system_error>

#include "iv/platform/MappedFile.h"

namespace iv::platform {
namespace {

// A file with the given content, removed when the test ends.
class TempFile {
 public:
  explicit TempFile(const std::string_view i_content)
      : m_path(
            std::filesystem::temp_directory_path() /
            std::format(
                "iv-test-{}.bin",
                std::chrono::steady_clock::now().time_since_epoch().count())) {
    std::ofstream(m_path, std::ios::binary) << i_content;
  }
  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;
  ~TempFile() {
    std::error_code ignored;
    std::filesystem::remove(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

 private:
  std::filesystem::path m_path;
};

TEST_CASE("MappedFile gives the file's bytes") {
  const TempFile file("abcdef");
  const auto mapped = MappedFile::open(file.path());
  REQUIRE(mapped.has_value());
  REQUIRE((*mapped)->bytes().size() == 6U);
  REQUIRE((*mapped)->bytes().front() == std::byte{'a'});
  REQUIRE((*mapped)->bytes().back() == std::byte{'f'});
}

TEST_CASE("MappedFile gives no bytes for an empty file") {
  const TempFile file("");
  const auto mapped = MappedFile::open(file.path());
  REQUIRE(mapped.has_value());
  REQUIRE((*mapped)->bytes().empty());
}

TEST_CASE("MappedFile rejects what is not a file") {
  const auto missing = MappedFile::open("no-such-file");
  REQUIRE(!missing.has_value());
  REQUIRE(missing.error().code == base::ERROR_CODE_NOT_FOUND);

  const auto folder = MappedFile::open(std::filesystem::temp_directory_path());
  REQUIRE(!folder.has_value());
}

}  // namespace
}  // namespace iv::platform
