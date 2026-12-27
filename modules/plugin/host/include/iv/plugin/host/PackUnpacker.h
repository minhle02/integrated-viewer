#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>

#include "iv/base/Error.h"

namespace iv::plugin {

// What a pack may hold.
struct PackLimits {
  // The bytes of all its files, unpacked.
  uint64_t mostBytes = uint64_t{256} << 20U;
  size_t mostFiles = 4096U;
};

// Unpacks a pack of a plugin (a zip file whose name ends in .ivplugin) into a
// folder of its own, which the host then loads as any plugin folder. The
// manifest must be at the top of the pack. A path with "..", a full path, a
// link or an encrypted file refuses the whole pack.
class PackUnpacker {
 public:
  // The end of the name of a pack.
  static constexpr const char* EXTENSION = ".ivplugin";

  // The folder of the pack in i_cache. If the folder has the stamp of the
  // pack (its size and time), it is given as it is; else the pack is
  // unpacked there again. Gives why it could not.
  static std::expected<std::filesystem::path, base::Error> unpack(
      const std::filesystem::path& i_pack, const std::filesystem::path& i_cache,
      const PackLimits& i_limits = {});
};

}  // namespace iv::plugin
