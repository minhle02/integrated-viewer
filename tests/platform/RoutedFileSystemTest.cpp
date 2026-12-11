#include <catch2/catch_test_macros.hpp>
#include <expected>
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
      const ports::FileRef& i_file) override {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       m_name + ":" + i_file.path.string()});
  }
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override {
    return m_name + ":" + i_file.path.string();
  }

 private:
  std::string m_name;
};

}  // namespace

TEST_CASE("A file goes to the file system of its volume") {
  Named files("files");
  Named captures("captures");
  RoutedFileSystem routed;
  routed.route(ports::VOLUME_ID_FILES, files);
  routed.route(ports::VOLUME_ID_CAPTURES, captures);

  CHECK(routed.identity({ports::VOLUME_ID_FILES, "a.log"}) == "files:a.log");
  // The path says nothing: only the volume does.
  CHECK(routed.identity({ports::VOLUME_ID_CAPTURES, "a.log"}) ==
        "captures:a.log");
  const auto opened = routed.open({ports::VOLUME_ID_CAPTURES, "a.log"});
  REQUIRE(!opened.has_value());
  CHECK(opened.error().message == "captures:a.log");
}

TEST_CASE("A file of a volume with no route is not found") {
  Named files("files");
  RoutedFileSystem routed;
  routed.route(ports::VOLUME_ID_FILES, files);

  const auto identity = routed.identity({ports::VOLUME_ID_HOST, "a.log"});
  REQUIRE(!identity.has_value());
  CHECK(identity.error().code == base::ERROR_CODE_NOT_FOUND);
  CHECK_FALSE(routed.open({ports::VOLUME_ID_HOST, "a.log"}).has_value());
}

}  // namespace iv::platform
