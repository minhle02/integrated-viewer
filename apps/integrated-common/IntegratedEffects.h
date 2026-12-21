#pragma once

#include <span>

#include "WidgetLink.h"
#include "iv/integrated/app/IntegratedCmd.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"

namespace iv::apps {

// Carries out the commands of the device bar: stopping widgets goes to their
// links, and the retry to the devices.
class IntegratedEffects final
    : public mvu::EffectRunner<integrated::IntegratedCmd,
                               integrated::IntegratedMsg> {
 public:
  // The links, in the order of integrated::Widget, and the devices must outlive
  // this object.
  IntegratedEffects(std::span<WidgetLink* const> i_links,
                    ports::DeviceService& o_devices);

  void run(const integrated::IntegratedCmd& i_cmd,
           const mvu::Dispatch<integrated::IntegratedMsg>& i_dispatch) override;

 private:
  std::span<WidgetLink* const> m_links;
  ports::DeviceService& m_devices;
};

}  // namespace iv::apps
