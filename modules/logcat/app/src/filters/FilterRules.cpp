#include "iv/logcat/app/filters/FilterRules.h"

#include <utility>

#include "iv/ui/UserColor.h"

namespace iv::logcat {

FilterItem FilterRules::normalized(FilterItem i_item) {
  if (i_item.filter.kind == FILTER_KIND_COLOR && !i_item.color) {
    i_item.color = ui::UserColor{ui::USER_HUE_CYAN, ui::USER_SHADE_TRUE};
  }
  if (i_item.filter.kind == FILTER_KIND_NEGATIVE) {
    i_item.color.reset();
    i_item.style = ui::USER_COLOR_STYLE_TEXT;
  }
  return i_item;
}

bool FilterRules::isBlank(const FilterItem& i_item) {
  const Predicate& when = i_item.filter.when;
  return i_item.filter.enabled && when.levels == 0U && !when.pid && !when.tid &&
         !when.tag && !when.message;
}

}  // namespace iv::logcat
