#include "DesktopTempSave.h"

#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "iv/base/PathText.h"
#include "iv/platform/FileConcat.h"

namespace iv::desktop {

apps::PluginTempFiles::Save DesktopTempSave::make(
    ui::Window& i_window, ports::Executor& i_pool,
    apps::WindowTask::Post i_post) {
  return [&i_window, &i_pool, post = std::move(i_post)](
             const std::vector<ports::FileRef>& i_files,
             const std::string& i_name, apps::PluginTempFiles::Saved i_done) {
    std::vector<std::filesystem::path> sources;
    sources.reserve(i_files.size());
    for (const ports::FileRef& file : i_files) {
      sources.push_back(file.path);
    }
    i_window.saveFile(
        i_name,
        [&i_pool, post, sources = std::move(sources), done = std::move(i_done)](
            const std::optional<std::filesystem::path>& i_path) {
          if (!i_path) {
            done(std::unexpected(std::string(plugin::TempFiles::CANCELLED)));
            return;
          }
          i_pool.post(std::make_unique<apps::WindowTask>(
              [sources, done, path = *i_path]() -> apps::WindowTask::Answer {
                const auto bytes = platform::FileConcat::write(sources, path);
                std::expected<std::string, std::string> saved =
                    base::PathText::utf8(path.filename());
                if (!bytes) {
                  saved = std::unexpected(bytes.error().message);
                }
                return [done, saved = std::move(saved)] { done(saved); };
              },
              post));
        });
  };
}

}  // namespace iv::desktop
