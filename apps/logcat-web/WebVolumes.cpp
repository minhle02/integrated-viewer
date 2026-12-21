#include "WebVolumes.h"

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "CaptureVolume.h"
#include "iv/base/Error.h"
#include "iv/platform/ConcatToTemp.h"
#include "iv/ports/FileRefs.h"

namespace iv::web {

void WebVolumes::addCaptures(logcat::Volumes& o_volumes,
                             ports::TempFileStore& i_captures,
                             const std::filesystem::path& i_capturesFolder,
                             const Downloads& i_downloads,
                             ports::Executor& i_pool,
                             const apps::WindowTask::Post& i_post,
                             const std::function<void()>& i_wake) {
  logcat::VolumeOps ops = apps::CaptureVolume::ops(i_captures, i_pool, i_post);
  // The copy waits for the browser, which the main thread must not. The
  // download is then started on the main thread, as a browser needs.
  ops.save = [&i_captures, &i_pool, downloads = i_downloads, i_post, i_wake](
                 const std::vector<std::filesystem::path>& i_files,
                 const std::filesystem::path& i_destination,
                 logcat::VolumeOps::Saved i_done) {
    i_pool.post(std::make_unique<apps::WindowTask>(
        [&i_captures, downloads, i_wake,
         sources = ports::FileRefs::of(ports::VOLUME_ID_CAPTURES, i_files),
         name = i_destination.filename().string(),
         done = std::move(i_done)]() mutable {
          auto joined =
              platform::ConcatToTemp::run(i_captures, sources, downloads.saves);
          return
              [downloads, i_wake, name = std::move(name),
               done = std::move(done), joined = std::move(joined)]() mutable {
                if (!joined) {
                  done(std::unexpected(std::move(joined.error())));
                  return;
                }
                const uint64_t bytes = joined->bytes;
                downloads.download.start(
                    downloads.savesFolder.string(),
                    joined->path.filename().string(), name,
                    [done = std::move(done), bytes,
                     i_wake](std::optional<std::string> i_error) {
                      if (i_error) {
                        done(std::unexpected(base::Error{base::ERROR_CODE_IO,
                                                         std::move(*i_error)}));
                      } else {
                        done(bytes);
                      }
                      // The answer comes between frames.
                      i_wake();
                    });
              };
        },
        i_post));
  };
  o_volumes.add(
      apps::CaptureVolume::spec(i_capturesFolder, logcat::SAVE_KIND_DOWNLOAD),
      std::move(ops));
}

void WebVolumes::addHost(logcat::Volumes& o_volumes,
                         platform::RemoteHostFiles& i_files,
                         const std::function<void()>& i_wake) {
  if (!platform::RemoteHostFiles::offersList()) {
    return;
  }
  const std::string folder = platform::RemoteHostFiles::rootFolder();
  logcat::VolumeSpec spec;
  spec.id = ports::VOLUME_ID_HOST;
  spec.root =
      std::filesystem::path(std::u8string(folder.begin(), folder.end()));

  logcat::VolumeOps ops;
  // The page's host answers between frames, so the window is woken for it.
  ops.list = [&i_files, i_wake](const std::filesystem::path& i_folder,
                                logcat::VolumeOps::ListDone i_done) {
    i_files.list(
        i_folder,
        [done = std::move(i_done),
         i_wake](std::expected<std::vector<platform::RemoteEntry>, base::Error>
                     i_entries) {
          if (!i_entries) {
            done(std::unexpected(std::move(i_entries.error())));
          } else {
            logcat::FolderListing listing;
            for (const platform::RemoteEntry& entry : *i_entries) {
              // The explorer wants the name alone: the host gives it whole.
              listing.entries.push_back(
                  {entry.name.filename(), entry.folder, entry.size});
            }
            done(std::move(listing));
          }
          i_wake();
        });
  };
  if (platform::RemoteHostFiles::offersSave()) {
    spec.save = logcat::SAVE_KIND_DOWNLOAD;
    // The host makes the download of its own files: the page only starts it,
    // and cannot say how many bytes come, so none are told of (0).
    ops.save = [&i_files, i_wake](
                   const std::vector<std::filesystem::path>& i_names,
                   const std::filesystem::path& i_destination,
                   logcat::VolumeOps::Saved i_done) {
      i_files.save(i_names, i_destination.filename().string(),
                   [done = std::move(i_done),
                    i_wake](std::expected<void, base::Error> i_result) {
                     if (i_result) {
                       done(uint64_t{0});
                     } else {
                       done(std::unexpected(std::move(i_result.error())));
                     }
                     i_wake();
                   });
    };
  }
  o_volumes.add(std::move(spec), std::move(ops));
}

}  // namespace iv::web
