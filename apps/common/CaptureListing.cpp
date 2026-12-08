#include "CaptureListing.h"

namespace iv::apps {

logcat::FolderListing CaptureListing::of(
    const std::vector<ports::StoredFile>& i_files) {
  logcat::FolderListing listing;
  listing.entries.reserve(i_files.size());
  for (const ports::StoredFile& file : i_files) {
    listing.entries.push_back({file.name, false, file.size});
  }
  return listing;
}

}  // namespace iv::apps
