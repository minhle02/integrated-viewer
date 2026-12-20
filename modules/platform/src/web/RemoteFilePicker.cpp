#include "iv/platform/RemoteFilePicker.h"

#include <emscripten/em_macros.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace iv::platform {
namespace {

// One choice under way.
struct Choice {
  RemoteFilePicker::Done done;
  std::vector<std::filesystem::path> names;
};

}  // namespace
}  // namespace iv::platform

extern "C" {

// In BrowserRemote.js. Calls ivWebRemoteChosen for each name, then
// ivWebRemoteChooseDone.
void ivWebRemoteChoose(void* i_choice);

// In BrowserRemote.js. 1 if window.ivRemote.openFilesAtStart is true.
int32_t ivWebRemoteOpenFilesAtStart();

EMSCRIPTEN_KEEPALIVE void ivWebRemoteChosen(void* const o_choice,
                                            const char* const i_name) {
  const std::string name(i_name);
  static_cast<iv::platform::Choice*>(o_choice)->names.emplace_back(
      std::u8string(name.begin(), name.end()));
}

EMSCRIPTEN_KEEPALIVE void ivWebRemoteChooseDone(void* const i_choice) {
  const std::unique_ptr<iv::platform::Choice> choice(
      static_cast<iv::platform::Choice*>(i_choice));
  choice->done(std::move(choice->names));
}

}  // extern "C"

namespace iv::platform {

void RemoteFilePicker::choose(Done i_done) {
  // Taken back by ivWebRemoteChooseDone, which is called once.
  auto choice = std::make_unique<Choice>(std::move(i_done));
  ivWebRemoteChoose(choice.release());
}

bool RemoteFilePicker::openFilesAtStart() {
  return ivWebRemoteOpenFilesAtStart() != 0;
}

}  // namespace iv::platform
