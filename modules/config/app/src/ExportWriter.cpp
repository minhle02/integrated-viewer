#include "iv/config/app/ExportWriter.h"

#include <optional>
#include <utility>

#include "iv/config/app/PendingImport.h"
#include "iv/kvstorage/DocumentCodec.h"

namespace iv::config {

Snapshot ExportWriter::take(const ConfigCatalog& i_catalog,
                            const kvstorage::Store* const i_store) {
  Snapshot snapshot;
  for (const ListPart& part : i_catalog.lists) {
    snapshot.lists.push_back({.id = part.id,
                              .title = part.title,
                              .note = part.note,
                              .rowsKey = part.rowsKey,
                              .version = part.version,
                              .items = part.items()});
  }
  if (i_store == nullptr) {
    return snapshot;
  }
  for (const SettingsPart& part : i_catalog.settings) {
    SettingsSnapshot settings{
        .title = part.title, .note = part.note, .tables = {}};
    for (const SectionKeys& section : part.sections()) {
      kvstorage::SettingsTable table{.section = section.section, .values = {}};
      for (const std::string& key : section.keys) {
        if (std::optional<kvstorage::Value> value =
                PendingImport::effective(*i_store, {section.section, key})) {
          table.values.set(key, std::move(*value));
        }
      }
      if (table.values.entries().empty()) {
        continue;
      }
      table.values.setVersion(part.version);
      settings.tables.push_back(std::move(table));
    }
    snapshot.settings.push_back(std::move(settings));
  }
  return snapshot;
}

std::string ExportWriter::write(const Snapshot& i_snapshot) {
  kvstorage::Document document;
  document.format = kvstorage::DocumentCodec::FORMAT;
  for (const ListSnapshot& list : i_snapshot.lists) {
    document.lists.push_back(
        {.id = list.id, .version = list.version, .items = list.items});
  }
  for (const SettingsSnapshot& part : i_snapshot.settings) {
    document.settings.insert(document.settings.end(), part.tables.begin(),
                             part.tables.end());
  }
  return kvstorage::DocumentCodec::print(document);
}

}  // namespace iv::config
