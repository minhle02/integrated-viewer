#include "iv/config/app/CatalogLookup.h"

#include <algorithm>
#include <variant>

namespace iv::config {

const ListPart* CatalogLookup::list(const ConfigCatalog& i_catalog,
                                    const std::string_view i_id) {
  const auto found = std::ranges::find(i_catalog.lists, i_id, &ListPart::id);
  return found == i_catalog.lists.end() ? nullptr : &*found;
}

const SettingsPart* CatalogLookup::settings(
    const ConfigCatalog& i_catalog, const kvstorage::SettingKey& i_key) {
  const auto found = std::ranges::find_if(
      i_catalog.settings,
      [&i_key](const SettingsPart& i_part) { return i_part.allows(i_key); });
  return found == i_catalog.settings.end() ? nullptr : &*found;
}

std::string CatalogLookup::nameOf(const kvstorage::Item& i_item) {
  const kvstorage::Scalar* const scalar = i_item.fields.find("name");
  const auto* const name =
      scalar == nullptr ? nullptr : std::get_if<std::string>(scalar);
  return name == nullptr ? std::string() : *name;
}

}  // namespace iv::config
