#pragma once

#include "iv/config/app/ConfigCatalog.h"
#include "iv/config/app/ConfigCmd.h"
#include "iv/config/app/ConfigHost.h"
#include "iv/config/app/ConfigMsg.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"

namespace iv::config {

// Carries out the commands of the export and import windows.
class ConfigEffects final : public mvu::EffectRunner<ConfigCmd, ConfigMsg> {
 public:
  // All must outlive this object. With a null store, no setting waits.
  ConfigEffects(const ConfigCatalog& i_catalog, ConfigHost& o_host,
                kvstorage::Store* o_store)
      : m_catalog(&i_catalog), m_host(&o_host), m_store(o_store) {}

  void run(const ConfigCmd& i_cmd,
           const mvu::Dispatch<ConfigMsg>& i_dispatch) override;

 private:
  const ConfigCatalog* m_catalog;
  ConfigHost* m_host;
  kvstorage::Store* m_store;
};

}  // namespace iv::config
