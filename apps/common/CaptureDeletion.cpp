#include "CaptureDeletion.h"

namespace iv::apps {

logcat::CaptureDeleteResult CaptureDeletion::run(
    ports::TempFileStore& o_store,
    const std::vector<std::filesystem::path>& i_paths) {
  logcat::CaptureDeleteResult result;
  for (const std::filesystem::path& path : i_paths) {
    const auto outcome = o_store.remove(path);
    if (!outcome) {
      if (!result.error) {
        result.error = outcome.error();
      }
    } else if (*outcome == ports::REMOVE_OUTCOME_IN_USE) {
      ++result.kept;
    } else {
      result.removed.push_back(path);
    }
  }
  return result;
}

}  // namespace iv::apps
