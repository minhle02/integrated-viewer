#include "LayoutSettings.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "iv/base/Log.h"
#include "iv/kvstorage/SettingKey.h"

namespace iv::apps {
namespace {

constexpr std::string_view LAYOUT_KEY = "layout";
constexpr std::array<std::string_view, integrated::MIRROR_MAX> ALIGN_KEYS = {
    "first-mirror-align", "second-mirror-align"};

kvstorage::SettingKey keyOf(const std::string_view i_key) {
  return {std::string(LayoutSettings::SECTION), std::string(i_key)};
}

kvstorage::SettingKey layoutKey() { return keyOf(LAYOUT_KEY); }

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

integrated::MirrorAligns LayoutSettings::readAligns(
    const kvstorage::Store* const i_store) {
  integrated::MirrorAligns aligns = {integrated::PICTURE_ALIGN_CENTER,
                                     integrated::PICTURE_ALIGN_CENTER};
  if (i_store == nullptr) {
    return aligns;
  }
  for (size_t mirror = 0U; mirror < aligns.size(); ++mirror) {
    const std::string key =
        i_store->getOr(keyOf(ALIGN_KEYS.at(mirror)), std::string());
    for (size_t index = 0U; index < integrated::ALIGNS.size(); ++index) {
      if (integrated::ALIGNS.at(index).key == key) {
        aligns.at(mirror) = static_cast<integrated::PictureAlign>(index);
      }
    }
  }
  return aligns;
}

void LayoutSettings::writeAlign(kvstorage::Store& o_store,
                                const integrated::Mirror i_mirror,
                                const integrated::PictureAlign i_align) {
  if (i_mirror >= integrated::MIRROR_MAX ||
      i_align >= integrated::PICTURE_ALIGN_MAX) {
    return;
  }
  o_store.setVersion(SECTION, VERSION);
  const auto stored =
      o_store.set(keyOf(ALIGN_KEYS.at(i_mirror)),
                  std::string(integrated::ALIGNS.at(i_align).key));
  if (!stored) {
    IV_LOG_WARNING("the alignment of the mirror is not kept: {}",
                   stored.error().message);
  }
}

config::SettingsPart LayoutSettings::part() {
  return {.title = "Layout",
          .note = "Layout, mirror alignment",
          .version = VERSION,
          .sections =
              [] {
                config::SectionKeys section{std::string(SECTION),
                                            {std::string(LAYOUT_KEY)}};
                for (const std::string_view key : ALIGN_KEYS) {
                  section.keys.emplace_back(key);
                }
                return std::vector<config::SectionKeys>{section};
              },
          .allows =
              [](const kvstorage::SettingKey& i_key) {
                return i_key.section == SECTION &&
                       (i_key.key == LAYOUT_KEY ||
                        std::ranges::contains(ALIGN_KEYS,
                                              std::string_view(i_key.key)));
              }};
}

}  // namespace iv::apps
