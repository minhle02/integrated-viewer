#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "iv/platform/DiskKvBackend.h"
#include "iv/ports/KvBackend.h"

namespace iv::platform {
namespace {

// The text of a section, or "<none>" if there is none or it cannot be read.
std::string textOf(ports::KvBackend& o_backend,
                   const std::string_view i_section) {
  const auto loaded = o_backend.load(i_section);
  if (!loaded.has_value()) {
    return "<none>";
  }
  if (!loaded->has_value()) {
    return "<none>";
  }
  return **loaded;
}

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-kv-{}-{}", std::random_device{}(),
                           std::random_device{}())) {}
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

std::string read(const std::filesystem::path& i_path) {
  const std::ifstream file(i_path, std::ios::binary);
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

void write(const std::filesystem::path& i_path, const std::string& i_text) {
  std::filesystem::create_directories(i_path.parent_path());
  std::ofstream(i_path, std::ios::binary) << i_text;
}

TEST_CASE("DiskKvBackend: a folder that does not exist has no sections") {
  const Folder folder;
  DiskKvBackend backend(folder.path() / "profiles" / "default");
  CHECK(backend.list().empty());
  const auto loaded = backend.load("logcat.ui");
  REQUIRE(loaded.has_value());
  CHECK_FALSE(loaded->has_value());
}

TEST_CASE("DiskKvBackend: a save makes the folder and the file") {
  const Folder folder;
  const std::filesystem::path profile = folder.path() / "profiles" / "default";
  DiskKvBackend backend(profile);
  REQUIRE(backend.save({.name = "logcat.ui", .text = "a = 1\n"}).has_value());
  CHECK(read(profile / "logcat.ui.toml") == "a = 1\n");
  const auto loaded = backend.load("logcat.ui");
  REQUIRE(loaded.has_value());
  CHECK(*loaded == std::optional<std::string>("a = 1\n"));
}

TEST_CASE("DiskKvBackend: a save replaces the file and leaves nothing else") {
  const Folder folder;
  DiskKvBackend backend(folder.path());
  REQUIRE(backend.save({.name = "a.b", .text = "one = 1\n"}).has_value());
  REQUIRE(backend.save({.name = "a.b", .text = "two = 2\n"}).has_value());
  CHECK(read(folder.path() / "a.b.toml") == "two = 2\n");
  size_t files = 0U;
  for (const auto& entry : std::filesystem::directory_iterator(folder.path())) {
    static_cast<void>(entry);
    ++files;
  }
  CHECK(files == 1U);
}

TEST_CASE("DiskKvBackend: text keeps its bytes") {
  const Folder folder;
  DiskKvBackend backend(folder.path());
  const std::string text = "a = '\\d+\r\n'\nb = \"\xE6\x97\xA5\"\n";
  REQUIRE(backend.save({.name = "a.b", .text = text}).has_value());
  CHECK(textOf(backend, "a.b") == text);
}

TEST_CASE("DiskKvBackend: it lists the sections and nothing else") {
  const Folder folder;
  write(folder.path() / "a.one.toml", "x = 1\n");
  write(folder.path() / "a.two.toml", "x = 2\n");
  write(folder.path() / "a.two.bad", "x = = 2\n");
  write(folder.path() / "notes.txt", "hi");
  std::filesystem::create_directories(folder.path() / "dir.toml");
  DiskKvBackend backend(folder.path());
  std::vector<std::string> names = backend.list();
  std::ranges::sort(names);
  CHECK(names == std::vector<std::string>{"a.one", "a.two"});
}

TEST_CASE("DiskKvBackend: a failed save leaves the old file") {
  const Folder folder;
  DiskKvBackend backend(folder.path());
  REQUIRE(backend.save({.name = "a.b", .text = "old = 1\n"}).has_value());
  // Another section's name is a folder that is not empty: it cannot be
  // replaced.
  write(folder.path() / "a.c.toml" / "inside", "x");
  const auto failed = backend.save({.name = "a.c", .text = "new = 1\n"});
  REQUIRE_FALSE(failed.has_value());
  CHECK(failed.error().code == base::ERROR_CODE_IO);
  CHECK(read(folder.path() / "a.b.toml") == "old = 1\n");
  // No file of the failed save is left.
  size_t others = 0U;
  for (const auto& entry : std::filesystem::directory_iterator(folder.path())) {
    const std::string name = entry.path().filename().string();
    if (name != "a.b.toml" && name != "a.c.toml") {
      ++others;
    }
  }
  CHECK(others == 0U);
}

TEST_CASE("DiskKvBackend: a save fails if the folder cannot be made") {
  const Folder folder;
  write(folder.path() / "profile", "a file, not a folder");
  DiskKvBackend backend(folder.path() / "profile");
  CHECK_FALSE(backend.save({.name = "a.b", .text = "x = 1\n"}).has_value());
  CHECK(read(folder.path() / "profile") == "a file, not a folder");
}

TEST_CASE(
    "DiskKvBackend: setAside renames the file, and replaces an old .bad") {
  const Folder folder;
  write(folder.path() / "a.b.toml", "bad = = 1\n");
  write(folder.path() / "a.b.bad", "older\n");
  DiskKvBackend backend(folder.path());
  backend.setAside("a.b");
  CHECK_FALSE(std::filesystem::exists(folder.path() / "a.b.toml"));
  CHECK(read(folder.path() / "a.b.bad") == "bad = = 1\n");
  CHECK(backend.list().empty());
  backend.setAside("a.none");  // nothing to do
}

TEST_CASE("DiskKvBackend: a name that is not a section is refused") {
  const Folder folder;
  DiskKvBackend backend(folder.path() / "profile");
  CHECK_FALSE(
      backend.save({.name = "../outside", .text = "x = 1\n"}).has_value());
  CHECK_FALSE(backend.save({.name = "a/b", .text = "x = 1\n"}).has_value());
  CHECK_FALSE(backend.save({.name = "", .text = "x = 1\n"}).has_value());
  CHECK_FALSE(backend.load("..\\outside").has_value());
  CHECK_FALSE(std::filesystem::exists(folder.path() / "outside.toml"));
}

TEST_CASE("DiskKvBackend: a file far larger than a section is an error") {
  const Folder folder;
  write(folder.path() / "a.b.toml", std::string(2U << 20U, 'x'));
  DiskKvBackend backend(folder.path());
  CHECK_FALSE(backend.load("a.b").has_value());
}

}  // namespace
}  // namespace iv::platform
