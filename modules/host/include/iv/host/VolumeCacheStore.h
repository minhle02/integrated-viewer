#pragma once

#include <memory>
#include <string_view>

#include "iv/ports/CacheStore.h"

namespace iv::host {

// The stores that the volumes use: none for a volume that has no cache.
struct VolumeCaches {
  ports::CacheStore* files = nullptr;     // FILES: beside each file
  ports::CacheStore* host = nullptr;      // HOST: by the host's names
  ports::CacheStore* captures = nullptr;  // CAPTURES: beside each file
};

// A cache store that gives each volume its own store, as the files of a volume
// are kept in their own way. A volume with none gets no cache: its files are
// read as text.
class VolumeCacheStore final : public ports::CacheStore {
 public:
  // The stores must outlive this object.
  explicit VolumeCacheStore(VolumeCaches i_caches);

  std::unique_ptr<ports::CacheFolder> open(
      const ports::FileRef& i_source, std::string_view i_identity) override;
  void removeOthers(const ports::FileRef& i_source,
                    std::string_view i_identity) override;

 private:
  ports::CacheStore* storeOf(ports::VolumeId i_volume) const;

  VolumeCaches m_caches;
};

}  // namespace iv::host
