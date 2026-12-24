#pragma once

#include <variant>

#include "iv/integrated/app/IntegratedState.h"

namespace iv::integrated {

// From the rail, its keys, or a widget that asks for a page.
struct PagePicked {
  Page page = PAGE_INTEGRATED;
};

using IntegratedMsg = std::variant<PagePicked>;

}  // namespace iv::integrated
