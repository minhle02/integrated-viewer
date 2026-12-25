#include "iv/plugin/host/PanelSettings.h"

#include <algorithm>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Log.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Value.h"

namespace iv::plugin {
namespace {

constexpr std::string_view MODE_KEY = "mode";
constexpr std::string_view CHOSEN_KEY = "chosen";
constexpr std::string_view HIDDEN_KEY = "hidden";
constexpr std::string_view OPEN_KEY = "open";
constexpr std::string_view GRID_TEXT = "grid";
constexpr std::string_view SINGLE_TEXT = "single";

kvstorage::SettingKey keyOf(const std::string_view i_section,
                            const std::string_view i_key) {
  return {std::string(i_section), std::string(i_key)};
}

// The ids of a list, sorted and each once. Items that are not text are
// skipped.
std::vector<std::string> idsOf(const kvstorage::List& i_list) {
  std::vector<std::string> ids;
  for (const kvstorage::Scalar& item : i_list) {
    if (const auto* const text = std::get_if<std::string>(&item)) {
      ids.push_back(*text);
    }
  }
  std::ranges::sort(ids);
  const auto [first, last] = std::ranges::unique(ids);
  ids.erase(first, last);
  return ids;
}

}  // namespace

PanelChoice PanelSettings::read(const kvstorage::Store* const i_store,
                                const std::string_view i_section) {
  PanelChoice choice;
  if (i_store == nullptr) {
    return choice;
  }
  if (i_store->getOr(keyOf(i_section, MODE_KEY), std::string(GRID_TEXT)) ==
      SINGLE_TEXT) {
    choice.mode = PANEL_MODE_SINGLE;
  }
  choice.chosen = i_store->getOr(keyOf(i_section, CHOSEN_KEY), std::string());
  choice.hidden =
      idsOf(i_store->getOr(keyOf(i_section, HIDDEN_KEY), kvstorage::List()));
  return choice;
}

void PanelSettings::write(kvstorage::Store& o_store,
                          const PanelChoice& i_choice,
                          const std::string_view i_section) {
  o_store.setVersion(i_section, VERSION);
  const std::string_view mode =
      i_choice.mode == PANEL_MODE_SINGLE ? SINGLE_TEXT : GRID_TEXT;
  auto stored = o_store.set(keyOf(i_section, MODE_KEY), std::string(mode));
  if (stored && i_choice.chosen.empty()) {
    o_store.remove(keyOf(i_section, CHOSEN_KEY));
  } else if (stored) {
    stored = o_store.set(keyOf(i_section, CHOSEN_KEY), i_choice.chosen);
  }
  if (stored && i_choice.hidden.empty()) {
    o_store.remove(keyOf(i_section, HIDDEN_KEY));
  } else if (stored) {
    kvstorage::List ids(i_choice.hidden.begin(), i_choice.hidden.end());
    stored = o_store.set(keyOf(i_section, HIDDEN_KEY), std::move(ids));
  }
  if (!stored) {
    IV_LOG_WARNING("the choice of the plugin panel is not kept: {}",
                   stored.error().message);
  }
}

bool PanelSettings::readOpen(const kvstorage::Store* const i_store,
                             const std::string_view i_section) {
  return i_store != nullptr &&
         i_store->getOr(keyOf(i_section, OPEN_KEY), false);
}

void PanelSettings::writeOpen(kvstorage::Store& o_store, const bool i_open,
                              const std::string_view i_section) {
  o_store.setVersion(i_section, VERSION);
  const auto stored = o_store.set(keyOf(i_section, OPEN_KEY), i_open);
  if (!stored) {
    IV_LOG_WARNING("whether the plugin panel is open is not kept: {}",
                   stored.error().message);
  }
}

}  // namespace iv::plugin
