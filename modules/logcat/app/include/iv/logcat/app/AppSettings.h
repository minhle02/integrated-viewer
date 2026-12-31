#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/Cmd.h"
#include "iv/logcat/app/filters/FiltersOut.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/filters/QuickField.h"
#include "iv/logcat/app/search/SearchState.h"

namespace iv::logcat {

// What the app keeps of itself between runs, and where. It is the only part of
// the app that knows the names of the sections and keys, and the shape of a
// filter record.
class AppSettings {
 public:
  static constexpr int64_t FILTERS_VERSION = 3;
  static constexpr int64_t RECENT_VERSION = 1;
  static constexpr int64_t TOGGLES_VERSION = 1;
  static constexpr int64_t VIEW_VERSION = 1;
  // The choices of the log view, which a configuration file can hold.
  static constexpr std::string_view VIEW_SECTION = "logcat.view";
  static std::span<const std::string_view> viewKeys();

  // The first state of the app. With no store, the default state. The filters
  // get new IDs from 1. i_seed is where the search for the ID of a new filter
  // set starts: main gives a random one.
  static AppState read(const kvstorage::Store* i_store, SetId i_seed = 2U);

  // The settings for what changed. Each command is a PutSetting, or the
  // version of the section.
  // A key for each changed set, and the removal of the keys of the others.
  static std::vector<Cmd> filterSets(const FiltersState& i_state,
                                     const SetsChanged& i_changed);
  static std::vector<Cmd> closedSets(const FiltersState& i_state);
  static std::vector<Cmd> quickRecent(const FiltersState& i_state,
                                      QuickField i_field);
  static std::vector<Cmd> searchRecent(const SearchState& i_state);
  // Whether each quick field matches case.
  static std::vector<Cmd> quickCase(const FiltersState& i_state);
  // The case button and the regex button of the search.
  static std::vector<Cmd> searchOptions(const SearchState& i_state);
  // The most lines of a message in a view.
  static std::vector<Cmd> maxLines(const AppState& i_state,
                                   const LogViewKind i_view);
  static std::vector<Cmd> tableBorders(const AppState& i_state);
  // Whether the recent values are on.
  static std::vector<Cmd> recentShown(const AppState& i_state);
};

}  // namespace iv::logcat
