// The client as a module for JavaScript: what the TypeScript SDK calls. There
// is no main(), and no state outside the instances it makes. All calls are made
// on one thread.

#include <emscripten/em_macros.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "WasmPort.h"
#include "iv/base/PathText.h"
#include "iv/logcat/client/AppClient.h"

namespace iv::webview {
namespace {

// One viewer: a client and the port it talks to.
class Instance {
 public:
  explicit Instance(const bool i_streams)
      : m_client(m_port, {.streams = i_streams}) {}

  WasmPort& port() { return m_port; }
  logcat::AppClient& client() { return m_client; }

 private:
  WasmPort m_port;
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
EMSCRIPTEN_KEEPALIVE Instance* ivClientNew(const uint32_t i_streams) {
  auto* const instance = new Instance(i_streams != 0U);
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
