#pragma once

#include <vector>

#include "iv/options/OptionSpec.h"

namespace iv::plugin {

// What the entry point of a plugin registered.
struct Registry {
  // In the order of the calls: the settings page shows them so.
  std::vector<options::OptionSpec> options;
};

}  // namespace iv::plugin
