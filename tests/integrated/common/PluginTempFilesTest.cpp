#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "InlineExecutor.h"
#include "PluginTempFiles.h"
#include "PluginTestSupport.h"
#include "support/Required.h"

namespace iv::apps {
namespace {

using Folders = std::set<std::filesystem::path>;

// The folders, in memory: "plugin/number".
struct FakeStore final : ports::FolderStore {
  Folders made;
  std::filesystem::path empty;
  bool inUse = false;
  bool full = false;

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& /*i_file*/) override {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND, "none"});
  }
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& /*i_file*/) override {
    return "none";
  }
  std::expected<bool, base::Error> makeFolder(
      const std::filesystem::path& i_folder) override {
    if (full) {
      return std::unexpected(base::Error{base::ERROR_CODE_IO, "no room"});
    }
    return made.insert(i_folder).second;
  }
  std::expected<std::vector<std::filesystem::path>, base::Error> folders(
      const std::filesystem::path& i_folder) override {
    Folders names;
    for (const std::filesystem::path& each : made) {
      if (i_folder.empty()) {
        names.insert(each.parent_path());
      } else if (each.parent_path() == i_folder) {
        names.insert(each.filename());
      }
    }
    return std::vector(names.begin(), names.end());
  }
  // Each folder has one file, but for an empty one.
  std::expected<std::vector<std::filesystem::path>, base::Error> files(
      const std::filesystem::path& i_folder) override {
    if (full) {
      return std::unexpected(base::Error{base::ERROR_CODE_IO, "no room"});
    }
    return i_folder == empty ? std::vector<std::filesystem::path>{}
                             : std::vector<std::filesystem::path>{"a.log"};
  }
  std::expected<ports::RemoveOutcome, base::Error> removeFolder(
      const std::filesystem::path& i_folder) override {
    if (inUse) {
      return ports::REMOVE_OUTCOME_IN_USE;
    }
    return made.erase(i_folder) != 0U ? ports::REMOVE_OUTCOME_REMOVED
                                      : ports::REMOVE_OUTCOME_GONE;
  }
};

// A window with no plugins, whose pool and window work at once.
struct Window {
  plugin::TempFolder folder;
  plugin::PluginHost host{{folder.path()}};
  FakeStore store;
  logcat::InlineExecutor pool;
  std::vector<ports::FileRef> saved;
  std::string savedName;
  PluginTempFiles::Saved done;
  PluginTempFiles files{
      store,
      "base/temp-plugin",
      pool,
      [](const std::function<void()>& i_answer) { i_answer(); },
      [this](std::vector<ports::FileRef> i_files, const std::string& i_name,
             PluginTempFiles::Saved i_done) {
        saved = std::move(i_files);
        savedName = i_name;
        done = std::move(i_done);
      },
      host};

  std::string made(const std::string& i_plugin, const std::string& i_name) {
    const auto job = files.create({i_plugin, i_name});
    REQUIRE(job->done);
    REQUIRE(job->error.empty());
    return job->text;
  }
};

}  // namespace

TEST_CASE("PluginTempFiles lists the files of one plugin, oldest first") {
  Window window;
  window.store.made = {"remote/100", "remote/20", "remote/9", "remote/x",
                       "other/5"};
  window.store.empty = "remote/20";
  const auto job = window.files.list("remote");
  REQUIRE(job->done);
  CHECK(job->error.empty());
  // As paths: the text has the separators of the system.
  const std::vector<std::string>& list = testsupport::Required::of(job->list);
  CHECK(
      std::vector<std::filesystem::path>(list.begin(), list.end()) ==
      std::vector<std::filesystem::path>{"base/temp-plugin/remote/9/a.log",
                                         "base/temp-plugin/remote/100/a.log"});
  CHECK(window.files.list("none")->list == std::vector<std::string>{});
  window.store.full = true;
  CHECK(window.files.list("remote")->error == "no room");
}

TEST_CASE("PluginTempFiles gives each file a folder of its own") {
  Window window;
  const std::filesystem::path first = window.made("remote", "a b.log");
  const std::filesystem::path second = window.made("remote", "a b.log");
  CHECK(first != second);
  CHECK(first.filename() == "a b.log");
  CHECK(first.parent_path().parent_path() ==
        std::filesystem::path("base/temp-plugin/remote"));
  CHECK(window.store.made.size() == 2U);

  window.store.full = true;
  CHECK(window.files.create({"remote", "a.log"})->error == "no room");
}

TEST_CASE("PluginTempFiles refuses a name that some system refuses") {
  for (const char* const name :
       {"", ".", "..", "a/b", "a\\b", "a:b", "a.", "a ", "a\nb", "con",
        "NUL.txt", "com1.log", "a*"}) {
    INFO(name);
    CHECK_FALSE(PluginTempFiles::isGoodName(name));
  }
  CHECK_FALSE(PluginTempFiles::isGoodName(std::string(201U, 'a')));
  for (const char* const name :
       {"a.log", ".log", "a b.log", "로그.log", "com.log", "com10", "con-1"}) {
    INFO(name);
    CHECK(PluginTempFiles::isGoodName(name));
  }
  Window window;
  CHECK(window.files.create({"remote", "../a"})->error == "bad name");
  CHECK(window.store.made.empty());
}

TEST_CASE("PluginTempFiles removes only a file of the plugin") {
  Window window;
  const std::string path = window.made("remote", "a.log");
  const std::string number =
      std::filesystem::path(path).parent_path().filename().string();
  for (const std::string& other : std::vector<std::string>{
           std::format("base/temp-plugin/other/{}/a.log", number),
           std::format("base/temp-plugin/remote/{}", number),
           std::format("base/temp-plugin/remote/{}/../../../x/1/a.log", number),
           "base/temp-plugin/remote/text/a.log",
           "/etc/passwd",
           "a.log",
           "",
       }) {
    INFO(other);
    const auto job = window.files.remove({"remote", other});
    CHECK(job->done);
    CHECK(job->error == "not a temporary file of this plugin");
  }
  CHECK(window.store.made.size() == 1U);

  window.store.inUse = true;
  CHECK(window.files.remove({"remote", path})->error == "in use");
  window.store.inUse = false;
  const auto job = window.files.remove({"remote", path});
  CHECK(job->done);
  CHECK(job->error.empty());
  CHECK(window.store.made.empty());
  // Gone already is as good as removed.
  CHECK(window.files.remove({"remote", path})->error.empty());
}

TEST_CASE("PluginTempFiles saves the files of the plugin, one save at a time") {
  Window window;
  const std::string first = window.made("remote", "a.log");
  const std::string second = window.made("remote", "b.log");
  CHECK(window.files.saveAs({"other", {first}, "x.log"})->error ==
        "not a temporary file of this plugin");
  CHECK(window.files.saveAs({"remote", {first}, "x/y"})->error == "bad name");
  CHECK(window.saved.empty());

  const auto job = window.files.saveAs({"remote", {second, first}, "x.log"});
  CHECK_FALSE(job->done);
  CHECK(window.saved ==
        std::vector<ports::FileRef>{{ports::VOLUME_ID_TEMP, second},
                                    {ports::VOLUME_ID_TEMP, first}});
  CHECK(window.savedName == "x.log");
  CHECK(window.files.saveAs({"remote", {first}, "y.log"})->error == "busy");

  window.done("picked.log");
  CHECK(job->done);
  CHECK(job->text == "picked.log");

  const auto next = window.files.saveAs({"remote", {first}, "y.log"});
  window.done(std::unexpected("cancelled"));
  CHECK(next->error == "cancelled");
}

TEST_CASE("PluginTempFiles removes the files older than 3 days") {
  Window window;
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
  constexpr int64_t HOUR = int64_t{3600} * 1000;
  const std::filesystem::path recent =
      std::filesystem::path("remote") / std::to_string(now - 71 * HOUR);
  window.store.made = {
      recent, std::filesystem::path("remote") / std::to_string(now - 73 * HOUR),
      std::filesystem::path("gone") / std::to_string(now - 200 * HOUR),
      "remote/notes"};
  window.files.prune();
  CHECK(window.store.made == Folders{recent, "remote/notes"});
}

}  // namespace iv::apps
