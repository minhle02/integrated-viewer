#include "iv/platform/RemoteHostFiles.h"

#include <emscripten/em_macros.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace iv::platform {
namespace {

std::filesystem::path pathOf(const std::string& i_text) {
  return {std::u8string(i_text.begin(), i_text.end())};
}

std::string textOf(const std::filesystem::path& i_path) {
  const std::u8string text = i_path.generic_u8string();
  return {text.begin(), text.end()};
}

// A listing under way.
struct Listing {
  RemoteHostFiles::Listed done;
  std::vector<RemoteEntry> entries;
};

// A save under way.
struct Saving {
  RemoteHostFiles::Saved done;
};

}  // namespace
}  // namespace iv::platform

extern "C" {

// In BrowserRemote.js.
int32_t ivWebRemoteOffersList();
int32_t ivWebRemoteOffersSave();
// Writes the root folder, as UTF-8 with a 0 at the end, if it fits. Gives its
// length in bytes without the 0, or -1 if there is none.
int32_t ivWebRemoteRootFolder(char* o_buffer, int32_t i_capacity);
// Calls ivWebRemoteListed for each entry, then ivWebRemoteListDone.
void ivWebRemoteList(void* i_listing, const char* i_folder);
// Calls ivWebRemoteSaveDone once.
void ivWebRemoteSave(void* i_saving, const char* const* i_names,
                     int32_t i_count, const char* i_fileName);

// The size is a double, which a JavaScript number is; a file has no more than
// 2^53 bytes.
EMSCRIPTEN_KEEPALIVE void ivWebRemoteListed(void* const o_listing,
                                            const char* const i_name,
                                            const int32_t i_folder,
                                            const double i_size) {
  static_cast<iv::platform::Listing*>(o_listing)->entries.push_back(
      {iv::platform::pathOf(i_name), i_folder != 0,
       static_cast<uint64_t>(i_size)});
}

// A null i_error is a listing that worked.
EMSCRIPTEN_KEEPALIVE void ivWebRemoteListDone(void* const i_listing,
                                              const char* const i_error) {
  const std::unique_ptr<iv::platform::Listing> listing(
      static_cast<iv::platform::Listing*>(i_listing));
  if (i_error != nullptr) {
    listing->done(std::unexpected(
        iv::base::Error{iv::base::ERROR_CODE_IO, i_error}));
  } else {
    listing->done(std::move(listing->entries));
  }
}

EMSCRIPTEN_KEEPALIVE void ivWebRemoteSaveDone(void* const i_saving,
                                              const char* const i_error) {
  const std::unique_ptr<iv::platform::Saving> saving(
      static_cast<iv::platform::Saving*>(i_saving));
  if (i_error != nullptr) {
    saving->done(std::unexpected(
        iv::base::Error{iv::base::ERROR_CODE_IO, i_error}));
  } else {
    saving->done({});
  }
}

}  // extern "C"

namespace iv::platform {

bool RemoteHostFiles::offersList() {
  return ivWebRemoteOffersList() != 0 && !rootFolder().empty();
}

bool RemoteHostFiles::offersSave() { return ivWebRemoteOffersSave() != 0; }

std::string RemoteHostFiles::rootFolder() {
  std::string folder(256U, '\0');
  int32_t length =
      ivWebRemoteRootFolder(folder.data(), static_cast<int32_t>(folder.size()));
  if (length < 0) {
    return {};
  }
  if (static_cast<size_t>(length) >= folder.size()) {
    folder.assign(static_cast<size_t>(length) + 1U, '\0');
    length = ivWebRemoteRootFolder(folder.data(),
                                   static_cast<int32_t>(folder.size()));
  }
  folder.resize(static_cast<size_t>(std::max(length, 0)));
  return folder;
}

void RemoteHostFiles::list(const std::filesystem::path& i_folder,
                           Listed i_done) {
  // Taken back by ivWebRemoteListDone, which is called once.
  auto listing = std::make_unique<Listing>(std::move(i_done));
  ivWebRemoteList(listing.release(), textOf(i_folder).c_str());
}

void RemoteHostFiles::save(const std::vector<std::filesystem::path>& i_names,
                           const std::string& i_fileName, Saved i_done) {
  std::vector<std::string> names;
  names.reserve(i_names.size());
  for (const auto& name : i_names) {
    names.push_back(textOf(name));
  }
  std::vector<const char*> pointers;
  pointers.reserve(names.size());
  for (const auto& name : names) {
    pointers.push_back(name.c_str());
  }
  // Taken back by ivWebRemoteSaveDone, which is called once. The call copies
  // the names at once, so they may go as it returns.
  auto saving = std::make_unique<Saving>(std::move(i_done));
  ivWebRemoteSave(saving.release(), pointers.data(),
                  static_cast<int32_t>(pointers.size()), i_fileName.c_str());
}

}  // namespace iv::platform
