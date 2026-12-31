#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "FakeCatalog.h"
#include "MemoryKvBackend.h"
#include "PluginTestSupport.h"
#include "WindowConfigAccess.h"
#include "iv/config/app/PendingImport.h"
#include "iv/kvstorage/DocumentCodec.h"

namespace iv::apps {
namespace {

using Lines = std::vector<std::string>;

struct FakeHost final : config::ConfigHost {
  std::vector<std::function<void(config::ChosenFile)>> choosing;

  void chooseFile(size_t /*i_mostBytes*/,
                  std::function<void(config::ChosenFile)> i_done) override {
    choosing.push_back(std::move(i_done));
  }
  void saveFile(const config::SavedFile& /*i_file*/) override {}
  void setClipboard(const std::string& /*i_text*/) override {}
  bool canReload() const override { return false; }
  void reload() override {}
};

// The text of a file with these filter sets.
std::string setsText(const std::vector<std::string>& i_names) {
  kvstorage::ItemList list{.id = "filter-sets", .version = 3, .items = {}};
  for (const std::string& name : i_names) {
    list.items.push_back(config::FakeCatalog::item(name, 0U));
  }
  return kvstorage::DocumentCodec::print(
      {.lists = {std::move(list)}, .settings = {}});
}

// A window with one plugin, whose script is this. The owner of the list takes
// a change at its next step, as a runtime does.
struct Window {
  plugin::TempFolder folder;
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  config::FakeCatalog owner;
  config::ConfigCatalog catalog;
  std::optional<std::vector<kvstorage::Item>> waiting;
  std::unique_ptr<plugin::PluginHost> host;
  FakeHost files;
  uint32_t kept = 0U;
  std::unique_ptr<WindowConfigAccess> access;
  std::chrono::steady_clock::time_point now;

  explicit Window(const std::string& i_script) {
    folder.write("p/plugin.toml",
                 "name = \"remote\"\ntitle = \"Remote\"\n"
                 "entry_point = \"panel.lua\"\nfiles = [\"panel.lua\"]\n");
    folder.write("p/panel.lua", i_script);
    owner.items = {config::FakeCatalog::item("mine", 0U)};
    catalog = owner.catalog();
    catalog.lists[0].put = [this](std::vector<kvstorage::Item> i_items, bool) {
      waiting = std::move(i_items);
    };
    host = std::make_unique<plugin::PluginHost>(
        std::vector{folder.path()}, plugin::Limits{}, nullptr, &store);
    access = std::make_unique<WindowConfigAccess>(
        catalog, files, &store, *host,
        WindowConfigAccess::Calls{.settingsKept = [this] { ++kept; },
                                  .redrawWithin = {}});
  }

  // One frame, so long after the one before.
  void frame(const std::chrono::milliseconds i_after = {}) {
    now += i_after;
    if (waiting) {
      owner.items = std::move(*waiting);
      waiting.reset();
      // The owner keeps its state in the store.
      REQUIRE(store.set({"test.owner", "count"},
                        static_cast<int64_t>(owner.items.size())));
    }
    host->tick();
    access->tick(now);
  }
  void frames(const uint32_t i_count) {
    for (uint32_t i = 0U; i < i_count; ++i) {
      frame();
    }
  }
  Lines printed() const {
    Lines lines;
    for (const plugin::PluginLogLine& line :
         host->plugins()[0]->log().lines()) {
      if (line.level == plugin::PLUGIN_LOG_LEVEL_INFO &&
          !line.text.starts_with("loaded: ")) {
        lines.push_back(line.text);
      }
    }
    return lines;
  }
  void setTheme(const std::string& i_name) {
    REQUIRE(store.set({"ui.theme", "theme"}, i_name));
  }
};

constexpr std::chrono::milliseconds LATER{1100};

constexpr const char* LISTEN =
    "config.onChanged(function() print('changed') end)\n";

}  // namespace

TEST_CASE("WindowConfigAccess: a change is told once the settings are still") {
  Window window(LISTEN);
  window.frames(2U);
  window.setTheme("dark");
  window.frame();
  window.frame(std::chrono::milliseconds{500});
  CHECK(window.printed().empty());
  window.frame(LATER);
  window.frames(2U);
  CHECK(window.printed() == Lines{"changed"});
}

TEST_CASE("WindowConfigAccess: a change of state only is not told") {
  Window window(LISTEN);
  window.frames(2U);
  REQUIRE(window.store.set({"logcat.recent", "tag"}, std::string("x")));
  window.frame();
  window.frame(LATER);
  window.frames(2U);
  CHECK(window.printed().empty());
}

TEST_CASE("WindowConfigAccess: an apply is answered after the owner took it") {
  Window window(std::string(LISTEN) +
                "plugin.onStart(function()\n  print(config.apply([==[" +
                setsText({"new"}) +
                "]==]))\n"
                "  print(config.get():find('new', 1, true) ~= nil)\nend)\n");
  window.frames(5U);
  REQUIRE(window.owner.items.size() == 1U);
  CHECK(window.printed().size() == 2U);
  CHECK(window.printed().at(0U).starts_with("true\t"));
  CHECK(window.printed().at(1U) == "true");
  // Its own change is not told to it.
  window.frame(LATER);
  window.frames(2U);
  CHECK(window.printed().size() == 2U);
}

TEST_CASE("WindowConfigAccess: a change just before an apply is still told") {
  Window window(std::string(LISTEN) +
                "plugin.onStart(function()\n  task.sleep(1)\n" +
                "  config.apply([==[" + setsText({"new"}) + "]==])\nend)\n");
  window.frames(1U);
  window.setTheme("dark");
  std::this_thread::sleep_for(std::chrono::milliseconds{5});
  window.frames(4U);
  window.frame(LATER);
  window.frames(2U);
  CHECK(window.printed() == Lines{"changed"});
}

TEST_CASE("WindowConfigAccess: settings wait for the next start") {
  Window window(
      "plugin.onStart(function()\n  print(config.apply([==[format = 1\n"
      "[settings.'ui.theme']\ntheme = 'light'\n]==]))\nend)\n");
  window.frames(3U);
  CHECK(window.kept == 1U);
  CHECK_FALSE(window.store.get({"ui.theme", "theme"}));
  CHECK(config::PendingImport::effective(window.store, {"ui.theme", "theme"}) ==
        kvstorage::Value{std::string("light")});
}

TEST_CASE("WindowConfigAccess: an error changes nothing") {
  Window window(
      "plugin.onStart(function()\n  print(config.apply('nonsense'))\nend)\n");
  window.frames(3U);
  REQUIRE(window.printed().size() == 1U);
  CHECK(window.printed()[0].starts_with("nil\t"));
  CHECK_FALSE(window.waiting);
}

TEST_CASE("WindowConfigAccess: one pick at a time") {
  Window window(
      "plugin.onStart(function()\n  task.spawn(function()\n"
      "    print('first', dialog.pickFile())\n  end)\n"
      "  task.spawn(function()\n    print('second', dialog.pickFile())\n"
      "  end)\nend)\n");
  window.frames(4U);
  REQUIRE(window.files.choosing.size() == 1U);
  CHECK(window.printed() == Lines{"second\tnil\tbusy"});
  window.files.choosing[0]({.name = "a.txt", .content = "text", .error = {}});
  window.frames(2U);
  CHECK(window.printed().back() == "first\ttext\ta.txt");
}

}  // namespace iv::apps
