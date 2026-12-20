#pragma once

// Private to the platform: OpenH264's library, as it is found at run time.

#include <wels/codec_api.h>

#include <expected>
#include <filesystem>
#include <memory>

#include "iv/base/Error.h"

namespace iv::platform {

// The two functions of the library that make and free a decoder. The library
// stays loaded as long as this object does.
class OpenH264Library {
 public:
  using CreateFunction = int32_t (*)(ISVCDecoder**);
  using DestroyFunction = void (*)(ISVCDecoder*);

  // What the system's loader gives: dlopen on POSIX, LoadLibrary on Windows.
  static std::expected<std::unique_ptr<OpenH264Library>, base::Error> load(
      const std::filesystem::path& i_path);

  ~OpenH264Library();
  OpenH264Library(const OpenH264Library&) = delete;
  OpenH264Library& operator=(const OpenH264Library&) = delete;

  // A decoder, or null. It is freed with destroy.
  ISVCDecoder* create() const;
  void destroy(ISVCDecoder* const i_decoder) const;

 private:
  OpenH264Library(void* const i_handle, const CreateFunction i_create,
                  const DestroyFunction i_destroy)
      : m_handle(i_handle), m_create(i_create), m_destroy(i_destroy) {}

  void* m_handle;
  CreateFunction m_create;
  DestroyFunction m_destroy;
};

}  // namespace iv::platform
