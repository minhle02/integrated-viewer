#pragma once

#include <cstdint>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/Cmd.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/filters/QuickField.h"
#include "iv/logcat/app/search/SearchState.h"

namespace iv::logcat {

// What the app keeps of itself between runs, and where. It is the only part of
// the app that knows the names of the sections and keys, and the shape of a
// filter record.
class AppSettings {
 public:
  static constexpr int64_t FILTERS_VERSION = 2;
  static constexpr int64_t RECENT_VERSION = 1;
  static constexpr int64_t TOGGLES_VERSION = 1;
  static constexpr int64_t VIEW_VERSION = 1;

  // The first state of the app. With no store, the default state. The filters
  // get new IDs from 1.
  static AppState read(const kvstorage::Store* i_store);

  // The settings for what changed. Each command is a PutSetting, or the
  // version of the section.
  static std::vector<Cmd> filterList(const FiltersState& i_state);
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
