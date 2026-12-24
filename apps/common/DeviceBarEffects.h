#pragma once

#include <span>

#include "FeatureLink.h"
#include "iv/devicebar/app/DeviceBarCmd.h"
#include "iv/devicebar/app/DeviceBarMsg.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"

namespace iv::apps {

// Carries out the commands of the device bar: stopping features goes to their
// links, the retry to the devices, and the theme to the settings.
class DeviceBarEffects final
    : public mvu::EffectRunner<devicebar::DeviceBarCmd,
                               devicebar::DeviceBarMsg> {
 public:
  // The links, in the app's order, the devices and the settings must outlive
  // this object. Without devices, a retry does nothing. Without settings, a
  // theme is not kept.
  DeviceBarEffects(std::span<FeatureLink* const> i_links,
                   ports::DeviceService* o_devices,
                   kvstorage::Store* o_settings);

  void run(const devicebar::DeviceBarCmd& i_cmd,
           const mvu::Dispatch<devicebar::DeviceBarMsg>& i_dispatch) override;

 private:
  std::span<FeatureLink* const> m_links;
  ports::DeviceService* m_devices;
  kvstorage::Store* m_settings;
};

}  // namespace iv::apps
