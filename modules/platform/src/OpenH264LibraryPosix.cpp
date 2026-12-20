#include <dlfcn.h>

#include <string>

#include "OpenH264Library.h"

namespace iv::platform {

std::expected<std::unique_ptr<OpenH264Library>, base::Error>
OpenH264Library::load(const std::filesystem::path& i_path) {
  void* const handle = dlopen(i_path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) {
    const char* const reason = dlerror();
    return std::unexpected(
        base::Error{base::ERROR_CODE_NOT_FOUND,
                    "cannot load OpenH264: " +
                        std::string(reason != nullptr ? reason : "")});
  }
  // The symbols are data pointers to the language, and functions to the loader.
  const auto create =
      reinterpret_cast<CreateFunction>(dlsym(handle, "WelsCreateDecoder"));
  const auto destroy =
      reinterpret_cast<DestroyFunction>(dlsym(handle, "WelsDestroyDecoder"));
  if (create == nullptr || destroy == nullptr) {
    dlclose(handle);
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "the library has no OpenH264 decoder"});
  }
  return std::unique_ptr<OpenH264Library>(
      new OpenH264Library(handle, create, destroy));
}

OpenH264Library::~OpenH264Library() { dlclose(m_handle); }

ISVCDecoder* OpenH264Library::create() const {
  ISVCDecoder* decoder = nullptr;
  return m_create(&decoder) == 0 ? decoder : nullptr;
}

void OpenH264Library::destroy(ISVCDecoder* const i_decoder) const {
  m_destroy(i_decoder);
}

}  // namespace iv::platform
