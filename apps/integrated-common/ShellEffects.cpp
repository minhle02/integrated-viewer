#include "ShellEffects.h"

#include <cstddef>
#include <variant>

#include "LayoutSettings.h"
#include "iv/mvu/Overloaded.h"

namespace iv::apps {

ShellEffects::ShellEffects(const std::span<FeatureLink* const> i_links,
                           kvstorage::Store* const o_settings)
    : m_links(i_links), m_settings(o_settings) {}

void ShellEffects::run(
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
                 [this](const integrated::KeepLayout& i_keep) {
                   if (m_settings != nullptr) {
                     LayoutSettings::write(*m_settings, i_keep.layout);
                   }
                 },
                 [this](const integrated::KeepAlign& i_keep) {
                   if (m_settings != nullptr) {
                     LayoutSettings::writeAlign(*m_settings, i_keep.mirror,
                                                i_keep.align);
                   }
                 },
             },
             i_cmd);
}

}  // namespace iv::apps
