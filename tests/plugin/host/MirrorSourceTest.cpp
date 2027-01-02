// The mirror sources: plugin.registerMirrorSource, and the helper that its
// connect gives, which can serve adb too.
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "PluginTestSupport.h"
#include "iv/plugin/core/Helpers.h"
#include "iv/plugin/host/ConnectionSettings.h"
#include "iv/plugin/host/PluginHost.h"

#if !defined(__EMSCRIPTEN__)

namespace iv::plugin {
namespace {

class FakeHelpers final : public ProcessHelpers {
 public:
  std::shared_ptr<DeviceStream> spawn(ProcessRequest /*i_request*/) override {
    streams.push_back(std::make_shared<FakeStream>());
    if (opens) {
      streams.back()->open();
    }
    return streams.back();
  }
  bool serveAdb(const DeviceStream& i_stream) override {
    adb = &i_stream;
    return true;
  }
  bool serveMirrors(const DeviceStream& i_stream) override {
    mirrors = &i_stream;
    return true;
  }
  void dropMirrors() override { mirrors = nullptr; }

  bool opens = true;  // else the test opens each stream
  std::vector<std::shared_ptr<FakeStream>> streams;
  const DeviceStream* adb = nullptr;
  const DeviceStream* mirrors = nullptr;
};

// A plugin "lab" with a source "far" of each kind, whose connect functions are
// the same one.
void writeLab(const TempFolder& i_folder, const std::string& i_connect,
              const std::string& i_mirrorFields = {}) {
  i_folder.write("lab/plugin.toml",
                 "name = \"lab\"\nentry_point = \"main.lua\"\n"
                 "files = [\"main.lua\"]\nassets = [\"tunnel\"]\n");
  i_folder.write("lab/tunnel", "#!/bin/sh\n");
  i_folder.write(
      "lab/main.lua",
      "local shared\nlocal function connect()\n" + i_connect +
          "\nend\n"
          "plugin.registerAdbSource{ id = \"far\", title = \"Far adb\", "
          "connect = connect }\n"
          "plugin.registerMirrorSource{ id = \"far\", title = \"Far mirror\", "
          "connect = connect" +
          i_mirrorFields + " }\n");
}

constexpr const char* SHARED = R"(
  if not (shared and shared:running()) then
    shared = helper.spawnProcess("tunnel")
  end
  return shared
)";

void ticks(PluginHost& o_host) {
  o_host.tick();
  o_host.tick();
}

std::string logOf(const PluginHost& i_host) {
  std::string all;
  for (const PluginLogLine& line : i_host.plugins().front()->log().lines()) {
    all += line.text + "\n";
  }
  return all;
}

}  // namespace

TEST_CASE("MirrorSource: a source that is set connects, and serves mirrors") {
  const TempFolder folder;
  writeLab(folder, "return helper.spawnProcess(\"tunnel\")");
  FakeHelpers helpers;
  PluginHost host({folder.path()});
  host.setProcessHelpers(&helpers);
  const auto sources = host.sources(HELPER_SOURCE_MIRROR);
  REQUIRE(sources.size() == 1U);
  CHECK(sources[0].value == "lab/far");
  CHECK(sources[0].title == "Far mirror");

  host.setMirrorSource("lab/far");
  CHECK_FALSE(host.mirrorFault().has_value());  // connect still comes
  ticks(host);
  REQUIRE(helpers.streams.size() == 1U);
  CHECK(helpers.mirrors == helpers.streams[0].get());
  CHECK(helpers.adb == nullptr);
  CHECK(host.adbLink() == ADB_LINK_LOCAL);
  CHECK_FALSE(host.mirrorFault().has_value());

  SECTION("its helper ends") {
    helpers.streams[0]->end();
    CHECK(host.mirrorFault().value_or("").starts_with("The helper"));
  }
  SECTION("another source is set") {
    host.setMirrorSource("");
    CHECK(helpers.mirrors == nullptr);
    CHECK(helpers.streams[0]->closed);
  }
  SECTION("the plugin goes off, and on") {
    host.setOff("lab", true);
    CHECK(host.mirrorFault() == "The mirror source is missing.");
    host.setOff("lab", false);
    ticks(host);
    CHECK(helpers.streams.size() == 2U);
    CHECK_FALSE(host.mirrorFault().has_value());
  }
  SECTION("a reload connects again") {
    host.reload();
    ticks(host);
    CHECK(helpers.streams.size() == 2U);
    CHECK_FALSE(host.mirrorFault().has_value());
  }
}

TEST_CASE("MirrorSource: one helper serves adb and the mirrors") {
  const TempFolder folder;
  writeLab(folder, SHARED);
  FakeHelpers helpers;
  PluginHost host({folder.path()});
  host.setProcessHelpers(&helpers);
  host.setAdbSource("lab/far");
  ticks(host);
  host.setMirrorSource("lab/far");
  ticks(host);
  REQUIRE(helpers.streams.size() == 1U);
  const FakeStream& stream = *helpers.streams[0];
  CHECK(helpers.adb == &stream);
  CHECK(helpers.mirrors == &stream);

  // It ends with its last use.
  host.setAdbSource(ConnectionSettings::LOCAL);
  CHECK_FALSE(stream.closed);
  CHECK_FALSE(host.mirrorFault().has_value());
  host.setAdbSource("lab/far");
  ticks(host);
  CHECK(helpers.streams.size() == 1U);
  host.setMirrorSource("");
  CHECK_FALSE(stream.closed);
  host.setAdbSource(ConnectionSettings::LOCAL);
  CHECK(stream.closed);

  // The next connect sees that it ended.
  helpers.streams[0]->end();
  host.setMirrorSource("lab/far");
  ticks(host);
  CHECK(helpers.streams.size() == 2U);
  CHECK_FALSE(host.mirrorFault().has_value());
}

TEST_CASE("MirrorSource: two connects at once share a helper that opens late") {
  const TempFolder folder;
  writeLab(folder, SHARED);
  FakeHelpers helpers;
  helpers.opens = false;
  PluginHost host({folder.path()});
  host.setProcessHelpers(&helpers);
  host.setAdbSource("lab/far");
  host.setMirrorSource("lab/far");
  ticks(host);
  REQUIRE(helpers.streams.size() == 1U);
  CHECK_FALSE(host.mirrorFault().has_value());  // it waits
  helpers.streams[0]->open();
  // In the same tick: no frame may come after it.
  host.tick();
  CHECK(helpers.streams.size() == 1U);
  CHECK(helpers.adb == helpers.streams[0].get());
  CHECK(helpers.mirrors == helpers.streams[0].get());
}

TEST_CASE("MirrorSource: a picked mirror takes its ADB source with it") {
  const TempFolder folder;
  writeLab(folder, SHARED, ", adbSource = \"far\"");
  FakeHelpers helpers;
  PluginHost host({folder.path()});
  host.setProcessHelpers(&helpers);
  CHECK(host.sources(HELPER_SOURCE_MIRROR).at(0).adbSource == "lab/far");
  // A saved one does not.
  host.setMirrorSource("lab/far");
  CHECK(host.adbSource() == ConnectionSettings::LOCAL);
  // A pick does.
  host.setAdbSourceOfMirror();
  CHECK(host.adbSource() == "lab/far");
  ticks(host);
  CHECK(helpers.streams.size() == 1U);
  CHECK(helpers.adb != nullptr);
  CHECK(helpers.adb == helpers.mirrors);
  // The user has the last word, and the built-in mirror leaves ADB as it is.
  host.setAdbSource(ConnectionSettings::LOCAL);
  ticks(host);
  CHECK(host.adbSource() == ConnectionSettings::LOCAL);
  CHECK(helpers.mirrors != nullptr);
  host.setAdbSource("lab/far");
  host.setMirrorSource("");
  host.setAdbSourceOfMirror();
  CHECK(host.adbSource() == "lab/far");
}

TEST_CASE("MirrorSource: an ADB source that the plugin does not have") {
  const TempFolder folder;
  writeLab(folder, SHARED, ", adbSource = \"near\"");
  const PluginHost host({folder.path()});
  const auto error = host.plugins().front()->error();
  REQUIRE(error.has_value());
  CHECK(logOf(host).contains("the plugin has no ADB source \"near\""));
  CHECK(host.sources(HELPER_SOURCE_MIRROR).empty());
}

TEST_CASE("MirrorSource: a helper that ended cannot be given again") {
  const TempFolder folder;
  writeLab(folder,
           "shared = shared or helper.spawnProcess(\"tunnel\")\n"
           "return shared");
  FakeHelpers helpers;
  PluginHost host({folder.path()});
  host.setProcessHelpers(&helpers);
  host.setMirrorSource("lab/far");
  ticks(host);
  host.setMirrorSource("");
  helpers.streams.at(0U)->end();
  host.setMirrorSource("lab/far");
  ticks(host);
  CHECK(logOf(host).contains("mirror source: connect must return a helper"));
  CHECK(host.mirrorFault().value_or("").starts_with("The helper"));
}

TEST_CASE("MirrorSource: the remote-backend example registers its source") {
  const auto examples = std::filesystem::path(IV_ASSET_DIR).parent_path() /
                        "docs" / "features" / "remote-adb" / "examples";
  const PluginHost host({examples});
  const auto sources = host.sources(HELPER_SOURCE_MIRROR);
  REQUIRE(sources.size() == 1U);
  CHECK(sources[0].value == "remote-backend/backend");
  CHECK(sources[0].adbSource == "remote-backend/backend");
}

}  // namespace iv::plugin

#endif
