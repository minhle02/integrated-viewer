#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <system_error>

#include "iv/platform/FileConcat.h"

namespace iv::platform {
namespace {

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-concat-{}-{}", std::random_device{}(),
                           std::random_device{}())) {
    std::filesystem::create_directories(m_path);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

 private:
  std::filesystem::path m_path;
};

void write(const std::filesystem::path& i_path, const std::string& i_text) {
  std::ofstream(i_path, std::ios::binary) << i_text;
}

std::string read(const std::filesystem::path& i_path) {
  std::ifstream in(i_path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE("Files are joined in the order given") {
  const Folder folder;
  write(folder.path() / "b.log", "bb\n");
  write(folder.path() / "a.log", "aa\n");
  const auto saved = FileConcat::write(
      {folder.path() / "a.log", folder.path() / "b.log"},
      folder.path() / "out.log");
  REQUIRE(saved.has_value());
  CHECK(*saved == 6U);
  CHECK(read(folder.path() / "out.log") == "aa\nbb\n");
  // No file of the work is left.
  CHECK_FALSE(std::filesystem::exists(folder.path() / "out.log.part"));
}

TEST_CASE("A file of several pieces, with any bytes, is copied whole") {
  const Folder folder;
  std::string big;
  for (size_t i = 0U; i < 3U * 1024U * 1024U + 17U; ++i) {
    big.push_back(static_cast<char>(i % 251U));  // includes zero bytes
  }
  write(folder.path() / "big.bin", big);
  write(folder.path() / "small.bin", std::string("\0\r\n", 3));
  const auto saved =
      FileConcat::write({folder.path() / "big.bin", folder.path() / "small.bin"},
                        folder.path() / "out.bin");
  REQUIRE(saved.has_value());
  CHECK(*saved == big.size() + 3U);
  CHECK(read(folder.path() / "out.bin") == big + std::string("\0\r\n", 3));
}

TEST_CASE("An existing file is replaced") {
  const Folder folder;
  write(folder.path() / "in.log", "new");
  write(folder.path() / "out.log", "old and longer than the new");
  REQUIRE(FileConcat::write({folder.path() / "in.log"},
                            folder.path() / "out.log")
              .has_value());
  CHECK(read(folder.path() / "out.log") == "new");
}

TEST_CASE("A file may not be saved over a source, however it is spelled") {
  const Folder folder;
  write(folder.path() / "in.log", "keep me");
  const auto direct = FileConcat::write({folder.path() / "in.log"},
                                        folder.path() / "in.log");
  CHECK_FALSE(direct.has_value());
  const auto spelled =
      FileConcat::write({folder.path() / "in.log"},
                        folder.path() / "." / "in.log");
  CHECK_FALSE(spelled.has_value());
  CHECK(read(folder.path() / "in.log") == "keep me");
}

TEST_CASE("A source that is not there fails, and leaves the old file alone") {
  const Folder folder;
  write(folder.path() / "in.log", "x");
  write(folder.path() / "out.log", "old");
  const auto saved = FileConcat::write(
      {folder.path() / "in.log", folder.path() / "missing.log"},
      folder.path() / "out.log");
  REQUIRE_FALSE(saved.has_value());
  CHECK(saved.error().code == base::ERROR_CODE_NOT_FOUND);
  CHECK(read(folder.path() / "out.log") == "old");
  CHECK_FALSE(std::filesystem::exists(folder.path() / "out.log.part"));
}

TEST_CASE("A destination in a folder that is not there fails") {
  const Folder folder;
  write(folder.path() / "in.log", "x");
  const auto saved = FileConcat::write({folder.path() / "in.log"},
                                       folder.path() / "nowhere" / "out.log");
  CHECK_FALSE(saved.has_value());
}

TEST_CASE("Nothing to save is an error") {
  const Folder folder;
  CHECK_FALSE(FileConcat::write({}, folder.path() / "out.log").has_value());
}

}  // namespace iv::platform
