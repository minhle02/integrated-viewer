#include "WebTempSave.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "iv/base/PathText.h"
#include "iv/platform/ConcatToTemp.h"

namespace iv::web {
namespace {

// Hands the file to the browser. Main thread only.
void download(platform::BrowserDownload& o_download,
              const std::filesystem::path& i_file, const std::string& i_name,
              const std::function<void()>& i_wake,
              const apps::PluginTempFiles::Saved& i_done) {
  o_download.start(
      base::PathText::utf8(i_file.parent_path()),
      base::PathText::utf8(i_file.filename()), i_name,
      [done = apps::PluginTempFiles::Saved(i_done), name = std::string(i_name),
       wake =
           std::function<void()>(i_wake)](std::optional<std::string> i_error) {
        if (i_error) {
          done(std::unexpected(std::move(*i_error)));
        } else {
          done(name);
        }
        wake();
      });
}

}  // namespace

apps::PluginTempFiles::Save WebTempSave::make(
    ports::FileSystem& i_files, const WebVolumes::Downloads& i_downloads,
    ports::Executor& i_pool, apps::WindowTask::Post i_post,
    std::function<void()> i_wake) {
  return [&i_files, downloads = i_downloads, &i_pool, post = std::move(i_post),
          wake = std::move(i_wake)](std::vector<ports::FileRef> i_sources,
                                    const std::string& i_name,
                                    apps::PluginTempFiles::Saved i_done) {
    if (i_sources.size() == 1U) {
      download(downloads.download, i_sources.front().path, i_name, wake,
               i_done);
      return;
    }
    i_pool.post(std::make_unique<apps::WindowTask>(
        [&i_files, downloads, wake, sources = std::move(i_sources),
         name = std::string(i_name),
         done = std::move(i_done)]() -> apps::WindowTask::Answer {
          auto joined =
              platform::ConcatToTemp::run(i_files, sources, downloads.saves);
          return [downloads, wake, name, done, joined = std::move(joined)] {
            if (!joined) {
              done(std::unexpected(joined.error().message));
              return;
            }
            download(downloads.download, joined->path, name, wake, done);
          };
        },
        post));
  };
}

}  // namespace iv::web
