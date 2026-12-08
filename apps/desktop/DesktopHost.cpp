#include "DesktopHost.h"

#include <expected>
#include <memory>
#include <optional>
#include <utility>

#include "WindowTask.h"
#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/platform/DiskFolders.h"

namespace iv::desktop {

DesktopHost::DesktopHost(ui::Window& i_window, ports::Executor& i_pool)
    : m_window(i_window), m_pool(i_pool), m_post(i_window.poster()) {}

void DesktopHost::chooseFiles(FilesDone i_done) {
  m_window.chooseFiles(std::move(i_done));
}

void DesktopHost::chooseFolder(FolderDone i_done) {
  m_window.chooseFolder(std::move(i_done));
}

void DesktopHost::onPool(std::function<std::function<void()>()> i_work) {
  m_pool.post(std::make_unique<apps::WindowTask>(std::move(i_work), m_post));
}

void DesktopHost::listFolder(const std::filesystem::path& i_folder,
                             ListDone i_done) {
  onPool([folder = i_folder, done = std::move(i_done)]() mutable {
    std::expected<logcat::FolderListing, base::Error> listing;
    if (auto entries = platform::DiskFolders::list(folder)) {
      logcat::FolderListing found;
      for (platform::DiskEntry& entry : *entries) {
        found.entries.push_back(
            {std::move(entry.name), entry.folder, entry.size});
      }
      listing = std::move(found);
    } else {
      listing = std::unexpected(std::move(entries.error()));
    }
    return [done = std::move(done), listing = std::move(listing)]() mutable {
      done(std::move(listing));
    };
  });
}

void DesktopHost::deleteFolder(const std::filesystem::path& i_folder,
                               DeleteDone i_done) {
  // The host keeps to the name, whoever asks.
  if (i_folder.filename() != logcat::cacheFolderName()) {
    i_done(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                       "Only a folder of caches is deleted."});
    return;
  }
  onPool([folder = i_folder, done = std::move(i_done)]() mutable {
    std::optional<base::Error> error;
    if (auto removed = platform::DiskFolders::removeCaches(folder);
        !removed) {
      error = std::move(removed.error());
    }
    return [done = std::move(done), error = std::move(error)]() mutable {
      done(std::move(error));
    };
  });
}

void DesktopHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::desktop
