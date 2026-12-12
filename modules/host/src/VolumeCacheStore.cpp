#include "iv/host/VolumeCacheStore.h"

namespace iv::host {

VolumeCacheStore::VolumeCacheStore(const VolumeCaches i_caches)
    : m_caches(i_caches) {}

ports::CacheStore* VolumeCacheStore::storeOf(
    const ports::VolumeId i_volume) const {
  switch (i_volume) {
    case ports::VOLUME_ID_FILES:
      return m_caches.files;
    case ports::VOLUME_ID_HOST:
      return m_caches.host;
    case ports::VOLUME_ID_CAPTURES:
      return m_caches.captures;
    default:
      return nullptr;
  }
}

std::unique_ptr<ports::CacheFolder> VolumeCacheStore::open(
    const ports::FileRef& i_source, const std::string_view i_identity) {
  ports::CacheStore* const store = storeOf(i_source.volume);
  return store != nullptr ? store->open(i_source, i_identity) : nullptr;
}

void VolumeCacheStore::removeOthers(const ports::FileRef& i_source,
                                    const std::string_view i_identity) {
  if (ports::CacheStore* const store = storeOf(i_source.volume)) {
    store->removeOthers(i_source, i_identity);
  }
}

}  // namespace iv::host
