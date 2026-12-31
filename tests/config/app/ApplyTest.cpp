#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "FakeCatalog.h"
#include "MemoryKvBackend.h"
#include "iv/config/app/ApplyPlan.h"
#include "iv/config/app/ExportWriter.h"
#include "iv/config/app/PendingImport.h"
#include "iv/kvstorage/Store.h"

namespace iv::config {
namespace {

using kvstorage::MemoryKvBackend;

std::vector<kvstorage::SettingsTable> themeTables(const std::string& i_theme) {
  kvstorage::SettingsTable table{.section = "ui.theme", .values = {}};
  table.values.set("theme", i_theme);
  table.values.setVersion(1);
  return {table};
}

}  // namespace

TEST_CASE("PendingImport: a setting waits for the next start") {
  FakeCatalog fake;
  const ConfigCatalog catalog = fake.catalog();
  MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  REQUIRE(store.set({"ui.theme", "theme"}, std::string("light")));

  std::vector<kvstorage::SettingsTable> tables = themeTables("dark");
  kvstorage::SettingsTable layout{.section = "integrated.layout", .values = {}};
  layout.values.set("layout", std::string("one"));
  tables.push_back(layout);
  PendingImport::keep(store, tables);
  CHECK(store.get({"ui.theme", "theme"}) ==
        kvstorage::Value{std::string("light")});
  CHECK(PendingImport::effective(store, {"ui.theme", "theme"}) ==
        kvstorage::Value{std::string("dark")});
  // An export gives what the next start has.
  CHECK(ExportWriter::write(ExportWriter::take(catalog, &store))
            .contains("theme = 'dark'"));

  // A later change of the app does not undo the import.
  REQUIRE(store.set({"ui.theme", "theme"}, std::string("system")));
  PendingImport::apply(store, catalog);
  CHECK(store.get({"ui.theme", "theme"}) ==
        kvstorage::Value{std::string("dark")});
  CHECK(store.section("ui.theme")->version() == 1);
  // A key that no part allows is not written, and stays.
  CHECK_FALSE(store.get({"integrated.layout", "layout"}).has_value());
  REQUIRE(PendingImport::waiting(store).size() == 1U);
  CHECK(PendingImport::waiting(store)[0].section == "integrated.layout");
}

TEST_CASE("ExportWriter: a list with no item is an empty list") {
  FakeCatalog fake;
  const ConfigCatalog catalog = fake.catalog();
  CHECK(ExportWriter::write(ExportWriter::take(catalog, nullptr))
            .contains("filter-sets = []"));
}

TEST_CASE("ApplyPlan: an error changes nothing") {
  FakeCatalog fake;
  fake.room = 1U;
  fake.items = {FakeCatalog::item("a", 1U)};
  const ConfigCatalog catalog = fake.catalog();
  const auto read = [&catalog](const std::string& i_text,
                               const bool i_replaceAll) {
    return ApplyPlan::read("format = 1\n" + i_text, catalog, nullptr,
                           i_replaceAll);
  };
  CHECK_FALSE(read("[[filter-sets]]\n", false).has_value());
  CHECK_FALSE(
      read("[[filter-sets]]\nname = 'x'\n[[filter-sets]]\nname = 'X'\n", false)
          .has_value());
  CHECK_FALSE(read("filter-sets = []\n", true).has_value());
  CHECK(read("filter-sets = []\n", false).has_value());
  const std::string two =
      "[[filter-sets]]\nname = 'b'\n[[filter-sets.filters]]\nname = '1'\n"
      "[[filter-sets.filters]]\nname = '2'\n";
  // The room is 1 more than the one filter of the app.
  CHECK(read(two, true).has_value());
  CHECK_FALSE(read(two, false).has_value());
  CHECK(read("[[filter-sets]]\nname = 'a'\n[[filter-sets.filters]]\n"
             "name = '1'\n[[filter-sets.filters]]\nname = '2'\n",
             false)
            .has_value());
}

TEST_CASE("ApplyPlan: it names what it skips and keeps what differs") {
  FakeCatalog fake;
  const ConfigCatalog catalog = fake.catalog();
  MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  REQUIRE(store.set({"ui.theme", "theme"}, std::string("dark")));
  const auto same = ApplyPlan::read(
      "format = 1\n[[quick-groups]]\nname = 'a'\n[settings.'ui.theme']\n"
      "theme = 'dark'\n",
      catalog, &store, false);
  REQUIRE(same.has_value());
  CHECK(same->skipped == std::vector<std::string>{"quick-groups"});
  CHECK(same->settings.empty());
  const auto other =
      ApplyPlan::read("format = 1\n[settings.'ui.theme']\ntheme = 'light'\n",
                      catalog, &store, false);
  REQUIRE(other.has_value());
  CHECK(other->settings.size() == 1U);
}

}  // namespace iv::config
