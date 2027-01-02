#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"

namespace iv::plugin {

// The ADB source and the mirror source that the user picked, and where they are
// kept: the keys source and mirror of the section connection. It is the only
// part of the app that knows the names of its section and key.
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

  // The kept mirror source. Nothing if the user picked none: the default of
  // the window then counts.
  static std::optional<std::string> readMirror(const kvstorage::Store* i_store);

  // Keeps the mirror source, also if it is the default: a site can change its
  // default later. An empty i_mirror removes the key.
  static void writeMirror(kvstorage::Store& o_store,
                          const std::optional<std::string>& i_mirror);
};

}  // namespace iv::plugin
