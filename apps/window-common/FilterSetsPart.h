#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"

namespace iv::apps {

// The filter sets as a part of the configuration. It reads and changes the
// state of the logcat app, which keeps the sets between runs.
class FilterSetsPart {
 public:
  static constexpr std::string_view ID = "filter-sets";

  // i_read gives the state now. i_send takes the sets to add or to put.
  static config::ListPart make(
      const std::function<const logcat::AppState&()>& i_read,
      const std::function<void(logcat::AppMsg)>& i_send);

  // The place of the set among the items, or none.
  static std::optional<size_t> indexOf(const logcat::FiltersState& i_state,
                                       logcat::SetId i_set);
};

}  // namespace iv::apps
