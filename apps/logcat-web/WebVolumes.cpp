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

}  // namespace iv::web
