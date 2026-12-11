#include "iv/platform/BrowserFileSystem.h"

#include <emscripten/em_macros.h>
#include <emscripten/threading.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>

#include "EdgeIdentity.h"

extern "C" {

// In BrowserFiles.js. Reads a slice of a picked file into o_target, then calls
// ivWebReadDone. Main thread only.
void ivWebReadSlice(const uint32_t i_browserId, const double i_offset,
                    void* const o_target, const uint32_t i_length,
                    em_proxying_ctx* const i_context, int32_t* const o_count);

// i_count is the bytes read, or -1. Wakes the thread that asked.
EMSCRIPTEN_KEEPALIVE void ivWebReadDone(em_proxying_ctx* const i_context,
                                        int32_t* const o_count,
                                        const int32_t i_count) {
  *o_count = i_count;
  emscripten_proxy_finish(i_context);
}

}  // extern "C"

namespace iv::platform {
namespace {

// The most asked for at once. A larger read takes several.
constexpr uint64_t MOST_AT_ONCE = uint64_t{1} << 26U;

class BrowserByteSource final : public ports::ByteSource {
 public:
  BrowserByteSource(const PickedFile i_file, emscripten::ProxyingQueue& o_queue)
      : m_file(i_file), m_queue(o_queue) {}

  uint64_t size() const override { return m_file.size; }

  std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
    if (i_offset >= m_file.size || o_buffer.empty()) {
      return 0U;
    }
    // On the main thread it would wait for itself.
    assert(!emscripten_is_main_runtime_thread());
    const auto wanted = static_cast<uint32_t>(std::min<uint64_t>(
        {o_buffer.size(), m_file.size - i_offset, MOST_AT_ONCE}));

    int32_t count = -1;
    const bool asked = m_queue.proxySyncWithCtx(
        emscripten_main_runtime_thread_id(),
        [this, i_offset, o_buffer, wanted,
         &count](const emscripten::ProxyingQueue::ProxyingCtx i_context) {
          // JavaScript's numbers hold offsets up to 2^53 exactly.
          ivWebReadSlice(m_file.browserId, static_cast<double>(i_offset),
                         o_buffer.data(), wanted, i_context.ctx, &count);
        });
    // Such as for a file that was changed or removed after it was picked.
    if (!asked || count <= 0) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "failed to read file"});
    }
    return static_cast<size_t>(count);
  }

 private:
  PickedFile m_file;
  emscripten::ProxyingQueue& m_queue;
};

}  // namespace

BrowserFileSystem::BrowserFileSystem(const PickedFiles& i_files)
    : m_files(i_files) {}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
BrowserFileSystem::open(const ports::FileRef& i_file) {
  const auto file = m_files.find(i_file.path);
  if (!file) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + i_file.path.string()});
  }
  return std::make_unique<BrowserByteSource>(*file, m_queue);
}

std::expected<std::string, base::Error> BrowserFileSystem::identity(
    const ports::FileRef& i_file) {
  const auto file = m_files.find(i_file.path);
  if (!file) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + i_file.path.string()});
  }
  BrowserByteSource source(*file, m_queue);
  return edgeIdentity(source, file->modifiedMs);
}

}  // namespace iv::platform
