#include "iv/config/app/ImportVerdicts.h"

#include <algorithm>
#include <cstddef>
#include <string>

#include "iv/base/UniqueName.h"
#include "iv/config/app/CatalogLookup.h"

namespace iv::config {

std::vector<NameVerdict> ImportVerdicts::of(const StagedList& i_list) {
  std::vector<NameVerdict> verdicts;
  std::vector<std::string> taken = i_list.taken;
  size_t room = i_list.room;
  for (const StagedItem& item : i_list.items) {
    if (!item.take) {
      verdicts.push_back(NAME_VERDICT_OK);
      continue;
    }
    const std::string name =
        base::UniqueName::tidy(CatalogLookup::nameOf(item.item));
    const bool inUse =
        std::ranges::any_of(taken, [&name](const std::string& i_other) {
          return base::UniqueName::same(name, i_other);
        });
    if (name.empty()) {
      verdicts.push_back(NAME_VERDICT_EMPTY);
    } else if (inUse) {
      verdicts.push_back(NAME_VERDICT_IN_USE);
    } else if (item.item.rows.size() > room) {
      verdicts.push_back(NAME_VERDICT_NO_ROOM);
    } else {
      verdicts.push_back(NAME_VERDICT_OK);
      taken.push_back(name);
      if (room != NO_LIMIT) {
        room -= item.item.rows.size();
      }
    }
  }
  return verdicts;
}

bool ImportVerdicts::addsSomething(const StagedContent& i_content) {
  if (std::ranges::any_of(i_content.settings, &StagedSettings::take)) {
    return true;
  }
  return std::ranges::any_of(i_content.lists, [](const StagedList& i_list) {
    const std::vector<NameVerdict> verdicts = of(i_list);
    for (size_t at = 0U; at < verdicts.size(); ++at) {
      if (i_list.items[at].take && verdicts[at] == NAME_VERDICT_OK) {
        return true;
      }
    }
    return false;
  });
}

}  // namespace iv::config
