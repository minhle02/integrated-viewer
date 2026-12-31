#pragma once

#include <cstdint>
#include <vector>

#include "iv/config/app/Staging.h"

namespace iv::config {

// Why an item of an import is refused, or that it is not.
enum NameVerdict : uint8_t {
  NAME_VERDICT_OK = 0,
  NAME_VERDICT_EMPTY,
  NAME_VERDICT_IN_USE,
  NAME_VERDICT_NO_ROOM,
  NAME_VERDICT_MAX,
};

// What Apply takes of an import.
class ImportVerdicts {
 public:
  // One verdict for each item. An item that the user left out is OK and takes
  // no name and no room.
  static std::vector<NameVerdict> of(const StagedList& i_list);
  // Whether Apply would add something.
  static bool addsSomething(const StagedContent& i_content);
};

}  // namespace iv::config
