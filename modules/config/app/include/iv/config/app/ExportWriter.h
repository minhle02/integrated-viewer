#pragma once

#include <string>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/config/app/Snapshot.h"
#include "iv/kvstorage/Store.h"

namespace iv::config {

// Makes a configuration file.
class ExportWriter {
 public:
  // All parts and items now. A setting that waits for a restart has its new
  // value. With no store, the lists only.
  static Snapshot take(const ConfigCatalog& i_catalog,
                       const kvstorage::Store* i_store);

  // The text of the file. A list with no item is an empty list.
  static std::string write(const Snapshot& i_snapshot);
};

}  // namespace iv::config
