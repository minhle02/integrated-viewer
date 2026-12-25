#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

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
  const PanelChoice first{PANEL_MODE_SINGLE, "pointer", {}};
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
  PanelSettings::write(store, {PANEL_MODE_SINGLE, "aaos", {}});
  PanelSettings::write(store, {PANEL_MODE_GRID, "", {}});
  store.flush();
  const std::string& text = backend.texts["plugins.panel"];
  CHECK(text.find("mode = 'grid'") != std::string::npos);
  CHECK(text.find("chosen") == std::string::npos);
}

TEST_CASE("PanelSettings: the second section keeps a choice of its own") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  PanelSettings::write(store, {PANEL_MODE_SINGLE, "aaos", {}});
  PanelSettings::write(store, {PANEL_MODE_GRID, "pointer", {}},
                       PanelSettings::SECOND_SECTION);
  store.flush();
  const auto again = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&again) ==
        PanelChoice{PANEL_MODE_SINGLE, "aaos", {}});
  CHECK(PanelSettings::read(&again, PanelSettings::SECOND_SECTION) ==
        PanelChoice{PANEL_MODE_GRID, "pointer", {}});
  CHECK(backend.texts["plugins.panel-2"].find("chosen = 'pointer'") !=
        std::string::npos);
}

TEST_CASE("PanelSettings: the hidden ids are read sorted, each once") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.panel"] =
      "version = 1\nhidden = ['touch-lab', 3, 'pointer', 'touch-lab']\n";
  const auto store = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&store).hidden ==
        std::vector<std::string>{"pointer", "touch-lab"});
}

TEST_CASE("PanelSettings: hidden ids that are not a list are none") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.panel"] = "hidden = 'pointer'\n";
  const auto store = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&store).hidden.empty());
}

TEST_CASE("PanelSettings: the hidden ids are written, and none removes them") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  const PanelChoice first{
      .mode = PANEL_MODE_GRID, .chosen = "", .hidden = {"aaos", "pointer"}};
  PanelSettings::write(store, first);
  store.flush();
  CHECK(backend.texts["plugins.panel"].find("hidden = [ 'aaos', 'pointer' ]") !=
        std::string::npos);
  const auto again = kvstorage::Store::open(backend);
  CHECK(PanelSettings::read(&again) == first);

  PanelSettings::write(store, {});
  store.flush();
  CHECK(backend.texts["plugins.panel"].find("hidden") == std::string::npos);
}

TEST_CASE("PanelSettings: the panel is closed with no store, key or bool") {
  CHECK_FALSE(PanelSettings::readOpen(nullptr));
  kvstorage::MemoryKvBackend backend;
  backend.texts["plugins.panel"] = "mode = 'grid'\n";
  backend.texts["plugins.panel-2"] = "open = 'yes'\n";
  const auto store = kvstorage::Store::open(backend);
  CHECK_FALSE(PanelSettings::readOpen(&store));
  CHECK_FALSE(PanelSettings::readOpen(&store, PanelSettings::SECOND_SECTION));
}

TEST_CASE("PanelSettings: open is kept in each section, apart") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  PanelSettings::writeOpen(store, true);
  PanelSettings::writeOpen(store, false, PanelSettings::SECOND_SECTION);
  store.flush();
  const auto again = kvstorage::Store::open(backend);
  CHECK(PanelSettings::readOpen(&again));
  CHECK_FALSE(PanelSettings::readOpen(&again, PanelSettings::SECOND_SECTION));
  CHECK(backend.texts["plugins.panel"].find("open = true") !=
        std::string::npos);
  CHECK(backend.texts["plugins.panel-2"].find("open = false") !=
        std::string::npos);
  // The choice does not change it.
  PanelSettings::write(store,
                       {.mode = PANEL_MODE_SINGLE, .chosen = "", .hidden = {}});
  CHECK(PanelSettings::readOpen(&store));
}

}  // namespace iv::plugin
