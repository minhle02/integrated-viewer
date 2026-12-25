// The launcher and the locator, with shell scripts standing in for adb.

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include "iv/platform/AdbLocator.h"
#include "iv/platform/ProcessServerLauncher.h"

namespace iv::platform {
namespace {

// A stand-in for adb: a shell script in a folder.
struct Script {
  std::string folder;
  std::string body;
};

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-adb-{}-{}", std::random_device{}(),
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

  // Makes the script, and returns its path.
  std::filesystem::path make(const Script& i_script) const {
    const std::filesystem::path folder = m_path / i_script.folder;
    std::filesystem::create_directories(folder);
    const std::filesystem::path file = folder / "adb";
    std::ofstream(file, std::ios::binary) << "#!/bin/sh\n"
                                          << i_script.body << "\n";
    std::filesystem::permissions(file, std::filesystem::perms::owner_all);
    return file;
  }

 private:
  std::filesystem::path m_path;
};

TEST_CASE("ProcessServerLauncher names adb start-server as the command") {
  const Folder folder;
  const auto adb = folder.make({"ok", ""});
  const ProcessServerLauncher launcher(adb);

  // Empty if there is no command, which the checks then find.
  const ports::Process command =
      launcher.startCommand().value_or(ports::Process{});

  CHECK(command.program == adb);
  CHECK(command.words == std::vector<std::string>{"start-server"});
}

TEST_CASE("ProcessServerLauncher has no command without an adb program") {
  const ProcessServerLauncher launcher(std::nullopt);

  CHECK_FALSE(launcher.startCommand().has_value());
}

TEST_CASE("AdbLocator takes the server's port from the environment") {
  CHECK(AdbLocator::serverPort("") == 5037U);
  CHECK(AdbLocator::serverPort("5038") == 5038U);
  CHECK(AdbLocator::serverPort("65535") == 65535U);
  for (const char* const wrong : {"0", "65536", "50a", " 5038", "-1"}) {
    CAPTURE(wrong);
    CHECK(AdbLocator::serverPort(wrong) == 5037U);
  }
}

TEST_CASE("AdbLocator looks in the chosen place, then in the usual ones") {
  const Folder folder;
  const auto chosen = folder.make({"chosen", ""});
  const auto sdk = folder.make({"sdk/platform-tools", ""});
  const auto home =
      folder.make({"home/Library/Android/sdk/platform-tools", ""});
  const auto onPath = folder.make({"bin", ""});
  const AdbSearch search{
      (folder.path() / "sdk").string(), (folder.path() / "home").string(),
      std::format("/nowhere::{}", (folder.path() / "bin").string())};

  CHECK(AdbLocator::find(chosen, search) == chosen);
  CHECK(AdbLocator::find(folder.path() / "no-adb", search) == std::nullopt);
  CHECK(AdbLocator::find(std::nullopt, search) == sdk);
  CHECK(AdbLocator::find(std::nullopt, {"", search.home, search.path}) == home);
  CHECK(AdbLocator::find(std::nullopt, {"", "", search.path}) == onPath);
  CHECK(AdbLocator::find(std::nullopt, {}) == std::nullopt);
}

}  // namespace
}  // namespace iv::platform
