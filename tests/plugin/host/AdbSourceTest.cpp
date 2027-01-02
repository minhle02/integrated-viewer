// The remote sources of ADB: plugin.registerAdbSource, the user's choice, and
// the helper that connect gives to the app.
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "MemoryKvBackend.h"
#include "PluginTestSupport.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/Helpers.h"
#include "iv/plugin/host/ConnectionSettings.h"
#include "iv/plugin/host/PluginHost.h"

#if !defined(__EMSCRIPTEN__)

namespace iv::plugin {
namespace {

// Gives open fake streams, and writes down what the app asks of adb.
class FakeHelpers final : public ProcessHelpers {
 public:
  std::shared_ptr<DeviceStream> spawn(ProcessRequest /*i_request*/) override {
    streams.push_back(std::make_shared<FakeStream>());
    streams.back()->open();
    return streams.back();
  }
  void useAdb(const bool i_remote) override { uses.push_back(i_remote); }
  bool serveAdb(const DeviceStream& i_stream) override {
    served.push_back(&i_stream);
    return true;
  }
  bool adbConnected(const DeviceStream& /*i_stream*/) const override {
    return connected;
  }

  // What the helper last said of its source.
  bool connected = false;

  std::vector<std::shared_ptr<FakeStream>> streams;
  std::vector<bool> uses;
  std::vector<const DeviceStream*> served;
};

// A plugin "lab" with a source "far", whose connect runs i_connect.
void writeLab(const TempFolder& i_folder, const std::string& i_connect) {
  i_folder.write("lab/plugin.toml",
                 "name = \"lab\"\nentry_point = \"main.lua\"\n"
                 "files = [\"main.lua\"]\nassets = [\"tunnel\"]\n");
  i_folder.write("lab/tunnel", "#!/bin/sh\n");
  i_folder.write("lab/main.lua",
                 "plugin.registerAdbSource{ id = \"far\", title = \"Far lab\", "
                 "connect = function()\n" +
                     i_connect + "\nend }\n");
}

constexpr const char* CONNECT = R"(
  local h = helper.spawnProcess("tunnel")
  h:write("config")
  return h
)";

std::string logOf(const PluginHost& i_host) {
  std::string all;
  for (const PluginLogLine& line : i_host.plugins().front()->log().lines()) {
    all += line.text + "\n";
  }
  return all;
}

}  // namespace

TEST_CASE("AdbSource: a picked source connects, and its helper serves adb") {
  const TempFolder folder;
  writeLab(folder, CONNECT);
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  FakeHelpers helpers;
  PluginHost host({folder.path()}, {}, nullptr, &store);
  host.setProcessHelpers(&helpers);
  CHECK(host.adbSource() == ConnectionSettings::LOCAL);
  CHECK(host.adbLink() == ADB_LINK_LOCAL);
  const std::vector<HelperSourceChoice> sources =
      host.sources(HELPER_SOURCE_ADB);
  REQUIRE(sources.size() == 1U);
  CHECK(sources[0].value == "lab/far");
  CHECK(sources[0].title == "Far lab");

  host.setAdbSource("lab/far");
  CHECK(helpers.uses == std::vector<bool>{true});
  CHECK(host.adbLink() == ADB_LINK_LOADING);
  host.tick();
  host.tick();
  REQUIRE(helpers.streams.size() == 1U);
  FakeStream& stream = *helpers.streams[0];
  CHECK(stream.written == "config");
  CHECK(helpers.served == std::vector<const DeviceStream*>{&stream});
  // On only once the helper says so, and loading again when it loses it.
  CHECK(host.adbLink() == ADB_LINK_LOADING);
  helpers.connected = true;
  CHECK(host.adbLink() == ADB_LINK_ON);
  helpers.connected = false;
  CHECK(host.adbLink() == ADB_LINK_LOADING);
  CHECK(ConnectionSettings::readSource(&store) == "lab/far");

  // A helper that ends leaves the source picked.
  stream.end();
  CHECK(host.adbLink() == ADB_LINK_FAILED);
  CHECK(host.adbSource() == "lab/far");

  host.setAdbSource(ConnectionSettings::LOCAL);
  CHECK(helpers.uses == std::vector<bool>{true, false});
  CHECK(host.adbLink() == ADB_LINK_LOCAL);
  CHECK(ConnectionSettings::readSource(&store) == ConnectionSettings::LOCAL);
}

TEST_CASE("AdbSource: the saved source connects at start") {
  const TempFolder folder;
  writeLab(folder, CONNECT);
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  ConnectionSettings::writeSource(store, "lab/far");
  FakeHelpers helpers;
  helpers.connected = true;
  PluginHost host({folder.path()}, {}, nullptr, &store);
  host.setProcessHelpers(&helpers);
  // No connection goes to this machine before the plugin connects.
  CHECK(helpers.uses == std::vector<bool>{true});
  host.tick();
  host.tick();
  CHECK(host.adbLink() == ADB_LINK_ON);

  SECTION("a reload connects again") {
    host.reload();
    host.tick();
    host.tick();
    CHECK(helpers.streams.size() == 2U);
    CHECK(host.adbLink() == ADB_LINK_ON);
  }
  SECTION("off, then on again") {
    host.setOff("lab", true);
    CHECK(host.adbLink() == ADB_LINK_FAILED);
    CHECK(host.sources(HELPER_SOURCE_ADB).empty());
    CHECK(host.adbSource() == "lab/far");
    host.setOff("lab", false);
    host.tick();
    host.tick();
    CHECK(host.adbLink() == ADB_LINK_ON);
  }
}

TEST_CASE("AdbSource: a connect that fails is logged, and the plugin goes on") {
  const TempFolder folder;
  FakeHelpers helpers;
  std::string expected;
  SECTION("an error") {
    writeLab(folder, "error('no server')");
    expected = "no server";
  }
  SECTION("no helper") {
    writeLab(folder, "return nil, 'not found'");
    expected = "connect gave no helper";
  }
  SECTION("nothing") {
    writeLab(folder, "");
    expected = "connect must return a helper";
  }
  PluginHost host({folder.path()});
  host.setProcessHelpers(&helpers);
  host.setAdbSource("lab/far");
  host.tick();
  host.tick();
  CHECK(logOf(host).find(expected) != std::string::npos);
  CHECK_FALSE(host.plugins().front()->error().has_value());
  CHECK(host.adbLink() == ADB_LINK_FAILED);
}

// The example in the docs, which does not ship, must still load.
TEST_CASE("AdbSource: the remote-backend example registers its source") {
  const auto examples = std::filesystem::path(IV_ASSET_DIR).parent_path() /
                        "docs" / "features" / "remote-adb" / "examples";
  FakeHelpers helpers;
  PluginHost host({examples});
  host.setProcessHelpers(&helpers);
  const std::vector<HelperSourceChoice> sources =
      host.sources(HELPER_SOURCE_ADB);
  REQUIRE(sources.size() == 1U);
  CHECK(sources[0].value == "remote-backend/backend");
  CHECK_FALSE(host.plugins().front()->error().has_value());
}

}  // namespace iv::plugin

#endif
