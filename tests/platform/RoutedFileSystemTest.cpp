#include <catch2/catch_test_macros.hpp>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include "iv/platform/RoutedFileSystem.h"

namespace iv::platform {
namespace {

// A file system that answers with its own name, and opens nothing.
class Named final : public ports::FileSystem {
 public:
  explicit Named(std::string i_name) : m_name(std::move(i_name)) {}

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       m_name + ":" + i_path.string()});
  }
  std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_path) override {
    return m_name + ":" + i_path.string();
  }

 private:
  std::string m_name;
};

}  // namespace

TEST_CASE("Paths inside a routed folder go to its file system") {
  Named fallback("picked");
  Named captures("captures");
  RoutedFileSystem files(fallback);
  files.route("temp-live-run", captures);

  CHECK(files.identity("temp-live-run/logcat-1.log") ==
        "captures:temp-live-run/logcat-1.log");
  CHECK(files.identity("temp-live-run/deep/er.log") ==
        "captures:temp-live-run/deep/er.log");
  const auto opened = files.open("temp-live-run/logcat-1.log");
  REQUIRE(!opened.has_value());
  CHECK(opened.error().message == "captures:temp-live-run/logcat-1.log");
}

TEST_CASE("Other paths go to the fallback") {
  Named fallback("picked");
  Named captures("captures");
  RoutedFileSystem files(fallback);
  files.route("temp-live-run", captures);

  CHECK(files.identity("/picked/3/a.log") == "picked:/picked/3/a.log");
  // Not the folder itself, and not a folder that only starts the same.
  CHECK(files.identity("temp-live-run") == "picked:temp-live-run");
  CHECK(files.identity("temp-live-run-2/a.log") ==
        "picked:temp-live-run-2/a.log");
  CHECK(files.identity("other/temp-live-run/a.log") ==
        "picked:other/temp-live-run/a.log");
}

TEST_CASE("The first route that fits decides, and none leaves the fallback") {
  Named fallback("picked");
  Named wide("wide");
  Named narrow("narrow");
  RoutedFileSystem files(fallback);
  CHECK(files.identity("a/b/c.log") == "picked:a/b/c.log");
  files.route("a/b", narrow);
  files.route("a", wide);
  CHECK(files.identity("a/b/c.log") == "narrow:a/b/c.log");
  CHECK(files.identity("a/x.log") == "wide:a/x.log");
}

}  // namespace iv::platform
