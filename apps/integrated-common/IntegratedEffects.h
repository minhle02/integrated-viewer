#pragma once

#include <span>

#include "WidgetLink.h"
#include "iv/integrated/app/IntegratedCmd.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"

namespace iv::apps {

// Carries out the commands of the device bar: stopping widgets goes to their
// links, the retry to the devices, and the theme to the settings.
class IntegratedEffects final
    : public mvu::EffectRunner<integrated::IntegratedCmd,
                               integrated::IntegratedMsg> {
 public:
  // The links, in the order of integrated::Widget, the devices and the
  // settings must outlive this object. Without settings, a theme is not kept.
  IntegratedEffects(std::span<WidgetLink* const> i_links,
                    ports::DeviceService& o_devices,
                    kvstorage::Store* o_settings);

  void run(const integrated::IntegratedCmd& i_cmd,
           const mvu::Dispatch<integrated::IntegratedMsg>& i_dispatch) override;

 private:
  std::span<WidgetLink* const> m_links;
  ports::DeviceService& m_devices;
  kvstorage::Store* m_settings;
};

}  // namespace iv::apps
