#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <vector>

#include "LuaTestSupport.h"

namespace iv::plugin {
namespace {

using test::has;
using test::Loaded;
using Lines = std::vector<std::string>;

// Writes the calls down. The test ends each job.
struct FakeFiles final : TempFiles {
  Lines calls;
  std::vector<std::shared_ptr<FileJob>> jobs;

  std::shared_ptr<FileJob> add(std::string i_call) {
    calls.push_back(std::move(i_call));
    return jobs.emplace_back(std::make_shared<FileJob>());
  }
  std::shared_ptr<FileJob> create(const TempFileRequest& i_request) override {
    return add("create " + i_request.plugin + " " + i_request.name);
  }
  std::shared_ptr<FileJob> list(const std::string& i_plugin) override {
    return add("list " + i_plugin);
  }
  std::shared_ptr<FileJob> remove(const TempFileRef& i_file) override {
    return add("remove " + i_file.plugin + " " + i_file.path);
  }
  std::shared_ptr<FileJob> saveAs(const TempFileSave& i_save) override {
    std::string call = "saveAs " + i_save.plugin;
    for (const std::string& path : i_save.paths) {
      call += " " + path;
    }
    return add(call + " as " + i_save.name);
  }
};

struct Ran {
  FakeFiles files;
  std::unique_ptr<Loaded> loaded;

  explicit Ran(const std::string& i_body)
      : loaded(
            test::load("plugin.onStart(function()\n" + i_body + "\nend)\n")) {
    loaded->device.channels().temp = &files;
    loaded->tick(false);
  }

  // Ends the last job, and runs the next frame.
  void finish(const std::string& i_text, const std::string& i_error = {}) {
    REQUIRE_FALSE(files.jobs.empty());
    FileJob& job = *files.jobs.back();
    job.text = i_text;
    job.error = i_error;
    job.done = true;
    loaded->tick(false);
  }

  // The log without the line of the load.
  Lines printed() const {
    Lines lines;
    for (const PluginLogLine& line : loaded->plugin->log().lines()) {
      if (line.level == PLUGIN_LOG_LEVEL_INFO &&
          !line.text.starts_with("loaded: ")) {
        lines.push_back(line.text);
      }
    }
    return lines;
  }
};

}  // namespace

TEST_CASE("Lua temp files: list gives a table, or the reason") {
  Ran ran(
      "for _ = 1, 2 do\n"
      "  print(table.concat(tempFiles.list(), ' '))\n"
      "end\n"
      "print(tempFiles.list())");
  CHECK(ran.files.calls == Lines{"list tasks"});
  ran.files.jobs.back()->list = Lines{"p1", "p2"};
  ran.finish("");
  ran.files.jobs.back()->list = Lines{};
  ran.finish("");
  ran.files.jobs.back()->list = Lines{};
  ran.finish("", "no room");
  CHECK(ran.loaded->error().empty());
  CHECK(ran.printed() == Lines{"p1 p2", "", "nil\tno room"});
}

TEST_CASE("Lua temp files: each call waits, and gives its result") {
  Ran ran(
      "local path = tempFiles.create('a.log')\n"
      "print(path)\n"
      "print(tempFiles.saveAs({path, 'p2'}, 'all.log'))\n"
      "print(tempFiles.remove(path))");
  CHECK(ran.files.calls == Lines{"create tasks a.log"});
  ran.loaded->tick(false);
  CHECK(ran.printed().empty());
  ran.finish("p1");
  ran.finish("picked.log");
  ran.finish("");
  CHECK(ran.loaded->error().empty());
  CHECK(ran.files.calls == Lines{"create tasks a.log",
                                 "saveAs tasks p1 p2 as all.log",
                                 "remove tasks p1"});
  CHECK(ran.printed() == Lines{"p1", "picked.log", "true"});
}

TEST_CASE("Lua temp files: an error gives nil and the reason") {
  Ran ran("print(tempFiles.saveAs({'p'}, 'a.log'))");
  ran.finish("", "cancelled");
  CHECK(ran.printed() == Lines{"nil\tcancelled"});
}

TEST_CASE("Lua temp files: a mistake of the script is an error") {
  CHECK(has(Ran("tempFiles.create(nil)").loaded->error(), "must be a string"));
  CHECK(has(Ran("tempFiles.saveAs('p', 'a')").loaded->error(),
            "the paths must be a list"));
  CHECK(has(Ran("tempFiles.saveAs({}, 'a')").loaded->error(),
            "the list of paths is empty"));
  CHECK(has(Ran("tempFiles.saveAs({1}, 'a')").loaded->error(),
            "must be a string"));
  CHECK(has(test::load("tempFiles.create('a')")->error(), "only in a task"));
}

TEST_CASE("Lua temp files: without the files, the calls give a reason") {
  const auto loaded =
      test::load("plugin.onStart(function() print(tempFiles.create('a')) end)");
  loaded->tick(false);
  CHECK(loaded->error().empty());
  CHECK(has(loaded->plugin->log().lines().back().text, "no temporary files"));
}

}  // namespace iv::plugin
