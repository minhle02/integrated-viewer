// The starter of programs that run on by themselves, with a shell script that
// writes down the words it was given.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "iv/platform/ProcessStarter.h"

namespace iv::platform {
namespace {

// A folder of its own, removed when the test ends.
class Folder {
 public:
  Folder()
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-start-{}-{}", std::random_device{}(),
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

// A program that writes its words, one a line, into i_out, then a last line.
std::filesystem::path recorder(const Folder& i_folder,
                               const std::filesystem::path& i_out) {
  const std::filesystem::path file = i_folder.path() / "program";
  std::ofstream(file) << "#!/bin/sh\n"
                      << "for word in \"$@\"; do echo \"$word\"; done > '"
                      << i_out.string() << ".part'\n"
                      << "mv '" << i_out.string() << ".part' '"
                      << i_out.string() << "'\n";
  std::filesystem::permissions(file, std::filesystem::perms::owner_all);
  return file;
}

// The lines of i_file once it is there, or none after 10 seconds.
std::vector<std::string> linesOf(const std::filesystem::path& i_file) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!std::filesystem::exists(i_file) &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  std::ifstream stream(i_file);
  std::vector<std::string> lines;
  for (std::string line; std::getline(stream, line);) {
    lines.push_back(line);
  }
  return lines;
}

}  // namespace

TEST_CASE("ProcessStarter: the program gets the words as they are") {
  const Folder folder;
  const std::filesystem::path out = folder.path() / "words";
  ProcessStarter starter;
  const std::vector<std::string> words{"--fork", "v=1&serial=a b&tag=%25",
                                       "로그"};
  REQUIRE(starter.start(recorder(folder, out), words).has_value());
  CHECK(linesOf(out) == words);
}

TEST_CASE("ProcessStarter: a program that is not there is an error") {
  const Folder folder;
  ProcessStarter starter;
  const auto started = starter.start(folder.path() / "none", {});
  REQUIRE_FALSE(started.has_value());
  CHECK(started.error().message.find("none") != std::string::npos);
}

TEST_CASE("ProcessStarter: it starts again after a child has ended") {
  const Folder folder;
  ProcessStarter starter;
  for (const char* const name : {"one", "two"}) {
    const std::filesystem::path out = folder.path() / name;
    REQUIRE(starter.start(recorder(folder, out), {name}).has_value());
    CHECK(linesOf(out) == std::vector<std::string>{name});
  }
}

}  // namespace iv::platform
