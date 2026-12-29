#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/ui/UserColor.h"
#include "kvstorage/MemoryKvBackend.h"

namespace iv::logcat {
namespace {

// The value of the first PutSetting among the commands, or none.
std::optional<kvstorage::Value> putValue(const std::vector<Cmd>& i_cmds) {
  for (const Cmd& cmd : i_cmds) {
    if (const auto* const put = std::get_if<PutSetting>(&cmd)) {
      return put->value;
    }
  }
  return std::nullopt;
}

// Gives the commands to a store.
void keep(const std::vector<Cmd>& i_cmds, kvstorage::Store& o_store) {
  for (const Cmd& cmd : i_cmds) {
    if (const auto* const put = std::get_if<PutSetting>(&cmd)) {
      REQUIRE(o_store.set(put->setting, put->value).has_value());
    } else if (const auto* const version = std::get_if<PutVersion>(&cmd)) {
      o_store.setVersion(version->section, version->version);
    }
  }
}

FilterItem item(const FilterKind i_kind) {
  FilterItem made;
  made.filter.kind = i_kind;
  return made;
}

TEST_CASE("AppSettings: no store gives the default state") {
  const AppState state = AppSettings::read(nullptr);
  CHECK(state.filters.items.empty());
  CHECK(state.filters.keepList);
  CHECK(state.search.recent.empty());
}

TEST_CASE("AppSettings: an empty store gives the default state") {
  kvstorage::MemoryKvBackend backend;
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  CHECK(state.filters.items.empty());
  CHECK(state.filters.lastId == 0U);
  CHECK(state.filters.keepList);
  for (const RecentValues& list : state.filters.recent) {
    CHECK(list.empty());
  }
}

TEST_CASE("AppSettings: a filter list goes to a value and back unchanged") {
  FiltersState filters;
  FilterItem negative = item(FILTER_KIND_NEGATIVE);
  negative.name = "noise";
  negative.filter.when.tag = TextMatch{"chatty|Choreographer", false};
  FilterItem color = item(FILTER_KIND_COLOR);
  color.color = ui::UserColor{ui::USER_HUE_MAGENTA, ui::USER_SHADE_LIGHTER};
  color.style = ui::USER_COLOR_STYLE_HIGHLIGHT;
  color.filter.when.levels =
      static_cast<LevelMask>((1U << LOG_LEVEL_ERROR) | (1U << LOG_LEVEL_FATAL));
  color.filter.when.message = TextMatch{R"(\bFATAL\b|"crash")", true};
  FilterItem positive = item(FILTER_KIND_POSITIVE);
  positive.filter.enabled = false;
  positive.filter.when.pid = TextMatch{"^1277$", false};
  positive.filter.when.tid = TextMatch{"5", true};
  positive.filter.when.line = TextMatch{"x", false};
  filters.items = {negative, color, positive};

  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  keep(AppSettings::filterList(filters), store);
  store.flush();
  const kvstorage::Store again = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&again);

  REQUIRE(state.filters.items.size() == 3U);
  CHECK(state.filters.lastId == 3U);
  for (size_t at = 0U; at < 3U; ++at) {
    const FilterItem& want = filters.items[at];
    const FilterItem& got = state.filters.items[at];
    CHECK(got.filter.id == at + 1U);
    CHECK(got.filter.kind == want.filter.kind);
    CHECK(got.filter.enabled == want.filter.enabled);
    CHECK(got.name == want.name);
    CHECK(got.color == want.color);
    CHECK(got.style == want.style);
    CHECK(got.filter.when.levels == want.filter.when.levels);
    for (const auto member : {&Predicate::pid, &Predicate::tid, &Predicate::tag,
                              &Predicate::message, &Predicate::line}) {
      const auto& a = want.filter.when.*member;
      const auto& b = got.filter.when.*member;
      CHECK(a.transform([](const TextMatch& i_match) {
        return i_match.pattern;
      }) == b.transform([](const TextMatch& i_match) {
        return i_match.pattern;
      }));
      CHECK(a.transform([](const TextMatch& i_match) {
        return i_match.ignoreCase;
      }) == b.transform([](const TextMatch& i_match) {
        return i_match.ignoreCase;
      }));
    }
  }
  // The file is easy to read: a block for each filter, the pattern as it is.
  const std::string& text = backend.texts.at("logcat.filters");
  CHECK(text.starts_with("version = 2\n"));
  CHECK(text.find("[[filters]]\nkind = 'negative'\nname = 'noise'\n") !=
        std::string::npos);
  CHECK(text.find("color = 'magenta-lighter'\nstyle = 'highlight'\n") !=
        std::string::npos);
  CHECK(text.find(R"(message = '\bFATAL\b|"crash"')") != std::string::npos);
}

TEST_CASE("AppSettings: a record with a bad kind is dropped") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.filters"] =
      "version = 1\n"
      "[[filters]]\nkind = 'strange'\ntag = 'a'\n"
      "[[filters]]\nname = 'no kind'\n"
      "[[filters]]\nkind = 'positive'\ntag = 'b'\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  REQUIRE(state.filters.items.size() == 1U);
  CHECK(state.filters.items[0].filter.when.tag.transform(
            [](const TextMatch& i_match) { return i_match.pattern; }) == "b");
  CHECK(state.filters.items[0].filter.id == 1U);
  CHECK(state.filters.lastId == 1U);
}

TEST_CASE("AppSettings: a field of the wrong type gets its default") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.filters"] =
      "version = 2\n"
      "[[filters]]\nkind = 'color'\nenabled = 'yes'\nname = 4\ncolor = 3\n"
      "tag = 7\nmessage = 'm'\nmessageIgnoreCase = 'x'\nlevels = 1\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  REQUIRE(state.filters.items.size() == 1U);
  const FilterItem& got = state.filters.items[0];
  CHECK(got.filter.enabled);
  CHECK(got.name.empty());
  // A color filter always has a color.
  CHECK(got.color.has_value());
  CHECK_FALSE(got.filter.when.tag.has_value());
  REQUIRE(got.filter.when.message.has_value());
  CHECK(got.filter.when.message.transform([](const TextMatch& i_match) {
    return i_match.ignoreCase;
  }) == false);
  CHECK(got.filter.when.levels == 0U);
}

TEST_CASE(
    "AppSettings: version 1 colors read as the user colors in their place") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.filters"] =
      "version = 1\n"
      "[[filters]]\nkind = 'positive'\ncolor = 5\ntag = 'a'\n"
      "[[filters]]\nkind = 'positive'\ncolor = 8\nstyle = 'highlight'\ntag = "
      "'b'\n"
      "[[filters]]\nkind = 'positive'\ncolor = 10\ntag = 'c'\n"
      "[[filters]]\nkind = 'positive'\ncolor = 'blue'\ntag = 'd'\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  REQUIRE(state.filters.items.size() == 4U);
  CHECK(state.filters.items[0].color ==
        ui::UserColor{ui::USER_HUE_CYAN, ui::USER_SHADE_DARKER});  // teal
  CHECK(state.filters.items[0].style == ui::USER_COLOR_STYLE_TEXT);
  CHECK(state.filters.items[1].color ==
        ui::UserColor{ui::USER_HUE_MAGENTA, ui::USER_SHADE_LIGHTER});  // pink
  // Not a mark, and in version 1 not a name either.
  CHECK_FALSE(state.filters.items[2].color);
  CHECK_FALSE(state.filters.items[3].color);
  CHECK(state.filters.keepList);
}

TEST_CASE("AppSettings: an unknown color is none, and an unknown style Text") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.filters"] =
      "version = 2\n"
      "[[filters]]\nkind = 'positive'\ncolor = 'teal'\nstyle = 'glow'\ntag = "
      "'a'\n"
      "[[filters]]\nkind = 'color'\ncolor = 'blue-'\ntag = 'b'\n"
      "[[filters]]\nkind = 'positive'\ncolor = 'green-darkest'\ntag = 'c'\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  REQUIRE(state.filters.items.size() == 3U);
  CHECK_FALSE(state.filters.items[0].color);
  CHECK(state.filters.items[0].style == ui::USER_COLOR_STYLE_TEXT);
  // A color filter always has one: Cyan.
  CHECK(state.filters.items[1].color ==
        ui::UserColor{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE});
  CHECK(state.filters.items[2].color ==
        ui::UserColor{ui::USER_HUE_GREEN, ui::USER_SHADE_DARKEST});
}

TEST_CASE("AppSettings: a newer version is read, and not written over") {
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.filters"] =
      "version = 3\n[[filters]]\nkind = 'positive'\ntag = 'a'\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  CHECK(state.filters.items.size() == 1U);
  CHECK_FALSE(state.filters.keepList);
}

TEST_CASE("AppSettings: the recent lists go to values and back") {
  AppState state;
  state.filters.recent[QUICK_FIELD_TAG] = {"ActivityManager", "chatty"};
  state.filters.recent[QUICK_FIELD_MESSAGE] = {R"(\d+ ms$)"};
  state.search.recent = {"ANR in", "timeout"};

  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  keep(AppSettings::quickRecent(state.filters, QUICK_FIELD_TAG), store);
  keep(AppSettings::quickRecent(state.filters, QUICK_FIELD_MESSAGE), store);
  keep(AppSettings::searchRecent(state.search), store);
  store.flush();
  const kvstorage::Store again = kvstorage::Store::open(backend);
  const AppState back = AppSettings::read(&again);
  CHECK(back.filters.recent[QUICK_FIELD_TAG] == state.filters.recent[2]);
  CHECK(back.filters.recent[QUICK_FIELD_MESSAGE] ==
        state.filters.recent[QUICK_FIELD_MESSAGE]);
  CHECK(back.filters.recent[QUICK_FIELD_PID].empty());
  CHECK(back.search.recent == state.search.recent);
  CHECK(backend.texts.at("logcat.recent").starts_with("version = 1\n"));
}

TEST_CASE("AppSettings: a recent list drops what it cannot keep") {
  kvstorage::MemoryKvBackend backend;
  std::string text = "tag = ['a', 3, '', '" + std::string(1001U, 'x') + "'";
  for (size_t at = 0U; at < 30U; ++at) {
    text += ", 'v" + std::to_string(at) + "'";
  }
  backend.texts["logcat.recent"] = text + "]\nsearch = 'not a list'\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  const RecentValues& tag = state.filters.recent[QUICK_FIELD_TAG];
  REQUIRE(tag.size() == RecentList::MAX_COUNT);
  CHECK(tag[0] == "a");
  CHECK(tag[1] == "v0");
  CHECK(state.search.recent.empty());
}

TEST_CASE("AppSettings: an empty filter list is written as an empty list") {
  const FiltersState filters;
  const std::optional<kvstorage::Value> value =
      putValue(AppSettings::filterList(filters));
  REQUIRE(value.has_value());
  CHECK(value == kvstorage::Value{kvstorage::Records{}});
}

TEST_CASE("AppSettings: the toggles come back after a restart") {
  AppState state;
  state.filters.quickMatchCase[QUICK_FIELD_TAG] = true;
  state.search.entered.ignoreCase = false;
  state.search.regex = true;

  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  keep(AppSettings::quickCase(state.filters), store);
  keep(AppSettings::searchOptions(state.search), store);
  store.flush();
  const kvstorage::Store again = kvstorage::Store::open(backend);
  const AppState back = AppSettings::read(&again);
  CHECK(back.filters.quickMatchCase == state.filters.quickMatchCase);
  CHECK_FALSE(back.search.entered.ignoreCase);
  CHECK(back.search.regex);
  CHECK(backend.texts.at("logcat.toggles").starts_with("version = 1\n"));
}

TEST_CASE("AppSettings: the lines of each view come back after a restart") {
  AppState state;
  state.maxLines = {4U, 10U};
  state.tableBorders = true;
  kvstorage::MemoryKvBackend backend;
  kvstorage::Store store = kvstorage::Store::open(backend);
  keep(AppSettings::maxLines(state, LOG_VIEW_KIND_PAGE), store);
  keep(AppSettings::maxLines(state, LOG_VIEW_KIND_WIDGET), store);
  keep(AppSettings::tableBorders(state), store);
  store.flush();
  const kvstorage::Store again = kvstorage::Store::open(backend);
  CHECK(AppSettings::read(&again).maxLines == MaxLinesOfViews{4U, 10U});
  CHECK(AppSettings::read(&again).tableBorders);
  CHECK(backend.texts.at("logcat.view").starts_with("version = 1\n"));
}

TEST_CASE("AppSettings: a number of lines that does not fit is 1") {
  CHECK(AppSettings::read(nullptr).maxLines == MaxLinesOfViews{1U, 1U});
  for (const char* const text : {"0", "11", "-3", "2.5", "'4'"}) {
    kvstorage::MemoryKvBackend backend;
    backend.texts["logcat.view"] =
        "widgetMaxLines = 3\npageMaxLines = " + std::string(text) + "\n";
    const kvstorage::Store store = kvstorage::Store::open(backend);
    CHECK(AppSettings::read(&store).maxLines == MaxLinesOfViews{1U, 3U});
  }
}

TEST_CASE("AppSettings: table borders that are not a flag are off") {
  CHECK_FALSE(AppSettings::read(nullptr).tableBorders);
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.view"] = "tableBorders = 1\n";
  const kvstorage::Store store = kvstorage::Store::open(backend);
  CHECK_FALSE(AppSettings::read(&store).tableBorders);
}

TEST_CASE("AppSettings: the recent values are on, until they are turned off") {
  CHECK(AppSettings::read(nullptr).filters.keepsRecent);
  kvstorage::MemoryKvBackend backend;
  backend.texts["logcat.view"] = "recentValues = 0\n";
  kvstorage::Store store = kvstorage::Store::open(backend);
  CHECK(AppSettings::read(&store).filters.keepsRecent);
  AppState state;
  state.filters.keepsRecent = false;
  keep(AppSettings::recentShown(state), store);
  store.flush();
  const kvstorage::Store again = kvstorage::Store::open(backend);
  CHECK_FALSE(AppSettings::read(&again).filters.keepsRecent);
  CHECK_FALSE(AppSettings::read(&again).search.keepsRecent);
}

TEST_CASE("AppSettings: with no toggles kept, every button is off") {
  kvstorage::MemoryKvBackend backend;
  const kvstorage::Store store = kvstorage::Store::open(backend);
  const AppState state = AppSettings::read(&store);
  CHECK(state.search.entered.ignoreCase);
  CHECK_FALSE(state.search.regex);
  CHECK_FALSE(state.filters.quickMatchCase[QUICK_FIELD_PID]);
}

}  // namespace
}  // namespace iv::logcat
