#include "DesktopHost.h"

#include <filesystem>
#include <utility>
#include <vector>

#include "iv/ports/FileRefs.h"

namespace iv::desktop {

DesktopHost::DesktopHost(ui::Window& i_window, OpenWindow i_openWindow)
    : m_window(i_window), m_openWindow(std::move(i_openWindow)) {}

bool DesktopHost::openWindow(const std::string& i_ticket) {
  return m_openWindow && m_openWindow(i_ticket);
}

void DesktopHost::chooseFiles(FilesDone i_done) {
  m_window.chooseFiles([done = std::move(i_done)](
                           const std::vector<std::filesystem::path>& i_paths) {
    done(ports::FileRefs::of(ports::VOLUME_ID_FILES, i_paths));
  });
}

void DesktopHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

void DesktopHost::chooseFolder(FolderDone i_done) {
  m_window.chooseFolder(std::move(i_done));
}

void DesktopHost::chooseSaveFile(const std::string& i_suggestedName,
                                 FileNamed i_done) {
  m_window.saveFile(i_suggestedName, std::move(i_done));
}

}  // namespace iv::desktop
