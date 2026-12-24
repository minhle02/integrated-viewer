#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>

#include "MemoryKvBackend.h"
#include "ThemeSettings.h"
#include "iv/kvstorage/Store.h"

namespace iv::apps {

TEST_CASE("ThemeSettings: no store, or no section, follows the system") {
  CHECK_FALSE(ThemeSettings::read(nullptr).has_value());
  kvstorage::MemoryKvBackend backend;
  const auto store = kvstorage::Store::open(backend);
  CHECK_FALSE(ThemeSettings::read(&store).has_value());
}

TEST_CASE("ThemeSettings: the text of the file is read") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["ui.theme"] = "version = 1\ntheme = 'stone-light'\n";
  const auto store = kvstorage::Store::open(backend);
  CHECK(ThemeSettings::read(&store) == ui::THEME_ID_STONE_LIGHT);
}

TEST_CASE("ThemeSettings: a name that no theme has follows the system") {
  for (const char* const text :
       {"theme = 'neon-dark'\n", "theme = 'Stone Light'\n", "theme = 3\n"}) {
    CAPTURE(text);
    kvstorage::MemoryKvBackend backend;
    backend.texts["ui.theme"] = text;
    const auto store = kvstorage::Store::open(backend);
    CHECK_FALSE(ThemeSettings::read(&store).has_value());
  }
}

TEST_CASE("ThemeSettings: what is written reads back the same") {
  kvstorage::MemoryKvBackend backend;
  auto store = kvstorage::Store::open(backend);
  ThemeSettings::write(store, ui::THEME_ID_DEEP_DARK);
  store.flush();
  REQUIRE(backend.saves > 0);
  const auto again = kvstorage::Store::open(backend);
  CHECK(ThemeSettings::read(&again) == ui::THEME_ID_DEEP_DARK);
  const std::string& text = backend.texts["ui.theme"];
  CHECK(text.find("version = 1") != std::string::npos);
  CHECK(text.find("theme = 'deep-dark'") != std::string::npos);
}

TEST_CASE("ThemeSettings: writing no theme removes it, to follow the system") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["ui.theme"] = "version = 1\ntheme = 'stone-light'\n";
  auto store = kvstorage::Store::open(backend);
  ThemeSettings::write(store, std::nullopt);
  CHECK_FALSE(ThemeSettings::read(&store).has_value());
  store.flush();
  const auto again = kvstorage::Store::open(backend);
  CHECK_FALSE(ThemeSettings::read(&again).has_value());
  CHECK(backend.texts["ui.theme"].find("stone-light") == std::string::npos);
}

}  // namespace iv::apps
