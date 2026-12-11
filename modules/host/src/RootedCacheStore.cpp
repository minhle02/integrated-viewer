#include "iv/host/RootedCacheStore.h"

#include <utility>

namespace iv::host {

RootedCacheStore::RootedCacheStore(ports::CacheStore& i_store,
                                   std::filesystem::path i_root)
    : m_store(i_store), m_root(std::move(i_root)) {}

std::optional<std::filesystem::path> RootedCacheStore::place(
    const std::filesystem::path& i_name) const {
  const std::filesystem::path name = i_name.lexically_normal();
  if (name.empty() || name.has_root_path() || name.filename().empty() ||
      *name.begin() == "..") {
    return std::nullopt;
  }
  return m_root / name;
}

std::unique_ptr<ports::CacheFolder> RootedCacheStore::open(
    const ports::FileRef& i_file, const std::string_view i_identity) {
  const auto source = place(i_file.path);
  return source ? m_store.open({i_file.volume, *source}, i_identity) : nullptr;
}

void RootedCacheStore::removeOthers(const ports::FileRef& i_file,
                                    const std::string_view i_identity) {
  if (const auto source = place(i_file.path)) {
    m_store.removeOthers({i_file.volume, *source}, i_identity);
  }
}

}  // namespace iv::host
