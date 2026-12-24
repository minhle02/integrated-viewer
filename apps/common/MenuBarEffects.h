#pragma once

#include <span>

#include "FeatureLink.h"
#include "iv/kvstorage/Store.h"
#include "iv/menubar/app/MenuBarCmd.h"
#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"

namespace iv::apps {

// Carries out the commands of the menu bar: stopping features goes to their
// links, the retry to the devices, and the theme to the settings.
class MenuBarEffects final
    : public mvu::EffectRunner<menubar::MenuBarCmd, menubar::MenuBarMsg> {
 public:
  // The links, in the app's order, the devices and the settings must outlive
  // this object. Without devices, a retry does nothing. Without settings, a
  // theme is not kept.
  MenuBarEffects(std::span<FeatureLink* const> i_links,
                 ports::DeviceService* o_devices, kvstorage::Store* o_settings);

  void run(const menubar::MenuBarCmd& i_cmd,
           const mvu::Dispatch<menubar::MenuBarMsg>& i_dispatch) override;

 private:
  std::span<FeatureLink* const> m_links;
  ports::DeviceService* m_devices;
  kvstorage::Store* m_settings;
};

}  // namespace iv::apps
