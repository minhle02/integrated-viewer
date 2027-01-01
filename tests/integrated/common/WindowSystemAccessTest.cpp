#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "PluginTestSupport.h"
#include "WindowSystemAccess.h"

namespace iv::apps {
namespace {

struct Rig {
  plugin::TempFolder folder;
  plugin::PluginHost host{{folder.path()}};
  std::vector<std::string> names;
  std::vector<std::string> urls;
  WindowSystemAccess::Named done;
  WindowSystemAccess system{
      host,
      {.chooseSaveFile =
           [this](const std::string& i_name, WindowSystemAccess::Named i_done) {
             names.push_back(i_name);
             done = std::move(i_done);
           },
       .openUrl = [this](const std::string& i_url)
           -> std::expected<void, std::string> {
         urls.push_back(i_url);
         return {};
       }}};
};

}  // namespace

TEST_CASE("WindowSystemAccess: only a web URL goes to the browser") {
  Rig rig;
  for (const char* const good :
       {"https://a.b/c?d=1#e", "http://localhost:80", "HTTPS://A.B"}) {
    CHECK(rig.system.openUrl(good));
  }
  CHECK(rig.urls.size() == 3U);
  for (const char* const bad :
       {"", "https://", "https:///x", "file:///etc/hosts", "javascript:1",
        "ftp://a.b", " https://a.b", "https://a.b/c d", "https://a.b/\n", "a.b",
        "/bin/sh"}) {
    INFO(bad);
    CHECK(rig.system.openUrl(bad).error() == "bad url");
  }
  CHECK(rig.urls.size() == 3U);
}

TEST_CASE("WindowSystemAccess: one save dialog at a time") {
  Rig rig;
  const auto first = rig.system.chooseSaveFile("a.log");
  CHECK_FALSE(first->done);
  CHECK(rig.system.chooseSaveFile("b.log")->error == "busy");
  rig.done("folder/a.log");
  CHECK(first->done);
  CHECK(first->text == std::filesystem::path("folder/a.log").string());

  const auto second = rig.system.chooseSaveFile("b.log");
  rig.done(std::nullopt);
  CHECK(second->error == "cancelled");
  CHECK(rig.system.chooseSaveFile("a/b")->error == "bad name");
  CHECK(rig.names == std::vector<std::string>{"a.log", "b.log"});
}

TEST_CASE("WindowSystemAccess: a browser has no save dialog") {
  const plugin::TempFolder folder;
  plugin::PluginHost host{{folder.path()}};
  WindowSystemAccess system(host, {});
  const auto job = system.chooseSaveFile("a.log");
  CHECK(job->done);
  CHECK(job->error == "no dialog");
}

}  // namespace iv::apps
