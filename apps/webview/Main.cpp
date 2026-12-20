// The client as a module for JavaScript: what the TypeScript SDK calls. There
// is no main(), and no state outside the instances it makes. All calls are made
// on one thread.

#include <emscripten/em_macros.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "RelayKvBackend.h"
#include "WasmPort.h"
#include "iv/base/PathText.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/client/AppClient.h"

namespace iv::webview {
namespace {

// One viewer: a client, the port it talks to, and the settings it keeps.
class Instance {
 public:
  // i_settings is the sections that the page was given, as
  // RelayKvBackend::sectionsOf reads them.
  Instance(const bool i_streams, const std::string_view i_settings)
      : m_backend(RelayKvBackend::sectionsOf(i_settings), &WasmPort::setting),
        m_store(kvstorage::Store::open(m_backend)),
        m_client(m_port, {.streams = i_streams, .store = &m_store}) {}
  Instance(const Instance&) = delete;
  Instance& operator=(const Instance&) = delete;
  // The page is told of the changes that wait, before it is let go.
  ~Instance() { m_store.flush(); }

  WasmPort& port() { return m_port; }
  logcat::AppClient& client() { return m_client; }
  kvstorage::Store& store() { return m_store; }
  RelayKvBackend& backend() { return m_backend; }

 private:
  // In the order they depend on each other: the client uses the store, which
  // uses the backend.
  WasmPort m_port;
  RelayKvBackend m_backend;
  kvstorage::Store m_store;
  logcat::AppClient m_client;
};

// Paths as JavaScript gives them: each in UTF-8, with a zero byte after it.
std::vector<std::filesystem::path> pathsOf(std::string_view i_text) {
  std::vector<std::filesystem::path> paths;
  while (!i_text.empty()) {
    const size_t end = i_text.find('\0');
    paths.push_back(base::PathText::fromUtf8(i_text.substr(0U, end)));
    i_text.remove_prefix(end == std::string_view::npos ? i_text.size()
                                                       : end + 1U);
  }
  return paths;
}

}  // namespace
}  // namespace iv::webview

extern "C" {

using iv::webview::Instance;

// Owned by the caller, until ivClientFree. The first state comes from within.
// i_settings is the settings sections: see RelayKvBackend::sectionsOf.
EMSCRIPTEN_KEEPALIVE Instance* ivClientNew(const uint32_t i_streams,
                                           const char* const i_settings,
                                           const size_t i_size) {
  auto* const instance = new Instance(i_streams != 0U, {i_settings, i_size});
  instance->client().pump();
  return instance;
}

// Not to be called from within another call.
EMSCRIPTEN_KEEPALIVE void ivClientFree(Instance* const i_instance) {
  delete i_instance;
}

EMSCRIPTEN_KEEPALIVE void ivClientIntent(Instance* const i_instance,
                                         const std::byte* const i_bytes,
                                         const size_t i_size) {
  i_instance->client().intent({i_bytes, i_size});
}

EMSCRIPTEN_KEEPALIVE void ivClientReceived(Instance* const i_instance,
                                           const uint32_t i_kind,
                                           const std::byte* const i_bytes,
                                           const size_t i_size) {
  i_instance->client().received(static_cast<iv::logcat::FrameKind>(i_kind),
                                {i_bytes, i_size});
}

EMSCRIPTEN_KEEPALIVE void ivClientClosed(Instance* const i_instance,
                                         const char* const i_why) {
  i_instance->client().closed(i_why);
}

EMSCRIPTEN_KEEPALIVE void ivClientPump(Instance* const i_instance) {
  i_instance->client().pump();
}

// Writes the settings that have waited for 0.5 s. The page calls it about twice
// a second.
EMSCRIPTEN_KEEPALIVE void ivClientTick(Instance* const i_instance) {
  i_instance->store().tick(std::chrono::steady_clock::now());
}

// Writes all settings that wait.
EMSCRIPTEN_KEEPALIVE void ivClientFlush(Instance* const i_instance) {
  i_instance->store().flush();
}

// Another page kept a settings section. i_bytes is its name, a zero byte, then
// its text. i_present is 0 if the section is gone.
EMSCRIPTEN_KEEPALIVE void ivClientSettingStored(Instance* const i_instance,
                                                const char* const i_bytes,
                                                const size_t i_size,
                                                const uint32_t i_present) {
  i_instance->backend().stored({i_bytes, i_size}, i_present != 0U);
}

EMSCRIPTEN_KEEPALIVE void ivClientFilesChosen(Instance* const i_instance,
                                              const uint32_t i_request,
                                              const char* const i_paths,
                                              const size_t i_size) {
  i_instance->port().filesChosen(i_request,
                                 iv::webview::pathsOf({i_paths, i_size}));
}

// i_path is null if the choice was given up.
EMSCRIPTEN_KEEPALIVE void ivClientFileNamed(Instance* const i_instance,
                                            const uint32_t i_request,
                                            const char* const i_path) {
  std::optional<std::filesystem::path> path;
  if (i_path != nullptr) {
    path = iv::base::PathText::fromUtf8(i_path);
  }
  i_instance->port().fileNamed(i_request, path);
}

// i_error is null if the file was copied.
EMSCRIPTEN_KEEPALIVE void ivClientFileCopied(Instance* const i_instance,
                                             const uint32_t i_request,
                                             const char* const i_error,
                                             const double i_bytes) {
  std::expected<uint64_t, iv::base::Error> result =
      static_cast<uint64_t>(i_bytes);
  if (i_error != nullptr) {
    result = std::unexpected(iv::base::Error{iv::base::ERROR_CODE_IO, i_error});
  }
  i_instance->port().fileCopied(i_request, result);
}

}  // extern "C"
