#include "iv/platform/BrowserFilePicker.h"

#include <emscripten/em_macros.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace iv::platform {
namespace {

// One choice under way.
struct Choice {
  PickedFiles& files;
  BrowserFilePicker::Done done;
  std::vector<std::filesystem::path> paths;
};

}  // namespace
}  // namespace iv::platform

extern "C" {

// In BrowserFiles.js. Calls ivWebFilePicked for each file, then ivWebPickDone.
void ivWebPickFiles(void* const i_choice);

EMSCRIPTEN_KEEPALIVE void ivWebFilePicked(void* const o_choice,
                                          const uint32_t i_browserId,
                                          const char* const i_name,
                                          const double i_size,
                                          const double i_modifiedMs) {
  auto& choice = *static_cast<iv::platform::Choice*>(o_choice);
  choice.paths.push_back(
      choice.files.add({i_browserId, static_cast<uint64_t>(i_size),
                        static_cast<int64_t>(i_modifiedMs)},
                       std::string(i_name)));
}

EMSCRIPTEN_KEEPALIVE void ivWebPickDone(void* const i_choice) {
  const std::unique_ptr<iv::platform::Choice> choice(
      static_cast<iv::platform::Choice*>(i_choice));
  choice->done(std::move(choice->paths));
}

}  // extern "C"

namespace iv::platform {

BrowserFilePicker::BrowserFilePicker(PickedFiles& o_files) : m_files(o_files) {}

void BrowserFilePicker::choose(Done i_done) {
  // Taken back by ivWebPickDone, which is called once.
  auto choice = std::make_unique<Choice>(m_files, std::move(i_done));
  ivWebPickFiles(choice.release());
}

}  // namespace iv::platform
