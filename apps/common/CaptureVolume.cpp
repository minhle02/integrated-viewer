#include "CaptureVolume.h"

#include <expected>
#include <memory>
#include <utility>

#include "CaptureDeletion.h"
#include "CaptureListing.h"

namespace iv::apps {
namespace {

// How the folder of earlier streams is shown, in place of its path.
constexpr const char* PAST_STREAMING_LABEL = "past-streaming-data";

}  // namespace

logcat::VolumeSpec CaptureVolume::spec(std::filesystem::path i_folder,
                                       const logcat::SaveKind i_save) {
  logcat::VolumeSpec spec;
  spec.id = ports::VOLUME_ID_CAPTURES;
  spec.root = std::move(i_folder);
  spec.label = PAST_STREAMING_LABEL;
  spec.save = i_save;
  return spec;
}

logcat::VolumeOps CaptureVolume::ops(ports::TempFileStore& i_store,
                                     ports::Executor& i_pool,
                                     const WindowTask::Post& i_post) {
  logcat::VolumeOps ops;
  // The store has one folder, so the one asked for is not looked at.
  ops.list = [&i_store, &i_pool, i_post](
                 const std::filesystem::path& /*i_folder*/,
                 logcat::VolumeOps::ListDone i_done) {
    i_pool.post(std::make_unique<WindowTask>(
        [&i_store, done = std::move(i_done)]() mutable {
          std::expected<logcat::FolderListing, base::Error> listing;
          if (auto files = i_store.list()) {
            listing = CaptureListing::of(*files);
          } else {
            listing = std::unexpected(std::move(files.error()));
          }
          return
              [done = std::move(done), listing = std::move(listing)]() mutable {
                done(std::move(listing));
              };
        },
        i_post));
  };
  ops.removeFiles = [&i_store, &i_pool, i_post](
                        const std::vector<std::filesystem::path>& i_files,
                        logcat::VolumeOps::FilesRemoved i_done) {
    i_pool.post(std::make_unique<WindowTask>(
        [&i_store, files = i_files, done = std::move(i_done)]() mutable {
          logcat::CaptureDeleteResult result =
              CaptureDeletion::run(i_store, files);
          return
              [done = std::move(done), result = std::move(result)]() mutable {
                done(std::move(result));
              };
        },
        i_post));
  };
  return ops;
}

}  // namespace iv::apps
