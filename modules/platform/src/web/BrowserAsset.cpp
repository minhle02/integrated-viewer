#include "iv/platform/BrowserAsset.h"

// In BrowserAsset.js. From any thread.
extern "C" {
uint32_t ivWebAssetStart(const char* i_folder, const char* i_path);
int32_t ivWebAssetPoll(uint32_t i_id, std::byte** o_bytes, double* o_size);
void ivWebAssetDrop(uint32_t i_id);
}

namespace iv::platform {

uint32_t BrowserAsset::start(const std::string& i_folder,
                             const std::string& i_path) {
  return ivWebAssetStart(i_folder.c_str(), i_path.c_str());
}

BrowserAsset::Poll BrowserAsset::poll(const uint32_t i_id) {
  Poll out;
  double size = 0.0;
  const int32_t state = ivWebAssetPoll(i_id, &out.bytes, &size);
  out.state = state >= 0 && state < FETCH_STATE_MAX
                  ? static_cast<FetchState>(state)
                  : FETCH_STATE_FAILED;
  out.size = static_cast<size_t>(size);
  return out;
}

void BrowserAsset::drop(const uint32_t i_id) { ivWebAssetDrop(i_id); }

}  // namespace iv::platform
