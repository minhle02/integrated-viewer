#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/filters/FilterChanges.h"
#include "iv/logcat/app/filters/FiltersUpdate.h"
#include "iv/logcat/app/filters/RowColor.h"
#include "iv/mvu/Compose.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

std::vector<FiltersOut> apply(FiltersState& o_state, const FiltersMsg& i_msg) {
  return mvu::Compose::child<FiltersUpdate>(o_state, i_msg);
}

// The true color of a hue, by its number.
ui::UserColor hueColor(const uint8_t i_hue) {
  return {static_cast<ui::UserHue>(i_hue), ui::USER_SHADE_TRUE};
}

// A filter on a tag, in the true color of a hue. Its ID is given when it is
// added.
FilterItem onTag(const FilterKind i_kind, const std::string& i_tag,
                 const std::optional<uint8_t> i_hue = std::nullopt) {
  FilterItem item;
  item.filter.kind = i_kind;
  item.filter.when.tag = TextMatch{i_tag, false};
  if (i_hue) {
    item.color = hueColor(*i_hue);
  }
  return item;
}

// Applies, and answers that the engine took the set.
void applyAll(FiltersState& o_state) {
  apply(o_state, FiltersApplyPressed{});
  apply(o_state, FiltersReplied{});
}

// A positive, a negative and a color filter, with IDs 1 to 3, applied.
FiltersState three() {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A", 4U)});
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "B")});
  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "C", 7U)});
  applyAll(state);
  return state;
}

std::vector<FilterId> ids(const std::vector<FilterItem>& i_items) {
  std::vector<FilterId> found;
  found.reserve(i_items.size());
  for (const FilterItem& item : i_items) {
    found.push_back(item.filter.id);
  }
  return found;
}

// The layer submitted, if one is.
std::optional<FiltersSubmitted> submitted(
    const std::vector<FiltersOut>& i_out) {
  if (i_out.empty()) {
    return std::nullopt;
  }
  return std::get<FiltersSubmitted>(i_out.front());
}

// The one layer that was submitted.
FiltersSubmitted sent(const std::vector<FiltersOut>& i_out) {
  REQUIRE(i_out.size() == 1U);
  return std::get<FiltersSubmitted>(i_out.front());
}

bool needsReading(const FiltersState& i_state) {
  return FilterChanges::needsReading(i_state);
}

TEST_CASE("Filters get IDs, which are not used again") {
  FiltersState state = three();
  REQUIRE(ids(state.sets.front().items) == std::vector<FilterId>{1U, 2U, 3U});
  apply(state, FilterRemoved{3U});
  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "D")});
  REQUIRE(ids(state.sets.front().items) == std::vector<FilterId>{1U, 2U, 4U});
  apply(state, FilterMoved{4U, FILTER_STEP_UP});
  apply(state, FilterMoved{1U, FILTER_STEP_UP});
  apply(state, FilterMoved{9U, FILTER_STEP_DOWN});
  REQUIRE(ids(state.sets.front().items) == std::vector<FilterId>{1U, 4U, 2U});
}

TEST_CASE("Apply submits the list as layer 1, in order, and no quick filter") {
  FiltersState state;
  REQUIRE(apply(state, FiltersApplyPressed{}).empty());
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "B")});
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A", 2U)});
  apply(state, QuickEdited{.pid = std::nullopt,
                           .tid = std::nullopt,
                           .tag = std::nullopt,
                           .message = TextMatch{"boot", true}});
  const FiltersSubmitted layer = sent(apply(state, FiltersApplyPressed{}));
  REQUIRE(layer.layer == LAYER_FILTERS);
  REQUIRE(layer.filters.size() == 2U);
  REQUIRE(layer.filters[0].id == 1U);
  REQUIRE(layer.filters[1].id == 2U);
  REQUIRE(std::holds_alternative<FiltersApplying>(state.phase));
  // One layer at a time.
  REQUIRE(apply(state, FiltersApplyPressed{}).empty());
  apply(state, FiltersReplied{});
  REQUIRE(std::holds_alternative<FiltersEditing>(state.phase));
  REQUIRE(state.applied.filters.size() == 2U);
  // What was typed in the quick filter waits for its own apply.
  REQUIRE(!FilterChanges::listNeedsReading(state));
  REQUIRE(FilterChanges::quickNeedsReading(state));
  REQUIRE(!state.applied.quick.message.has_value());
}

TEST_CASE("Only the filters that are on are sent, and a quick filter is one") {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "B")});
  FilterItem off = onTag(FILTER_KIND_POSITIVE, "A");
  off.filter.enabled = false;
  apply(state, FilterAdded{off});
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "C")});

  const FiltersSubmitted list = sent(apply(state, FiltersApplyPressed{}));
  REQUIRE(list.filters.size() == 2U);
  REQUIRE(list.filters[0].id == 1U);
  REQUIRE(list.filters[1].id == 3U);
  apply(state, FiltersReplied{});
  // The list as the user has it is what the app calls applied.
  REQUIRE(state.applied.filters.size() == 3U);

  apply(state, QuickEdited{.pid = TextMatch{"12", false},
                           .tid = std::nullopt,
                           .tag = TextMatch{"Gps", true},
                           .message = std::nullopt});
  const FiltersSubmitted quick = sent(apply(state, QuickApplyPressed{}));
  REQUIRE(quick.layer == LAYER_QUICK);
  // One positive filter with all the conditions, which has no id of its own.
  REQUIRE(quick.filters.size() == 1U);
  REQUIRE(quick.filters[0].kind == FILTER_KIND_POSITIVE);
  REQUIRE(quick.filters[0].enabled);
  REQUIRE(quick.filters[0].when.pid.has_value());
  REQUIRE(quick.filters[0].when.tag.has_value());
}

TEST_CASE("A color filter whose pattern is not right is told at once") {
  FiltersState state = three();
  CHECK_FALSE(state.colorError.has_value());

  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "(", 2U)});
  REQUIRE(state.colorError.has_value());
  CHECK(testsupport::Required::of(state.colorError).filterId ==
        std::optional<FilterId>(4U));
  CHECK_FALSE(
      testsupport::Required::of(state.colorError).error.message.empty());
  // Nothing goes to the engine for it: colors are the app's.
  CHECK(std::holds_alternative<FiltersEditing>(state.phase));

  // Off, it is not used, so nothing is wrong.
  apply(state, FilterToggled{4U, false});
  CHECK_FALSE(state.colorError.has_value());
  apply(state, FilterToggled{4U, true});
  CHECK(state.colorError.has_value());

  FilterItem fixed = onTag(FILTER_KIND_COLOR, "D", 2U);
  fixed.filter.id = 4U;
  apply(state, FilterChanged{fixed});
  CHECK_FALSE(state.colorError.has_value());
}

TEST_CASE("A refused set is told, and the engine keeps the one before") {
  FiltersState state = three();
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "(")});
  apply(state, FiltersApplyPressed{});
  apply(state, FiltersReplied{RequestError{
                   4U, {base::ERROR_CODE_INVALID_ARGUMENT, "invalid"}}});
  const auto* const rejected = std::get_if<FiltersRejected>(&state.phase);
  REQUIRE(rejected != nullptr);
  REQUIRE(rejected->error.filterId == std::optional<FilterId>(4U));
  REQUIRE(state.applied.filters.size() == 2U);  // the color one is not sent
  REQUIRE(state.sets.front().items.size() == 4U);
  apply(state, FilterRemoved{4U});
  REQUIRE(std::holds_alternative<FiltersEditing>(state.phase));
}

TEST_CASE("What only changes how rows are drawn needs no reading") {
  FiltersState state = three();
  FilterItem renamed = state.sets.front().items[0];
  renamed.name = "errors";
  renamed.color = hueColor(2U);
  renamed.style = ui::USER_COLOR_STYLE_HIGHLIGHT;
  apply(state, FilterChanged{renamed});
  apply(state, FilterMoved{3U, FILTER_STEP_UP});
  apply(state, FilterToggled{3U, false});
  REQUIRE(!needsReading(state));
  apply(state, FilterToggled{3U, true});
  REQUIRE(!needsReading(state));
  apply(state, FilterRemoved{3U});
  REQUIRE(!needsReading(state));
  // A filter that is added but off changes nothing either.
  FilterItem off = onTag(FILTER_KIND_NEGATIVE, "D");
  off.filter.enabled = false;
  apply(state, FilterAdded{off});
  REQUIRE(!needsReading(state));
}

TEST_CASE("A change to what is shown needs reading") {
  const FiltersState applied = three();
  const auto changed = [&applied](const FiltersMsg& i_msg) {
    FiltersState state = applied;
    apply(state, i_msg);
    return needsReading(state);
  };
  REQUIRE(changed(FilterAdded{onTag(FILTER_KIND_NEGATIVE, "D")}));
  REQUIRE(changed(FilterRemoved{1U}));
  REQUIRE(changed(FilterRemoved{2U}));
  REQUIRE(changed(FilterToggled{2U, false}));
  REQUIRE(changed(FiltersAllToggled{false}));
  REQUIRE(changed(QuickEdited{.pid = TextMatch{"1", false},
                              .tid = std::nullopt,
                              .tag = std::nullopt,
                              .message = std::nullopt}));

  FilterItem other = applied.sets.front().items[1];
  other.filter.when.tag = TextMatch{"B", true};  // case now ignored
  REQUIRE(changed(FilterChanged{other}));
  other = applied.sets.front().items[0];
  other.filter.kind = FILTER_KIND_COLOR;
  REQUIRE(changed(FilterChanged{other}));
}

TEST_CASE("Nothing about a color filter needs reading or is sent") {
  FiltersState state = three();
  const auto nothingSent = [&state]() {
    return apply(state, FiltersApplyPressed{}).empty() && !needsReading(state);
  };

  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "D", 1U)});  // 4
  REQUIRE(nothingSent());
  FilterItem edited = state.sets.front().items[3];
  edited.filter.when.tag = TextMatch{"E", true};
  edited.color = hueColor(2U);
  apply(state, FilterChanged{edited});
  REQUIRE(nothingSent());
  apply(state, FilterToggled{4U, false});
  REQUIRE(nothingSent());
  apply(state, FilterToggled{4U, true});
  REQUIRE(nothingSent());
  apply(state, FiltersAllToggled{true});
  REQUIRE(nothingSent());
  apply(state, FilterRemoved{4U});
  REQUIRE(nothingSent());
  REQUIRE(std::holds_alternative<FiltersEditing>(state.phase));
}

TEST_CASE("A color filter is left out of every set sent") {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "C", 7U)});     // 1
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "B")});      // 2
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A", 4U)});  // 3

  const FiltersSubmitted applying = sent(apply(state, FiltersApplyPressed{}));
  REQUIRE(applying.layer == LAYER_FILTERS);
  REQUIRE(FilterChanges::setOf(state).filters.size() == 2U);
  REQUIRE(applying.filters.size() == 2U);
  REQUIRE(applying.filters[0].id == 2U);
  REQUIRE(applying.filters[1].id == 3U);
  apply(state, FiltersReplied{});
  REQUIRE(state.applied.filters.size() == 2U);

  // The quick filter and the levels go in a layer of their own.
  const FiltersSubmitted level =
      sent(apply(state, LevelToggled{LOG_LEVEL_ERROR}));
  REQUIRE(level.layer == LAYER_QUICK);
  REQUIRE(level.filters.size() == 1U);
  apply(state, FiltersReplied{});
  REQUIRE(state.applied.filters.size() == 2U);
  apply(state, QuickEdited{.pid = std::nullopt,
                           .tid = std::nullopt,
                           .tag = TextMatch{"Gps", true},
                           .message = std::nullopt});
  const FiltersSubmitted quick = sent(apply(state, QuickApplyPressed{}));
  REQUIRE(quick.layer == LAYER_QUICK);
  REQUIRE(quick.filters.size() == 1U);
}

TEST_CASE("A level button applies itself, and nothing else pending") {
  FiltersState state = three();
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "D")});
  const FiltersSubmitted set =
      sent(apply(state, LevelToggled{LOG_LEVEL_ERROR}));
  REQUIRE(set.layer == LAYER_QUICK);
  REQUIRE(set.filters.size() == 1U);
  REQUIRE(set.filters[0].when.levels == 1U << LOG_LEVEL_ERROR);
  apply(state, FiltersReplied{});
  REQUIRE(needsReading(state));  // the filter added still waits

  const FiltersSubmitted again =
      sent(apply(state, LevelToggled{LOG_LEVEL_ERROR}));
  REQUIRE(again.layer == LAYER_QUICK);
  REQUIRE(again.filters.empty());  // no condition left: an empty layer
  apply(state, FiltersReplied{});
  REQUIRE(submitted(apply(state, LevelToggled{LOG_LEVEL_UNKNOWN})) ==
          std::nullopt);
}

TEST_CASE("The quick filter applies alone, apart from the list's changes") {
  FiltersState state = three();
  apply(state, FilterToggled{2U, false});  // waits for the list's Apply
  REQUIRE(apply(state, QuickApplyPressed{}).empty());  // nothing typed
  apply(state, QuickEdited{.pid = std::nullopt,
                           .tid = std::nullopt,
                           .tag = TextMatch{"Gps", true},
                           .message = std::nullopt});
  REQUIRE(FilterChanges::quickNeedsReading(state));
  const FiltersSubmitted layer = sent(apply(state, QuickApplyPressed{}));
  REQUIRE(layer.layer == LAYER_QUICK);
  REQUIRE(layer.filters.size() == 1U);
  REQUIRE(layer.filters[0].when.tag.has_value());
  // What the engine will have: the list it has now, and this quick filter.
  const auto* const applying = std::get_if<FiltersApplying>(&state.phase);
  REQUIRE(applying != nullptr);
  REQUIRE(applying->sent.filters.size() == 2U);
  REQUIRE(applying->sent.filters[1].enabled);  // as the engine has it
  REQUIRE(applying->sent.quick.tag.has_value());
  apply(state, FiltersReplied{});
  REQUIRE(!FilterChanges::quickNeedsReading(state));
  REQUIRE(FilterChanges::listNeedsReading(state));
}

TEST_CASE("Clearing the quick filter applies at once, levels and all") {
  FiltersState state = three();
  apply(state, LevelToggled{LOG_LEVEL_ERROR});
  apply(state, FiltersReplied{});
  apply(state, QuickEdited{.pid = TextMatch{"1", true},
                           .tid = std::nullopt,
                           .tag = std::nullopt,
                           .message = std::nullopt});
  const FiltersSubmitted set = sent(apply(state, QuickCleared{}));
  REQUIRE(set.layer == LAYER_QUICK);
  REQUIRE(set.filters.empty());
  REQUIRE(!FilterChanges::isSet(state.quick));
  apply(state, FiltersReplied{});
  REQUIRE(apply(state, QuickCleared{}).empty());
}

TEST_CASE("One checkbox sets all of them") {
  FiltersState state = three();
  apply(state, FiltersAllToggled{false});
  for (const FilterItem& item : state.sets.front().items) {
    REQUIRE(!item.filter.enabled);
  }
}

TEST_CASE("A row takes the first color filter's color, else the positive's") {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A", 4U)});  // 1
  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "B", 7U)});     // 2
  apply(state, FilterAdded{onTag(FILTER_KIND_COLOR, "C", 6U)});     // 3
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "D")});      // 4
  // The hue of the look, or none.
  const auto color = [&state](const std::vector<FilterId>& i_matching) {
    return RowColor::of(state.active, i_matching)
        .transform([](const ui::UserLook& i_look) {
          return static_cast<uint8_t>(i_look.color.hue);
        });
  };
  REQUIRE(color({}) == std::nullopt);
  REQUIRE(color({1U}) == std::optional<uint8_t>(4U));
  REQUIRE(color({1U, 2U, 3U}) == std::optional<uint8_t>(7U));
  // The user's order decides, as it is now.
  apply(state, FilterMoved{3U, FILTER_STEP_UP});
  REQUIRE(color({1U, 2U, 3U}) == std::optional<uint8_t>(6U));
  apply(state, FilterToggled{3U, false});
  apply(state, FilterToggled{2U, false});
  REQUIRE(color({1U, 2U, 3U}) == std::optional<uint8_t>(4U));
  // The first positive filter matching supplies the color, even none.
  apply(state, FilterMoved{4U, FILTER_STEP_UP});
  apply(state, FilterMoved{4U, FILTER_STEP_UP});
  apply(state, FilterMoved{4U, FILTER_STEP_UP});
  REQUIRE(color({1U, 4U}) == std::nullopt);
}

QuickEdited quickTag(const char* i_tag) {
  return QuickEdited{.pid = std::nullopt,
                     .tid = std::nullopt,
                     .tag = TextMatch{i_tag, false},
                     .message = std::nullopt};
}

template <class T>
bool has(const std::vector<FiltersOut>& i_out) {
  return std::ranges::any_of(i_out, [](const FiltersOut& i_one) {
    return std::holds_alternative<T>(i_one);
  });
}

TEST_CASE(
    "With the recent values off, a quick field is applied, not recorded") {
  FiltersState state;
  state.recent[QUICK_FIELD_TAG] = {"chatty"};
  state.keepsRecent = false;
  apply(state, quickTag("ActivityManager"));
  CHECK(submitted(apply(state, QuickCommitted{QUICK_FIELD_TAG})).has_value());
  CHECK(apply(state, FiltersReplied{}).empty());
  CHECK(state.recent[QUICK_FIELD_TAG] == RecentValues{"chatty"});
}

TEST_CASE("QuickCommitted applies the quick filter, and records on the reply") {
  FiltersState state;
  apply(state, quickTag("ActivityManager"));
  const auto out = apply(state, QuickCommitted{QUICK_FIELD_TAG});
  REQUIRE(submitted(out).has_value());
  CHECK(submitted(out).transform([](const FiltersSubmitted& i_out) {
    return i_out.layer;
  }) == LAYER_QUICK);
  CHECK(state.recent[QUICK_FIELD_TAG].empty());
  const auto replied = apply(state, FiltersReplied{});
  REQUIRE(replied.size() == 1U);
  CHECK(std::get<QuickRecentChanged>(replied.front()).field == QUICK_FIELD_TAG);
  CHECK(state.recent[QUICK_FIELD_TAG] == RecentValues{"ActivityManager"});
  CHECK(state.committing == 0U);
}

TEST_CASE("QuickCommitted records at once when the engine has the filter") {
  FiltersState state;
  apply(state, quickTag("chatty"));
  apply(state, QuickApplyPressed{});
  apply(state, FiltersReplied{});
  REQUIRE(state.recent[QUICK_FIELD_TAG].empty());
  const auto out = apply(state, QuickCommitted{QUICK_FIELD_TAG});
  CHECK(has<QuickRecentChanged>(out));
  CHECK(state.recent[QUICK_FIELD_TAG] == RecentValues{"chatty"});
  // The same value again changes nothing.
  CHECK(apply(state, QuickCommitted{QUICK_FIELD_TAG}).empty());
}

TEST_CASE("QuickCommitted during a reply waits for the reply") {
  FiltersState state;
  apply(state, quickTag("chatty"));
  apply(state, QuickApplyPressed{});
  REQUIRE(apply(state, QuickCommitted{QUICK_FIELD_TAG}).empty());
  CHECK(state.recent[QUICK_FIELD_TAG].empty());
  const auto out = apply(state, FiltersReplied{});
  CHECK(has<QuickRecentChanged>(out));
  CHECK(state.recent[QUICK_FIELD_TAG] == RecentValues{"chatty"});
}

TEST_CASE("QuickCommitted records nothing after a refusal") {
  FiltersState state;
  apply(state, quickTag("("));
  apply(state, QuickCommitted{QUICK_FIELD_TAG});
  const auto out = apply(state, FiltersReplied{RequestError{}});
  CHECK_FALSE(has<QuickRecentChanged>(out));
  CHECK(state.recent[QUICK_FIELD_TAG].empty());
  CHECK(state.committing == 0U);
}

TEST_CASE("QuickCommitted of an empty field records nothing") {
  FiltersState state;
  CHECK(apply(state, QuickCommitted{QUICK_FIELD_PID}).empty());
  apply(state, quickTag("a"));
  apply(state, QuickApplyPressed{});
  apply(state, FiltersReplied{});
  apply(state, QuickEdited{});
  apply(state, QuickCommitted{QUICK_FIELD_TAG});
  apply(state, FiltersReplied{});
  CHECK(state.recent[QUICK_FIELD_TAG].empty());
}

TEST_CASE("QuickCommitted during a list apply sends the quick filter after") {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A")});
  apply(state, quickTag("chatty"));
  apply(state, FiltersApplyPressed{});
  REQUIRE(apply(state, QuickCommitted{QUICK_FIELD_TAG}).empty());
  const auto list = apply(state, FiltersReplied{});
  REQUIRE(submitted(list).has_value());
  CHECK(submitted(list).transform([](const FiltersSubmitted& i_out) {
    return i_out.layer;
  }) == LAYER_QUICK);
  const auto quick = apply(state, FiltersReplied{});
  CHECK(has<QuickRecentChanged>(quick));
}

TEST_CASE("QuickSet applies a whole quick filter, and records it") {
  FiltersState state;
  Predicate quick;
  quick.tag = TextMatch{"libc", true};
  quick.message = TextMatch{"boot", false};
  quick.levels = 0b0110000;
  const auto out = apply(state, QuickSet{quick});
  REQUIRE(submitted(out).has_value());
  const FiltersSubmitted first = submitted(out).value_or(FiltersSubmitted{});
  CHECK(first.layer == LAYER_QUICK);
  CHECK_FALSE(first.filters.empty());
  CHECK(state.quick.levels == quick.levels);

  apply(state, FiltersReplied{});
  CHECK(state.recent[QUICK_FIELD_TAG] == RecentValues{"libc"});
  CHECK(state.recent[QUICK_FIELD_MESSAGE] == RecentValues{"boot"});
  CHECK(state.recent[QUICK_FIELD_PID].empty());
  CHECK(state.committing == 0U);
}

TEST_CASE("QuickSet during a list apply sends the quick filter after") {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A")});
  apply(state, FiltersApplyPressed{});
  Predicate quick;
  quick.pid = TextMatch{"42", false};
  CHECK(apply(state, QuickSet{quick}).empty());
  const auto list = apply(state, FiltersReplied{});
  REQUIRE(submitted(list).has_value());
  CHECK(submitted(list).transform([](const FiltersSubmitted& i_out) {
    return i_out.layer;
  }) == LAYER_QUICK);
}

TEST_CASE("Each change to the list of filters gives SetsChanged") {
  FiltersState state;
  CHECK(has<SetsChanged>(
      apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A")})));
  FilterItem changed = state.sets.front().items.front();
  CHECK_FALSE(has<SetsChanged>(apply(state, FilterChanged{changed})));
  changed.name = "other";
  CHECK(has<SetsChanged>(apply(state, FilterChanged{changed})));
  CHECK(has<SetsChanged>(apply(state, FilterToggled{1U, false})));
  CHECK_FALSE(has<SetsChanged>(apply(state, FilterToggled{1U, false})));
  CHECK(has<SetsChanged>(apply(state, FiltersAllToggled{true})));
  apply(state, FilterAdded{onTag(FILTER_KIND_NEGATIVE, "B")});
  CHECK(has<SetsChanged>(apply(state, FilterMoved{2U, FILTER_STEP_UP})));
  CHECK(has<SetsChanged>(apply(state, FilterRemoved{2U})));
}

TEST_CASE("A reply alone, and the quick filter, give no SetsChanged") {
  FiltersState state;
  apply(state, FilterAdded{onTag(FILTER_KIND_POSITIVE, "A")});
  CHECK_FALSE(has<SetsChanged>(apply(state, FiltersApplyPressed{})));
  CHECK_FALSE(has<SetsChanged>(apply(state, FiltersReplied{})));
  CHECK_FALSE(has<SetsChanged>(apply(state, quickTag("x"))));
  CHECK_FALSE(has<SetsChanged>(apply(state, QuickApplyPressed{})));
}

TEST_CASE("The case button of a quick field is kept, also with no text") {
  FiltersState state;
  const auto out = apply(state, QuickCaseSet{QUICK_FIELD_TAG, true});
  CHECK(state.quickMatchCase[QUICK_FIELD_TAG]);
  CHECK(has<QuickCaseChanged>(out));
  CHECK_FALSE(has<FiltersSubmitted>(out));
  CHECK_FALSE(
      has<QuickCaseChanged>(apply(state, QuickCaseSet{QUICK_FIELD_TAG, true})));
}

TEST_CASE("The case button applies to the text of its field at once") {
  FiltersState state;
  apply(state, quickTag("x"));
  const bool before = !state.quick.tag.value_or(TextMatch{}).ignoreCase;
  const auto out = apply(state, QuickCaseSet{QUICK_FIELD_TAG, !before});
  CHECK(state.quick.tag.value_or(TextMatch{}).ignoreCase == before);
  CHECK(has<FiltersSubmitted>(out));
}

}  // namespace
}  // namespace iv::logcat
