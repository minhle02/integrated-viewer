// Not compiled where this was written, which is not a Windows machine: only a
// Windows build has checked it.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "OpenH264Library.h"

namespace iv::platform {

std::expected<std::unique_ptr<OpenH264Library>, base::Error>
OpenH264Library::load(const std::filesystem::path& i_path) {
  const HMODULE module = ::LoadLibraryW(i_path.c_str());
  if (module == nullptr) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_NOT_FOUND, "cannot load OpenH264"});
  }
  const auto create = reinterpret_cast<CreateFunction>(
      reinterpret_cast<void*>(::GetProcAddress(module, "WelsCreateDecoder")));
  const auto destroy = reinterpret_cast<DestroyFunction>(
      reinterpret_cast<void*>(::GetProcAddress(module, "WelsDestroyDecoder")));
  if (create == nullptr || destroy == nullptr) {
    ::FreeLibrary(module);
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "the library has no OpenH264 decoder"});
  }
  return std::unique_ptr<OpenH264Library>(
      new OpenH264Library(module, create, destroy));
}

OpenH264Library::~OpenH264Library() {
  ::FreeLibrary(static_cast<HMODULE>(m_handle));
}

ISVCDecoder* OpenH264Library::create() const {
  ISVCDecoder* decoder = nullptr;
  return m_create(&decoder) == 0 ? decoder : nullptr;
}

void OpenH264Library::destroy(ISVCDecoder* const i_decoder) const {
  m_destroy(i_decoder);
}

}  // namespace iv::platform
