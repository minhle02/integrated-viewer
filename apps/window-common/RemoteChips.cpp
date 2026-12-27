#include "RemoteChips.h"

#include <array>

#include "iv/plugin/core/DeviceChannels.h"

namespace iv::apps {

menubar::RemoteChip RemoteChips::of(const plugin::PluginHost& i_host) {
  constexpr std::array<menubar::RemoteChip, plugin::ADB_LINK_MAX> CHIPS{
      menubar::REMOTE_CHIP_NONE, menubar::REMOTE_CHIP_LOADING,
      menubar::REMOTE_CHIP_ON, menubar::REMOTE_CHIP_FAILED};
  return CHIPS.at(i_host.adbLink());
}

}  // namespace iv::apps
