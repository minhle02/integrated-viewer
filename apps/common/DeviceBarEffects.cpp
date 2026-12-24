#include "DeviceBarEffects.h"

#include <cstddef>
#include <optional>
#include <variant>

#include "ThemeSettings.h"
#include "iv/mvu/Overloaded.h"
#include "iv/ui/Theme.h"

namespace iv::apps {
namespace {

// No name: none is kept, so the next run follows the system. A name that no
// theme has is not kept.
void keepTheme(kvstorage::Store& o_settings,
               const devicebar::KeepTheme& i_keep) {
  if (!i_keep.name) {
    ThemeSettings::write(o_settings, std::nullopt);
  } else if (const auto theme = ui::Theme::find(*i_keep.name)) {
    ThemeSettings::write(o_settings, *theme);
  }
}

}  // namespace

DeviceBarEffects::DeviceBarEffects(const std::span<FeatureLink* const> i_links,
                                   ports::DeviceService* const o_devices,
                                   kvstorage::Store* const o_settings)
    : m_links(i_links), m_devices(o_devices), m_settings(o_settings) {}

void DeviceBarEffects::run(
    const devicebar::DeviceBarCmd& i_cmd,
    const mvu::Dispatch<devicebar::DeviceBarMsg>& /*i_dispatch*/) {
  std::visit(mvu::Overloaded{
                 [this](const devicebar::StopLinks& i_stop) {
                   for (size_t index = 0U; index < m_links.size(); ++index) {
                     if (i_stop.which.test(index) && m_links[index]->active()) {
                       m_links[index]->stop();
                     }
                   }
                 },
                 [this](const devicebar::RetryDevices&) {
                   if (m_devices != nullptr) {
                     m_devices->retry();
                   }
                 },
                 [this](const devicebar::KeepTheme& i_keep) {
                   if (m_settings != nullptr) {
                     keepTheme(*m_settings, i_keep);
                   }
                 },
             },
             i_cmd);
}

}  // namespace iv::apps
