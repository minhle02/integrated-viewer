#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "FakeCatalog.h"
#include "iv/config/app/ConfigUpdate.h"
#include "iv/config/app/ImportReader.h"
#include "iv/config/app/ImportVerdicts.h"

namespace iv::config {
namespace {

constexpr std::string_view TEXT = R"(format = 1
[[filter-sets]]
name = 'Car'
on = true
extra = 1
[[filter-sets.filters]]
name = 'a'

[[filter-sets]]
name = 'Boot'

[[quick-groups]]
name = 'car'

[settings.'ui.theme']
theme = 'dark'
other = 1

[settings.'integrated.layout']
layout = 'one'
)";

ConfigState step(ConfigState i_state, ConfigMsg i_msg,
                 std::vector<ConfigCmd>* const o_cmds = nullptr) {
  auto next = ConfigUpdate::apply(std::move(i_state), std::move(i_msg));
  if (o_cmds != nullptr) {
    *o_cmds = next.out;
  }
  return std::move(next.state);
}

ConfigState stagedState(FakeCatalog& o_fake, const std::string_view i_text) {
  const ConfigCatalog catalog = o_fake.catalog();
  ConfigState state = step({}, ImportOpened{});
  state = step(std::move(state), TabPicked{IMPORT_TAB_TEXT});
  state = step(std::move(state), TextEdited{std::string(i_text)});
  return step(std::move(state),
              DocumentRead{.source = "pasted text",
                           .content = ImportReader::read(i_text, catalog)});
}

const Staged& stagedOf(const ConfigState& i_state) {
  return std::get<Staged>(i_state.window);
}

}  // namespace

TEST_CASE("Import: it stages what the app knows, and names the rest") {
  FakeCatalog fake;
  const auto content = ImportReader::read(TEXT, fake.catalog());
  REQUIRE(content.has_value());
  REQUIRE(content->lists.size() == 1U);
  const StagedList& list = content->lists[0];
  REQUIRE(list.items.size() == 2U);
  // The unknown field is gone, and the switch is off.
  CHECK(list.items[0].item.fields ==
        record({{"name", std::string("Car")}, {"on", false}}));
  CHECK(list.items[0].rows.size() == 1U);
  REQUIRE(content->settings.size() == 1U);
  CHECK(content->settings[0].summary == "theme: dark");
  CHECK(
      content->skipped ==
      std::vector<std::string>{"quick-groups: this app does not have it",
                               "integrated.layout: this app does not have it"});
}

TEST_CASE("Import: a newer part is skipped, and an empty text is an error") {
  FakeCatalog fake;
  const auto content = ImportReader::read(
      "format = 1\n[versions]\nfilter-sets = 4\n[[filter-sets]]\nname = 'a'\n"
      "[settings.'ui.theme']\nversion = 2\ntheme = 'dark'\n",
      fake.catalog());
  REQUIRE(content.has_value());
  CHECK(content->lists.empty());
  CHECK(content->settings.empty());
  CHECK(content->skipped.size() == 2U);
  CHECK_FALSE(ImportReader::read("format = 1\n", fake.catalog()).has_value());
}

TEST_CASE("Import: a name that is taken, twice or empty is refused") {
  FakeCatalog fake;
  fake.items = {FakeCatalog::item("car", 0U)};
  fake.room = 2U;
  ConfigState state = stagedState(
      fake,
      "format = 1\n[[filter-sets]]\nname = 'CAR'\n[[filter-sets]]\nname = 'b'\n"
      "[[filter-sets]]\nname = 'B'\n[[filter-sets]]\nname = ' '\n"
      "[[filter-sets]]\nname = 'big'\n[[filter-sets.filters]]\nname = '1'\n"
      "[[filter-sets.filters]]\nname = '2'\n[[filter-sets.filters]]\n"
      "name = '3'\n");
  CHECK(ImportVerdicts::of(stagedOf(state).content.lists[0]) ==
        std::vector<NameVerdict>{NAME_VERDICT_IN_USE, NAME_VERDICT_OK,
                                 NAME_VERDICT_IN_USE, NAME_VERDICT_EMPTY,
                                 NAME_VERDICT_NO_ROOM});
  // A new name is accepted.
  state = step(std::move(state), NameEdited{0U, 0U, std::nullopt, "Car 2"});
  CHECK(ImportVerdicts::of(stagedOf(state).content.lists[0])[0] ==
        NAME_VERDICT_OK);
}

TEST_CASE("Import: apply sends the accepted items and keeps the settings") {
  FakeCatalog fake;
  fake.items = {FakeCatalog::item("Boot", 0U)};
  ConfigState state = stagedState(fake, TEXT);
  state = step(std::move(state), SwitchToggled{0U, 0U});
  state = step(std::move(state), NameEdited{0U, 0U, 0U, "renamed"});
  std::vector<ConfigCmd> cmds;
  state = step(std::move(state), ApplyPressed{}, &cmds);
  CHECK(std::holds_alternative<Closed>(state.window));
  CHECK(state.restartNeeded);
  REQUIRE(cmds.size() == 2U);
  const auto& add = std::get<AddItems>(cmds[0]);
  REQUIRE(add.items.size() == 1U);
  CHECK(add.items[0].fields ==
        record({{"name", std::string("Car")}, {"on", true}}));
  CHECK(add.items[0].rows[0] == record({{"name", std::string("renamed")}}));
  CHECK(std::get<KeepPending>(cmds[1]).tables.size() == 1U);
}

TEST_CASE("Import: apply does nothing while it would add nothing") {
  FakeCatalog fake;
  ConfigState state = stagedState(fake, TEXT);
  state = step(std::move(state), TakeToggled{0U, 0U});
  state = step(std::move(state), TakeToggled{0U, 1U});
  state = step(std::move(state), TakeToggled{std::nullopt, 0U});
  std::vector<ConfigCmd> cmds;
  state = step(std::move(state), ApplyPressed{}, &cmds);
  CHECK(cmds.empty());
  CHECK(std::holds_alternative<Staged>(state.window));
  // Back keeps the pasted text.
  state = step(std::move(state), BackPressed{});
  CHECK(std::get<Importing>(state.window).text == TEXT);
}

TEST_CASE("Export: the user picks items, or parts") {
  FakeCatalog fake;
  fake.items = {FakeCatalog::item("a", 1U), FakeCatalog::item("b", 0U)};
  Snapshot snapshot;
  snapshot.lists.push_back({.id = "filter-sets",
                            .title = "Filter sets",
                            .note = "",
                            .rowsKey = "filters",
                            .version = 3,
                            .items = fake.items});
  ConfigState state = step(
      {},
      ExportOpened{.snapshot = snapshot, .list = "filter-sets", .item = 1U});
  std::vector<ConfigCmd> cmds;
  state = step(std::move(state), CopyPressed{}, &cmds);
  REQUIRE(cmds.size() == 1U);
  const std::string& text = std::get<SetClipboard>(cmds[0]).text;
  CHECK(text.contains("name = 'b'"));
  CHECK_FALSE(text.contains("name = 'a'"));
  CHECK(std::get<Copied>(state.window).text == text);

  state = step(std::move(state),
               ExportOpened{.snapshot = snapshot, .list = {}, .item = {}});
  state = step(std::move(state), SavePressed{}, &cmds);
  REQUIRE(cmds.size() == 1U);
  CHECK(std::get<SaveFile>(cmds[0]).name == "configuration.toml");
}

}  // namespace iv::config
