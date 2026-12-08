#include "DesktopHost.h"

#include <expected>
#include <memory>
#include <optional>
#include <utility>

#include "CaptureDeletion.h"
#include "CaptureListing.h"
#include "WindowTask.h"
#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/platform/DiskFolders.h"
#include "iv/platform/FileConcat.h"

namespace iv::desktop {

namespace {

// "./a" and "a" are one folder.
bool sameFolder(const std::filesystem::path& i_left,
                const std::filesystem::path& i_right) {
  const auto plain = [](const std::filesystem::path& i_folder) {
    std::filesystem::path folder = i_folder.lexically_normal();
    return folder.has_filename() ? folder : folder.parent_path();
  };
  return plain(i_left) == plain(i_right);
}

}  // namespace

DesktopHost::DesktopHost(ui::Window& i_window, ports::Executor& i_pool,
                         ports::TempFileStore* i_captures,
                         std::filesystem::path i_capturesFolder)
    : m_window(i_window),
      m_pool(i_pool),
      m_captures(i_captures),
      m_capturesFolder(std::move(i_capturesFolder)),
      m_post(i_window.poster()) {}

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
  // The folder of the captures lists what the store gave, and no more: not the
  // caches beside them, and not what is not a capture.
  if (m_captures != nullptr && sameFolder(i_folder, m_capturesFolder)) {
    onPool([store = m_captures, done = std::move(i_done)]() mutable {
      std::expected<logcat::FolderListing, base::Error> listing;
      if (auto files = store->list()) {
        listing = apps::CaptureListing::of(*files);
      } else {
        listing = std::unexpected(std::move(files.error()));
      }
      return [done = std::move(done), listing = std::move(listing)]() mutable {
        done(std::move(listing));
      };
    });
    return;
  }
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

void DesktopHost::deleteCaptures(
    const std::vector<std::filesystem::path>& i_paths, CapturesDone i_done) {
  if (m_captures == nullptr) {
    Host::deleteCaptures(i_paths, std::move(i_done));
    return;
  }
  onPool([store = m_captures, paths = i_paths,
          done = std::move(i_done)]() mutable {
    logcat::CaptureDeleteResult result = apps::CaptureDeletion::run(*store, paths);
    return [done = std::move(done), result = std::move(result)]() mutable {
      done(std::move(result));
    };
  });
}

void DesktopHost::chooseSaveFile(const std::string& i_suggestedName,
                                 FileNamed i_done) {
  m_window.saveFile(i_suggestedName, std::move(i_done));
}

void DesktopHost::saveFiles(const std::vector<std::filesystem::path>& i_sources,
                            const std::filesystem::path& i_destination,
                            Saved i_done) {
  // Copying waits for the disk, and a log may be large: not on the window's
  // thread.
  onPool([sources = i_sources, destination = i_destination,
          done = std::move(i_done)]() mutable {
    auto saved = platform::FileConcat::write(sources, destination);
    return [done = std::move(done), saved = std::move(saved)]() mutable {
      done(std::move(saved));
    };
  });
}

void DesktopHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::desktop
