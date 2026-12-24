#include "LayoutSettings.h"

#include <cstddef>
#include <string>

#include "iv/base/Log.h"
#include "iv/kvstorage/SettingKey.h"

namespace iv::apps {
namespace {

constexpr std::string_view LAYOUT_KEY = "layout";

kvstorage::SettingKey layoutKey() {
  return {std::string(LayoutSettings::SECTION), std::string(LAYOUT_KEY)};
}

}  // namespace

integrated::Layout LayoutSettings::read(const kvstorage::Store* const i_store) {
  if (i_store == nullptr) {
    return integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT;
  }
  const std::string key = i_store->getOr(layoutKey(), std::string());
  for (size_t index = 0U; index < integrated::LAYOUTS.size(); ++index) {
    if (integrated::LAYOUTS.at(index).key == key) {
      return static_cast<integrated::Layout>(index);
    }
  }
  return integrated::LAYOUT_MIRROR_TERMINAL_LOGCAT;
}

void LayoutSettings::write(kvstorage::Store& o_store,
                           const integrated::Layout i_layout) {
  if (i_layout >= integrated::LAYOUT_MAX) {
    return;
  }
  o_store.setVersion(SECTION, VERSION);
  const auto stored = o_store.set(
      layoutKey(), std::string(integrated::LAYOUTS.at(i_layout).key));
  if (!stored) {
    IV_LOG_WARNING("the layout is not kept: {}", stored.error().message);
  }
}

}  // namespace iv::apps
