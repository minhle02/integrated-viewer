#pragma once

#include <cstdint>
#include <string_view>

#include "iv/integrated/app/IntegratedState.h"
#include "iv/kvstorage/Store.h"

namespace iv::apps {

// The layout of the Integrated page, between runs, and where it is kept: the
// section integrated.layout. It is the only part of the apps that knows the
// name of its key.
class LayoutSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "integrated.layout";
  // The layout that the store has. The first layout with no store, no key, or
  // a key that no layout has.
  static integrated::Layout read(const kvstorage::Store* i_store);
  // Keeps the layout by its key. Logs a warning if the store cannot keep it.
  static void write(kvstorage::Store& o_store, integrated::Layout i_layout);
};

}  // namespace iv::apps
