#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"

namespace iv::plugin {

// The ADB source that the user picked, and where it is kept: the key source of
// the section connection. It is the only part of the app that knows the names
// of its section and key.
class ConnectionSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "connection";
  // The ADB server of this machine. Any other value is "plugin/id".
  static constexpr std::string_view LOCAL = "local";

  // The kept source. With no store, no section, or no key: LOCAL.
  static std::string readSource(const kvstorage::Store* i_store);

  // Keeps the source. LOCAL removes the key.
  static void writeSource(kvstorage::Store& o_store, std::string_view i_source);
};

}  // namespace iv::plugin
