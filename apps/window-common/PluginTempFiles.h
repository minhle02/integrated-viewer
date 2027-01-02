#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "WindowTask.h"
#include "iv/plugin/core/TempFiles.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileRef.h"
#include "iv/ports/FolderStore.h"

namespace iv::apps {

// The temporary files of the plugins of a window. Each is at
// <root>/<plugin>/<number>/<name>: the number is the time when it was made, and
// makes the folder its own. It gives itself to the host, and takes itself away
// when it ends. On the UI thread; the files are worked on by the pool.
class PluginTempFiles final : public plugin::TempFiles {
 public:
  // The name of the file that was saved, or the reason why it was not.
  using Saved = std::function<void(std::expected<std::string, std::string>)>;
  // Saves the files, joined, where the user says: a dialog and a copy, or a
  // download. It calls i_done once, later or now, on the UI thread.
  using Save = std::function<void(std::vector<ports::FileRef> i_files,
                                  const std::string& i_name, Saved i_done)>;

  // How long a file is kept.
  static constexpr std::chrono::hours KEPT{72};
  // The longest name, in bytes: systems take about 255.
  static constexpr size_t LONGEST_NAME = 200U;

  // i_root is the root of i_store, as a path that a helper can use. The store
  // must outlive the work of the pool, and the pool and the host this object.
  // i_post hands an answer to the window's thread.
  PluginTempFiles(ports::FolderStore& i_store, std::filesystem::path i_root,
                  ports::Executor& i_pool, WindowTask::Post i_post, Save i_save,
                  plugin::PluginHost& o_host);
  PluginTempFiles(const PluginTempFiles&) = delete;
  PluginTempFiles& operator=(const PluginTempFiles&) = delete;
  ~PluginTempFiles() override;

  std::shared_ptr<plugin::FileJob> create(
      const plugin::TempFileRequest& i_request) override;
  std::shared_ptr<plugin::FileJob> list(const std::string& i_plugin) override;
  std::shared_ptr<plugin::FileJob> remove(
      const plugin::TempFileRef& i_file) override;
  std::shared_ptr<plugin::FileJob> saveAs(
      const plugin::TempFileSave& i_save) override;

  // The file for the log to read, if it is the plugin's.
  std::optional<ports::FileRef> refOf(const plugin::TempFileRef& i_file) const;

  // Removes the files that were made before KEPT, on the pool. For the start of
  // the app.
  void prune();

  // Whether each system takes the name for a file: a name alone, with none of
  // the characters and names that Windows refuses.
  static bool isGoodName(std::string_view i_name);

 private:
  // The folder of the file under the root, if the file is the plugin's.
  std::optional<std::filesystem::path> folderOf(
      const plugin::TempFileRef& i_file) const;

  ports::FolderStore& m_store;
  std::filesystem::path m_root;
  ports::Executor& m_pool;
  WindowTask::Post m_post;
  Save m_save;
  plugin::PluginHost& m_host;
  // A save is open. Shared, as the answer may come after this object.
  std::shared_ptr<bool> m_saving = std::make_shared<bool>(false);
};

}  // namespace iv::apps
