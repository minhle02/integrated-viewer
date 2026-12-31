#include "iv/platform/BrowserText.h"

#include <emscripten/em_macros.h>

#include <memory>
#include <utility>

extern "C" {

// In BrowserText.js. The pick calls ivWebTextPicked once.
void ivWebPickText(void* const i_done, const double i_mostBytes);
void ivWebDownloadText(const char* const i_name, const char* const i_text,
                       const size_t i_size);
void ivWebReloadPage();

EMSCRIPTEN_KEEPALIVE void ivWebTextPicked(void* const o_done,
                                          const char* const i_name,
                                          const char* const i_content,
                                          const size_t i_size,
                                          const char* const i_error) {
  const std::unique_ptr<iv::platform::BrowserText::Done> done(
      static_cast<iv::platform::BrowserText::Done*>(o_done));
  (*done)({.name = i_name,
           .content = std::string(i_content, i_size),
           .error = i_error});
}

}  // extern "C"

namespace iv::platform {

void BrowserText::pick(const size_t i_mostBytes, Done i_done) {
  // Taken back by ivWebTextPicked.
  auto done = std::make_unique<Done>(std::move(i_done));
  ivWebPickText(done.release(), static_cast<double>(i_mostBytes));
}

void BrowserText::download(const Download& i_file) {
  ivWebDownloadText(i_file.name.c_str(), i_file.text.data(),
                    i_file.text.size());
}

void BrowserText::reloadPage() { ivWebReloadPage(); }

}  // namespace iv::platform
