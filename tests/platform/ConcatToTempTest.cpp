#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <system_error>

#include "iv/platform/ConcatToTemp.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/FileRefs.h"

namespace iv::platform {
namespace {

class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-concat-temp-{}-{}", std::random_device{}(),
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

TEST_CASE("ConcatToTemp joins files, in the order given, into a new file") {
  const Folder folder;
  write(folder.path() / "b.log", "bb\n");
  write(folder.path() / "a.log", "aa\n");
  StdFileSystem files;
  DiskTempFileStore target(folder.path() / "saves", "save");

  const auto joined = ConcatToTemp::run(
      files,
      ports::FileRefs::of(ports::VOLUME_ID_FILES,
                          {folder.path() / "a.log", folder.path() / "b.log"}),
      target);
  REQUIRE(joined.has_value());
  CHECK(joined->bytes == 6U);
  CHECK(read(joined->path) == "aa\nbb\n");
  CHECK(joined->path.filename().string().starts_with("save-"));
}

TEST_CASE("ConcatToTemp copies a file of many pieces, with any bytes") {
  const Folder folder;
  std::string big;
  for (size_t i = 0U; i < 2U * 1024U * 1024U + 5U; ++i) {
    big.push_back(static_cast<char>(i % 253U));
  }
  write(folder.path() / "big.bin", big);
  StdFileSystem files;
  DiskTempFileStore target(folder.path() / "saves", "save");

  const auto joined = ConcatToTemp::run(
      files,
      ports::FileRefs::of(ports::VOLUME_ID_FILES, {folder.path() / "big.bin"}),
      target);
  REQUIRE(joined.has_value());
  CHECK(joined->bytes == big.size());
  CHECK(read(joined->path) == big);
}

TEST_CASE("ConcatToTemp leaves no file when a source cannot be read") {
  const Folder folder;
  write(folder.path() / "a.log", "aa\n");
  StdFileSystem files;
  DiskTempFileStore target(folder.path() / "saves", "save");

  const auto joined = ConcatToTemp::run(
      files,
      ports::FileRefs::of(
          ports::VOLUME_ID_FILES,
          {folder.path() / "a.log", folder.path() / "missing.log"}),
      target);
  REQUIRE_FALSE(joined.has_value());
  const auto left = target.list();
  REQUIRE(left.has_value());
  CHECK(left->empty());
}

TEST_CASE("ConcatToTemp has nothing to do with no sources") {
  const Folder folder;
  StdFileSystem files;
  DiskTempFileStore target(folder.path() / "saves", "save");
  CHECK_FALSE(ConcatToTemp::run(files, {}, target).has_value());
}

}  // namespace iv::platform
