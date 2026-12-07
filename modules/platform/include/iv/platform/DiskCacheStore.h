#pragma once

#include <filesystem>
#include <memory>
#include <string_view>

#include "iv/ports/CacheStore.h"

namespace iv::platform {

// Caches on disk, beside their source: <folder>/.iv_cache/<name>/<identity>/,
// with the files journal, blocks.pack and writer.lock. The lock is flock on
// macOS and Linux, and a file opened with no sharing on Windows.
class DiskCacheStore final : public ports::CacheStore {
 public:
  std::unique_ptr<ports::CacheFolder> open(
      const std::filesystem::path& i_source,
      std::string_view i_identity) override;
  void removeOthers(const std::filesystem::path& i_source,
                    std::string_view i_identity) override;

  // The folder that holds the source's caches, one per identity.
  static std::filesystem::path cachesOf(const std::filesystem::path& i_source) {
    return i_source.parent_path() / ".iv_cache" / i_source.filename();
  }
};

}  // namespace iv::platform
