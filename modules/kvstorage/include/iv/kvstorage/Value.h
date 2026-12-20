#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace iv::kvstorage {

// What a list holds: no list in a list, and no section in a list.
using Scalar = std::variant<bool, int64_t, double, std::string>;
using List = std::vector<Scalar>;

// The value of one setting. A TOML integer is an int64_t.
using Value = std::variant<bool, int64_t, double, std::string, List>;

}  // namespace iv::kvstorage
