#include "iv/platform/BrowserOverlay.h"

#include <cstdint>
#include <vector>

// In BrowserOverlay.js. From any thread.
extern "C" void ivWebOverlayDraw(const double* i_numbers, int32_t i_count,
                                 const char* const* i_texts,
                                 int32_t i_textCount);

namespace iv::platform {

void BrowserOverlay::draw(const std::span<const double> i_numbers,
                          const std::span<const std::string> i_texts) {
  std::vector<const char*> texts;
  texts.reserve(i_texts.size());
  for (const std::string& text : i_texts) {
    texts.push_back(text.c_str());
  }
  // The call waits for the main thread, which copies all of it.
  ivWebOverlayDraw(i_numbers.data(), static_cast<int32_t>(i_numbers.size()),
                   texts.data(), static_cast<int32_t>(texts.size()));
}

}  // namespace iv::platform
