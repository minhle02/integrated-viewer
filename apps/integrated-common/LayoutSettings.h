#pragma once

#include <cstdint>
#include <string_view>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/kvstorage/Store.h"

namespace iv::apps {

// The layout of the Integrated page and the alignment of each mirror, between
// runs, and where they are kept: the section integrated.layout. It is the only
// part of the apps that knows the names of its keys.
class LayoutSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "integrated.layout";
  // The layout that the store has. The first layout with no store, no key, or
  // a key that no layout has.
  static integrated::Layout read(const kvstorage::Store* i_store);
  // Keeps the layout by its key. Logs a warning if the store cannot keep it.
  static void write(kvstorage::Store& o_store, integrated::Layout i_layout);

  // The alignment of each mirror that the store has. Center with no store, no
  // key, or a value that no alignment has.
  static integrated::MirrorAligns readAligns(const kvstorage::Store* i_store);
  // Keeps the alignment of the mirror by its key. Logs a warning if the store
  // cannot keep it.
  static void writeAlign(kvstorage::Store& o_store, integrated::Mirror i_mirror,
                         integrated::PictureAlign i_align);

  // The layout and the alignments as a part of the configuration.
  static config::SettingsPart part();
};

}  // namespace iv::apps
