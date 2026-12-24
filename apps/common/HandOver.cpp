#include "HandOver.h"

#include <cstddef>

namespace iv::apps {

void HandOver::run(const devicebar::DeviceBarState& i_state,
                   const std::span<FeatureLink* const> i_links,
                   const mvu::Dispatch<devicebar::DeviceBarMsg>& i_bar) {
  devicebar::LinkSet active;
  for (size_t index = 0U; index < i_links.size(); ++index) {
    FeatureLink& link = *i_links[index];
    active.set(index, link.active());
    if (i_state.chosen && !link.active() && link.hasReady(*i_state.chosen) &&
        link.chosen() != i_state.chosen) {
      link.choose(*i_state.chosen);
    }
  }
  if (active != i_state.active) {
    i_bar.send(devicebar::LinksChanged{active});
  }
}

}  // namespace iv::apps
