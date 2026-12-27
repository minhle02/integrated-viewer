#include <catch2/catch_test_macros.hpp>
#include <string>

#include "MemoryKvBackend.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/host/KvOptionStore.h"
#include "iv/plugin/host/PluginListSettings.h"

namespace iv::plugin {
namespace {

using options::OptionValue;

TEST_CASE("KvOptionStore: a section for each plugin, a key for each option") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  KvOptionStore options(store);
  CHECK_FALSE(options.read({"recorder", "bitrate"}).has_value());
  REQUIRE(options.write({"recorder", "bitrate"}, int64_t{12}));
  REQUIRE(options.write({"recorder", "scale"}, 0.5));
  REQUIRE(options.write({"recorder", "audio"}, true));
  REQUIRE(options.write({"recorder", "folder"}, std::string("~/x")));
  CHECK(options.read({"recorder", "bitrate"}) == OptionValue{int64_t{12}});
  CHECK(options.read({"recorder", "scale"}) == OptionValue{0.5});
  CHECK(options.read({"recorder", "audio"}) == OptionValue{true});
  CHECK(options.read({"recorder", "folder"}) ==
        OptionValue{std::string("~/x")});
  CHECK_FALSE(options.read({"other", "bitrate"}).has_value());

  store.flush();
  const std::string& text = backend.texts.at("plugins.options.recorder");
  CHECK(text.find("version = 1") != std::string::npos);
  CHECK(text.find("bitrate = 12") != std::string::npos);

  options.remove({"recorder", "bitrate"});
  CHECK_FALSE(options.read({"recorder", "bitrate"}).has_value());
}

TEST_CASE("KvOptionStore: a value that is not a scalar is none") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.options.recorder"] = "bitrate = [1, 2]\n";
  auto store = kvstorage::Store::open(backend);
  const KvOptionStore options(store);
  CHECK_FALSE(options.read({"recorder", "bitrate"}).has_value());
}

TEST_CASE("PluginListSettings: the names that are off") {
  CHECK(PluginListSettings::readOff(nullptr).empty());
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.list"] = "off = ['b', 3, 'a']\n";
  auto store = kvstorage::Store::open(backend);
  CHECK(PluginListSettings::readOff(&store) ==
        PluginListSettings::Names{"a", "b"});

  PluginListSettings::writeOff(store, {"pointer"});
  CHECK(PluginListSettings::readOff(&store) ==
        PluginListSettings::Names{"pointer"});
  PluginListSettings::writeOff(store, {});
  CHECK(PluginListSettings::readOff(&store).empty());
  store.flush();
  CHECK(backend.texts.at("plugins.list").find("off") == std::string::npos);
}

}  // namespace
}  // namespace iv::plugin
