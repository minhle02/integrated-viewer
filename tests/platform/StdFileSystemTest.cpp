#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <system_error>

#include "iv/platform/StdFileSystem.h"

namespace iv::platform {
namespace {

// A file, removed when the test ends.
class TempFile {
 public:
  explicit TempFile(const std::string& i_content = "abcdef")
      : m_path(
            std::filesystem::temp_directory_path() /
            std::format(
                "iv-test-{}.log",
                std::chrono::steady_clock::now().time_since_epoch().count())) {
    write(i_content);
  }
  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;
  ~TempFile() {
    std::error_code ignored;
    std::filesystem::remove(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

  // Writes it again, and keeps its time.
  void write(const std::string& i_content) const {
    std::error_code status;
    const auto time = std::filesystem::last_write_time(m_path, status);
    std::ofstream(m_path, std::ios::binary | std::ios::trunc) << i_content;
    if (!status) {
      std::filesystem::last_write_time(m_path, time);
    }
  }

 private:
  std::filesystem::path m_path;
};

TEST_CASE("StdFileSystem reads from any offset") {
  const TempFile file;
  StdFileSystem files;
  const auto source = files.open({ports::VOLUME_ID_FILES, file.path()});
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
  const auto source =
      files.open({ports::VOLUME_ID_FILES, "does-not-exist.log"});
  REQUIRE_FALSE(source.has_value());
  REQUIRE(source.error().code == base::ERROR_CODE_NOT_FOUND);
}

// The identity of the file as it is now.
std::string identityOf(const TempFile& i_file) {
  StdFileSystem files;
  const auto identity = files.identity({ports::VOLUME_ID_FILES, i_file.path()});
  REQUIRE(identity.has_value());
  return *identity;
}

TEST_CASE("StdFileSystem: what tells a file from another changes identity") {
  const std::string text(5000U, 'a');
  const TempFile file(text);
  const std::string first = identityOf(file);
  CHECK(identityOf(file) == first);

  std::string changed = text;
  changed[10] = 'b';  // in the first 1,000 bytes
  file.write(changed);
  CHECK(identityOf(file) != first);

  changed = text;
  changed[4500] = 'b';  // in the last 1,000 bytes
  file.write(changed);
  CHECK(identityOf(file) != first);

  file.write(text + "a");  // the size
  CHECK(identityOf(file) != first);

  // A byte in the middle is not read.
  changed = text;
  changed[2500] = 'b';
  file.write(changed);
  CHECK(identityOf(file) == first);

  // The time.
  std::filesystem::last_write_time(
      file.path(),
      std::filesystem::last_write_time(file.path()) + std::chrono::hours(1));
  CHECK(identityOf(file) != first);
}

TEST_CASE("StdFileSystem: the identity of a short file, an empty one, none") {
  const TempFile file("short");
  CHECK_FALSE(identityOf(file).empty());
  file.write("");
  CHECK_FALSE(identityOf(file).empty());
  StdFileSystem files;
  CHECK_FALSE(files.identity({ports::VOLUME_ID_FILES, "does-not-exist.log"})
                  .has_value());
}

}  // namespace
}  // namespace iv::platform
