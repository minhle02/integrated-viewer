#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace iv::platform {

enum FetchState : uint8_t {
  FETCH_STATE_LOADING = 0,
  FETCH_STATE_READY,
  FETCH_STATE_NOT_FOUND,
  FETCH_STATE_FAILED,
  FETCH_STATE_MAX,
};

// The files of a plugin that a site offers, which the page fetches. Web only.
// The page names the URL of each plugin folder in Module.ivPluginUrls. Any
// thread; each call waits for the main thread, where the fetch runs.
class BrowserAsset {
 public:
  // What a poll saw. Once it is not LOADING, the fetch is gone. With READY,
  // bytes came from malloc, and the caller frees them.
  struct Poll {
    FetchState state = FETCH_STATE_LOADING;
    std::byte* bytes = nullptr;
    size_t size = 0U;
  };

  // Starts to fetch i_path of the plugin in i_folder. Gives its id, or 0 if
  // the page has no URL for the folder: its files are in the app's own.
  static uint32_t start(const std::string& i_folder, const std::string& i_path);
  static Poll poll(uint32_t i_id);
  // The fetch is not wanted any more. Its bytes are freed when they come.
  static void drop(uint32_t i_id);
};

}  // namespace iv::platform
