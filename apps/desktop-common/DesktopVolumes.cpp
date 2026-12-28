#include "DesktopVolumes.h"

#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "CaptureVolume.h"
#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/platform/DiskFolders.h"
#include "iv/platform/FileConcat.h"

namespace iv::desktop {
namespace {

// The disk's folders, as far as the app uses them: listed, and rid of their
// caches.
logcat::VolumeOps diskOps(ports::Executor& i_pool,
                          const apps::WindowTask::Post& i_post) {
  logcat::VolumeOps ops;
  ops.list = [&i_pool, i_post](const std::filesystem::path& i_folder,
                               logcat::VolumeOps::ListDone i_done) {
    i_pool.post(std::make_unique<apps::WindowTask>(
        [folder = i_folder, done = std::move(i_done)]() mutable {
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
          return
              [done = std::move(done), listing = std::move(listing)]() mutable {
                done(std::move(listing));
              };
        },
        i_post));
  };
  ops.removeCaches = [&i_pool, i_post](
                         const std::filesystem::path& i_folder,
                         logcat::VolumeOps::CachesRemoved i_done) {
    // The volume keeps to the name, whoever asks.
    if (i_folder.filename() != logcat::cacheFolderName()) {
      i_done(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                         "Only a folder of caches is deleted."});
      return;
    }
    i_pool.post(std::make_unique<apps::WindowTask>(
        [folder = i_folder, done = std::move(i_done)]() mutable {
          std::optional<base::Error> error;
          if (auto removed = platform::DiskFolders::removeCaches(folder);
              !removed) {
            error = std::move(removed.error());
          }
          return [done = std::move(done), error = std::move(error)]() mutable {
            done(std::move(error));
          };
        },
        i_post));
  };
  return ops;
}

// The captures, saved to the file the user names.
logcat::VolumeOps captureOps(ports::TempFileStore& i_captures,
                             ports::Executor& i_pool,
                             const apps::WindowTask::Post& i_post) {
  logcat::VolumeOps ops = apps::CaptureVolume::ops(i_captures, i_pool, i_post);
  // Copying waits for the disk, and a log may be large: not on the window's
  // thread.
  ops.save = [&i_pool, i_post](
                 const std::vector<std::filesystem::path>& i_files,
                 const std::filesystem::path& i_destination,
                 logcat::VolumeOps::Saved i_done) {
    i_pool.post(std::make_unique<apps::WindowTask>(
        [sources = i_files, destination = i_destination,
         done = std::move(i_done)]() mutable {
          auto saved = platform::FileConcat::write(sources, destination);
          return [done = std::move(done), saved = std::move(saved)]() mutable {
            done(std::move(saved));
          };
        },
        i_post));
  };
  return ops;
}

}  // namespace

void DesktopVolumes::addTo(logcat::Volumes& o_volumes, ports::Executor& i_pool,
                           const apps::WindowTask::Post& i_post,
                           ports::TempFileStore* const i_captures,
                           const std::filesystem::path& i_capturesFolder) {
  if (i_captures != nullptr) {
    o_volumes.add(
        apps::CaptureVolume::spec(i_capturesFolder, logcat::SAVE_KIND_FILE),
        captureOps(*i_captures, i_pool, i_post));
  }
  logcat::VolumeSpec disk;
  disk.id = ports::VOLUME_ID_FILES;
  disk.opensFolders = true;
  o_volumes.add(std::move(disk), diskOps(i_pool, i_post));
}

}  // namespace iv::desktop
