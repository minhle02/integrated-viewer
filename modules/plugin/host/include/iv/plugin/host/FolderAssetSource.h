#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "iv/plugin/core/Asset.h"

namespace iv::plugin {

// The declared files of plugins, from their folders. An asset is done at once:
// it is the open file, which the copy reads in pieces.
//
// The real path of the file, with its links followed, must be in the plugin's
// folder: a link that leads out of it is not found.
class FolderAssetSource final : public AssetSource {
 public:
  std::shared_ptr<AssetJob> open(const std::filesystem::path& i_folder,
                                 const std::string& i_path) override;
};

}  // namespace iv::plugin
