#pragma once

#include <emscripten/proxying.h>

#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include "iv/platform/PickedFiles.h"
#include "iv/ports/FileSystem.h"

namespace iv::platform {

// The files picked in the browser, as a FileSystem. Web only.
//
// Only the browser's main thread may read a File, and only without waiting. So
// a read asks the main thread and sleeps until the bytes are there. It must
// therefore be made on another thread, and the main thread must never wait for
// that one. open may be called from any thread.
class BrowserFileSystem final : public ports::FileSystem {
 public:
  // i_files must outlive this object, and this object what it opens.
  explicit BrowserFileSystem(const PickedFiles& i_files);

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override;
  // Its size and lastModified, and its first and last 1,000 bytes.
  std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_path) override;

 private:
  const PickedFiles& m_files;
  emscripten::ProxyingQueue m_queue;  // takes reads to the main thread
};

}  // namespace iv::platform
