#include "DesktopConfigHost.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

#include "iv/base/Log.h"

namespace iv::desktop {
namespace {

config::ChosenFile read(const std::filesystem::path& i_path,
                        const size_t i_mostBytes) {
  const std::u8string name = i_path.filename().u8string();
  config::ChosenFile file{.name = std::string(name.begin(), name.end()),
                          .content = {},
                          .error = {}};
  std::error_code error;
  const uintmax_t size = std::filesystem::file_size(i_path, error);
  if (!error && size > i_mostBytes) {
    file.error = config::ConfigHost::TOO_LARGE;
    return file;
  }
  std::ifstream stream(i_path, std::ios::binary);
  if (error || !stream) {
    file.error = "the file cannot be read";
    return file;
  }
  file.content.assign(std::istreambuf_iterator<char>(stream),
                      std::istreambuf_iterator<char>());
  return file;
}

void write(const std::filesystem::path& i_path, const std::string& i_text) {
  std::ofstream stream(i_path, std::ios::binary | std::ios::trunc);
  stream << i_text;
  stream.close();
  if (!stream) {
    IV_LOG_WARNING("the configuration is not written");
  }
}

}  // namespace

void DesktopConfigHost::chooseFile(
    const size_t i_mostBytes, std::function<void(config::ChosenFile)> i_done) {
  m_window.chooseFiles([done = std::move(i_done), i_mostBytes](
                           const std::vector<std::filesystem::path>& i_paths) {
    if (i_paths.empty()) {
      done({.name = {},
            .content = {},
            .error = std::string(config::ConfigHost::CANCELLED)});
      return;
    }
    done(read(i_paths.front(), i_mostBytes));
  });
}

void DesktopConfigHost::saveFile(const config::SavedFile& i_file) {
  m_window.saveFile(i_file.name,
                    [text = std::string(i_file.text)](
                        const std::optional<std::filesystem::path>& i_path) {
                      if (i_path) {
                        write(*i_path, text);
                      }
                    });
}

void DesktopConfigHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::desktop
