#include <catch2/catch_test_macros.hpp>
#include <string>

#include "MemoryKvBackend.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/host/PanelSettings.h"

namespace iv::plugin {

TEST_CASE("PanelSettings: no store is Grid, with no plugin chosen") {
  const PanelChoice choice = PanelSettings::read(nullptr);
  CHECK(choice.mode == PANEL_MODE_GRID);
  CHECK(choice.chosen.empty());
}

TEST_CASE("PanelSettings: no section is Grid, with no plugin chosen") {
  kvstorage::MemoryKvBackend backend;
  const auto store = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&store) == PanelChoice{});
}

TEST_CASE("PanelSettings: the text of the file is read") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.panel"] =
      "version = 1\nmode = 'single'\nchosen = 'aaos'\n";
  const auto store = kvstorage::Store::open(backend);
  const PanelChoice choice = PanelSettings::read(&store);
  CHECK(choice.mode == PANEL_MODE_SINGLE);
  CHECK(choice.chosen == "aaos");
}

TEST_CASE("PanelSettings: a mode that is not known, or not text, is Grid") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.panel"] = "mode = 'columns'\nchosen = 3\n";
  auto store = kvstorage::Store::open(backend);
  PanelChoice choice = PanelSettings::read(&store);
  CHECK(choice.mode == PANEL_MODE_GRID);
  CHECK(choice.chosen.empty());

  kvstorage::MemoryKvBackend other;
  other.texts["plugins.panel"] = "mode = 1\n";
  store = kvstorage::Store::open(other);
  choice = PanelSettings::read(&store);
  CHECK(choice.mode == PANEL_MODE_GRID);
}

TEST_CASE("PanelSettings: what is written reads back the same") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  const PanelChoice first{PANEL_MODE_SINGLE, "pointer"};
  PanelSettings::write(store, first);
  store.flush();
  REQUIRE(backend.saves > 0);
  const auto again = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&again) == first);
  const std::string& text = backend.texts["plugins.panel"];
  CHECK(text.find("version = 1") != std::string::npos);
  CHECK(text.find("mode = 'single'") != std::string::npos);
  CHECK(text.find("chosen = 'pointer'") != std::string::npos);
}

TEST_CASE("PanelSettings: an empty chosen id removes the key") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  PanelSettings::write(store, {PANEL_MODE_SINGLE, "aaos"});
  PanelSettings::write(store, {PANEL_MODE_GRID, ""});
  store.flush();
  const std::string& text = backend.texts["plugins.panel"];
  CHECK(text.find("mode = 'grid'") != std::string::npos);
  CHECK(text.find("chosen") == std::string::npos);
}

TEST_CASE("PanelSettings: the second section keeps a choice of its own") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  PanelSettings::write(store, {PANEL_MODE_SINGLE, "aaos"});
  PanelSettings::write(store, {PANEL_MODE_GRID, "pointer"},
                       PanelSettings::SECOND_SECTION);
  store.flush();
  const auto again = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&again) == PanelChoice{PANEL_MODE_SINGLE, "aaos"});
  CHECK(PanelSettings::read(&again, PanelSettings::SECOND_SECTION) ==
        PanelChoice{PANEL_MODE_GRID, "pointer"});
  CHECK(backend.texts["plugins.panel-2"].find("chosen = 'pointer'") !=
        std::string::npos);
}

}  // namespace iv::plugin
