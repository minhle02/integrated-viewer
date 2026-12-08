#include "WebHost.h"

#include <expected>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

#include "CaptureDeletion.h"
#include "CaptureListing.h"
#include "WindowTask.h"
#include "iv/base/Error.h"
namespace iv::web {

WebHost::WebHost(Choose i_choose, ui::Window& i_window,
                 ports::Executor& i_pool, ports::TempFileStore* i_captures,
                 std::filesystem::path i_capturesFolder)
    : m_choose(std::move(i_choose)),
      m_window(i_window),
      m_pool(i_pool),
      m_captures(i_captures),
      m_capturesFolder(std::move(i_capturesFolder)),
      m_post(i_window.poster()) {}

void WebHost::chooseFiles(FilesDone i_done) {
  // The answer comes between frames, so the window has to be woken for it.
  m_choose([done = std::move(i_done), wake = m_window.waker()](
               std::vector<std::filesystem::path> i_paths) {
    done(std::move(i_paths));
    wake();
  });
}

void WebHost::listFolder(const std::filesystem::path& i_folder,
                         ListDone i_done) {
  if (m_captures == nullptr || i_folder != m_capturesFolder) {
    i_done(std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "This folder cannot be browsed."}));
    return;
  }
  // The store waits for the browser, which the main thread must not.
  m_pool.post(std::make_unique<apps::WindowTask>(
      [store = m_captures, done = std::move(i_done)]() mutable {
        std::expected<logcat::FolderListing, base::Error> listing;
        if (auto files = store->list()) {
          listing = apps::CaptureListing::of(*files);
        } else {
          listing = std::unexpected(std::move(files.error()));
        }
        return [done = std::move(done), listing = std::move(listing)]() mutable {
          done(std::move(listing));
        };
      },
      m_post));
}

void WebHost::deleteCaptures(const std::vector<std::filesystem::path>& i_paths,
                             CapturesDone i_done) {
  if (m_captures == nullptr) {
    Host::deleteCaptures(i_paths, std::move(i_done));
    return;
  }
  // The store waits for the browser, which the main thread must not.
  m_pool.post(std::make_unique<apps::WindowTask>(
      [store = m_captures, paths = i_paths,
       done = std::move(i_done)]() mutable {
        logcat::CaptureDeleteResult result =
            apps::CaptureDeletion::run(*store, paths);
        return [done = std::move(done), result = std::move(result)]() mutable {
          done(std::move(result));
        };
      },
      m_post));
}

void WebHost::setClipboard(const std::string& i_text) {
  m_window.setClipboard(i_text);
}

}  // namespace iv::web
