#pragma once

#include <functional>
#include <optional>
#include <string>

namespace iv::platform {

// Hands a file of the page's private file system to the browser as a download.
// Web only, main thread only: a worker cannot start one.
class BrowserDownload {
 public:
  // None if the browser took it, or why it did not.
  using Done = std::function<void(std::optional<std::string>)>;

  // Starts the download of the file i_name in the folder i_folder at the root
  // of the private file system, as a file called i_downloadName, and returns
  // without waiting. i_done is called once, later, on the main thread, when the
  // browser has taken it: the browser goes on with the transfer by itself. The
  // file must be left alone for a while after.
  void start(const std::string& i_folder, const std::string& i_name,
             const std::string& i_downloadName, Done i_done);
};

}  // namespace iv::platform
