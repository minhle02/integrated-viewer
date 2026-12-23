#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "iv/plugin/core/Asset.h"
#include "iv/plugin/host/FolderAssetSource.h"

namespace iv::scrcpy {

// The declared files of the plugins on the web. A plugin that a site offers
// has its files fetched from the site, on first use (BrowserAsset). A plugin
// of the app's own files has them in the page's data, as a folder.
class FetchAssetSource final : public plugin::AssetSource {
 public:
  std::shared_ptr<plugin::AssetJob> open(const std::filesystem::path& i_folder,
                                         const std::string& i_path) override;

 private:
  plugin::FolderAssetSource m_folders;
};

}  // namespace iv::scrcpy
