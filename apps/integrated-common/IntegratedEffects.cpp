#include "IntegratedEffects.h"

#include <cstddef>
#include <variant>

#include "iv/mvu/Overloaded.h"

namespace iv::apps {

IntegratedEffects::IntegratedEffects(const std::span<WidgetLink* const> i_links,
                                     ports::DeviceService& o_devices)
    : m_links(i_links), m_devices(o_devices) {}

void IntegratedEffects::run(
    const integrated::IntegratedCmd& i_cmd,
    const mvu::Dispatch<integrated::IntegratedMsg>& /*i_dispatch*/) {
  std::visit(mvu::Overloaded{
                 [this](const integrated::StopWidgets& i_stop) {
                   for (size_t index = 0U; index < m_links.size(); ++index) {
                     if (i_stop.which.test(index) && m_links[index]->active()) {
                       m_links[index]->stop();
                     }
                   }
                 },
                 [this](const integrated::RetryDevices&) { m_devices.retry(); },
             },
             i_cmd);
}

}  // namespace iv::apps
