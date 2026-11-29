#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <system_error>

#include "iv/platform/StdFileSystem.h"

namespace iv::platform {
namespace {

// A file holding "abcdef", removed when the test ends.
class TempFile {
 public:
  TempFile()
      : m_path(
            std::filesystem::temp_directory_path() /
            std::format(
                "iv-test-{}.log",
                std::chrono::steady_clock::now().time_since_epoch().count())) {
    std::ofstream(m_path, std::ios::binary) << "abcdef";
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

TEST_CASE("StdFileSystem reads from any offset") {
  const TempFile file;
  StdFileSystem files;
  const auto source = files.open(file.path());
  REQUIRE(source.has_value());
  REQUIRE((*source)->size() == 6U);

  std::array<std::byte, 4> buffer{};
  const auto tail = (*source)->read(4U, buffer);
  REQUIRE(tail.has_value());
  REQUIRE(*tail == 2U);
  REQUIRE(buffer[0] == std::byte{'e'});

  const auto head = (*source)->read(0U, buffer);
  REQUIRE(head.has_value());
  REQUIRE(*head == 4U);
  REQUIRE(buffer[0] == std::byte{'a'});

  const auto pastEnd = (*source)->read(6U, buffer);
  REQUIRE(pastEnd.has_value());
  REQUIRE(*pastEnd == 0U);
}

TEST_CASE("StdFileSystem reports a missing file") {
  StdFileSystem files;
  const auto source = files.open("does-not-exist.log");
  REQUIRE_FALSE(source.has_value());
  REQUIRE(source.error().code == base::ERROR_CODE_NOT_FOUND);
}

}  // namespace
}  // namespace iv::platform
