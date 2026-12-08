#include "iv/platform/BrowserDownload.h"

#include <emscripten/em_macros.h>

#include <memory>
#include <utility>

namespace iv::platform {
namespace {

// One download under way.
struct Download {
  BrowserDownload::Done done;
};

}  // namespace
}  // namespace iv::platform

extern "C" {

// In BrowserDownload.js. Calls ivWebDownloaded once.
void ivWebDownload(const char* const i_folder, const char* const i_name,
                   const char* const i_downloadName, void* const i_download);

// i_error is null if the browser took the download.
EMSCRIPTEN_KEEPALIVE void ivWebDownloaded(void* const i_download,
                                          const char* const i_error) {
  const std::unique_ptr<iv::platform::Download> download(
      static_cast<iv::platform::Download*>(i_download));
  download->done(i_error == nullptr ? std::nullopt
                                    : std::optional<std::string>(i_error));
}

}  // extern "C"

namespace iv::platform {

void BrowserDownload::start(const std::string& i_folder,
                            const std::string& i_name,
                            const std::string& i_downloadName, Done i_done) {
  // Taken back by ivWebDownloaded, which is called once.
  auto download = std::make_unique<Download>(std::move(i_done));
  ivWebDownload(i_folder.c_str(), i_name.c_str(), i_downloadName.c_str(),
                download.release());
}

}  // namespace iv::platform
