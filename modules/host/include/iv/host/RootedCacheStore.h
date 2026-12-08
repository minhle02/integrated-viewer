#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

#include "iv/ports/CacheStore.h"

namespace iv::host {

// The caches of a host's files, under a folder of its own: those of the name
// "T123/first.log" are where the store would keep those of
// <root>/T123/first.log. They are found by name alone, before the file is on
// disk, so a file whose cache is sealed is never needed. A name that does not
// stay inside the folder, such as one that starts with "..", gets no cache.
class RootedCacheStore final : public ports::CacheStore {
 public:
  // i_store must outlive this object.
  RootedCacheStore(ports::CacheStore& i_store, std::filesystem::path i_root);

  std::unique_ptr<ports::CacheFolder> open(
      const std::filesystem::path& i_name,
      std::string_view i_identity) override;
  void removeOthers(const std::filesystem::path& i_name,
                    std::string_view i_identity) override;

 private:
  // Where the file of the name would be, under the root, if it stays there.
  std::optional<std::filesystem::path> place(
      const std::filesystem::path& i_name) const;

  ports::CacheStore& m_store;
  std::filesystem::path m_root;
};

}  // namespace iv::host
