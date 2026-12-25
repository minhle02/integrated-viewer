#include "iv/platform/BrowserOverlay.h"

#include <cstdint>
#include <vector>

// In BrowserOverlay.js. From any thread. i_owner is the BrowserVideo, as
// BrowserVideo.js knows it.
extern "C" void ivWebOverlayDraw(const void* i_owner, const double* i_numbers,
                                 int32_t i_count, const char* const* i_texts,
                                 int32_t i_textCount);

namespace iv::platform {

void BrowserOverlay::draw(const BrowserVideo& i_video,
                          const std::span<const double> i_numbers,
                          const std::span<const std::string> i_texts) {
  std::vector<const char*> texts;
  texts.reserve(i_texts.size());
  for (const std::string& text : i_texts) {
    texts.push_back(text.c_str());
  }
  // The call waits for the main thread, which copies all of it.
  ivWebOverlayDraw(&i_video, i_numbers.data(),
                   static_cast<int32_t>(i_numbers.size()), texts.data(),
                   static_cast<int32_t>(texts.size()));
}

}  // namespace iv::platform
