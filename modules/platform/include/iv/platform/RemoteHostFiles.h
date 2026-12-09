#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "iv/base/Error.h"

namespace iv::platform {

// One thing in a folder of the host of a remote engine.
struct RemoteEntry {
  std::filesystem::path name;  // the whole name, as the engine opens it
  bool folder = false;
  uint64_t size = 0U;  // of a file, in bytes, or 0 if the host does not say
};

// What the page's window.ivRemote offers of the host's files, besides choosing
// them. Web only. Each call is made on the main thread, and answers on it,
// later.
class RemoteHostFiles {
 public:
  using Listed = std::function<void(
      std::expected<std::vector<RemoteEntry>, base::Error>)>;
  using Saved = std::function<void(std::expected<void, base::Error>)>;

  // Whether the page offers a listing: window.ivRemote.list and rootFolder.
  // Any thread may call it.
  static bool offersList();
  // Whether it offers window.ivRemote.save.
  static bool offersSave();
  // The root folder of the listing, such as "android-logs", or empty if none.
  static std::string rootFolder();

  // What is in a folder of the host. i_done gets an error if the page offers no
  // listing, or the host refuses.
  void list(const std::filesystem::path& i_folder, Listed i_done);

  // Starts a download, by the host, of these files joined in the order given as
  // one file named i_fileName. i_done is called once the download has started,
  // not when it is over.
  void save(const std::vector<std::filesystem::path>& i_names,
            const std::string& i_fileName, Saved i_done);
};

}  // namespace iv::platform
