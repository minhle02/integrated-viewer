#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "iv/kvstorage/Value.h"
#include "iv/logcat/app/filters/FiltersState.h"

namespace iv::logcat {

// The record form of filters and of sets, which the settings and the
// configuration file share.
class FilterRecords {
 public:
  static kvstorage::Record recordOf(const FilterItem& i_item);
  // A filter with no ID, or none for a record with a kind that is not known.
  // i_version is the version of the settings or of the file.
  static std::optional<FilterItem> itemOf(const kvstorage::Record& i_record,
                                          int64_t i_version);

  // The set itself: its name, its switch and its order.
  static kvstorage::Record headerOf(const NamedFilters& i_set);
  // The header, then a record for each filter.
  static kvstorage::Records recordsOf(const NamedFilters& i_set);
  // A set from its records, with no ID and no IDs of filters. None with no
  // header.
  static std::optional<NamedFilters> setOf(
      std::span<const kvstorage::Record> i_records, int64_t i_version);
};

}  // namespace iv::logcat
