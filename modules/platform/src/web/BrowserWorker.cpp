#include "iv/platform/BrowserWorker.h"

#include <emscripten/emscripten.h>

#include <vector>

// In BrowserWorker.js. From any thread.
extern "C" {
uint32_t ivWebWorkerStart(void* o_sink, const char* i_script, uint32_t i_length,
                          const char* const* i_args, uint32_t i_argCount,
                          const char* i_folder, const char* const* i_assets,
                          uint32_t i_assetCount);
void ivWebWorkerPost(uint32_t i_id, const char* i_bytes, uint32_t i_length);
void ivWebWorkerEndInput(uint32_t i_id);
void ivWebWorkerTerminate(uint32_t i_id);

// Called by BrowserWorker.js, on the main thread.
EMSCRIPTEN_KEEPALIVE void ivWebWorkerOutput(void* const o_sink,
                                            const void* const i_bytes,
                                            const uint32_t i_length) {
  static_cast<iv::platform::BrowserWorkerSink*>(o_sink)->output(
      std::span(static_cast<const std::byte*>(i_bytes), i_length));
}

EMSCRIPTEN_KEEPALIVE void ivWebWorkerError(void* const o_sink,
                                           const char* const i_line) {
  static_cast<iv::platform::BrowserWorkerSink*>(o_sink)->errorLine(i_line);
}

// The Worker called close().
EMSCRIPTEN_KEEPALIVE void ivWebWorkerClosed(void* const o_sink,
                                            const int32_t i_code) {
  static_cast<iv::platform::BrowserWorkerSink*>(o_sink)->ended(i_code, {});
}

// An error that the Worker did not catch ended it.
EMSCRIPTEN_KEEPALIVE void ivWebWorkerFailed(void* const o_sink,
                                            const char* const i_why) {
  static_cast<iv::platform::BrowserWorkerSink*>(o_sink)->ended(std::nullopt,
                                                               i_why);
}

}  // extern "C"

namespace iv::platform {
namespace {

std::vector<const char*> pointersOf(
    const std::span<const std::string> i_texts) {
  std::vector<const char*> pointers;
  pointers.reserve(i_texts.size());
  for (const std::string& text : i_texts) {
    pointers.push_back(text.c_str());
  }
  return pointers;
}

}  // namespace

uint32_t BrowserWorker::start(BrowserWorkerSink& o_sink,
                              const std::string_view i_script,
                              const std::span<const std::string> i_args,
                              const std::string& i_folder,
                              const std::span<const std::string> i_assets) {
  const std::vector<const char*> args = pointersOf(i_args);
  const std::vector<const char*> assets = pointersOf(i_assets);
  return ivWebWorkerStart(&o_sink, i_script.data(),
                          static_cast<uint32_t>(i_script.size()), args.data(),
                          static_cast<uint32_t>(args.size()), i_folder.c_str(),
                          assets.data(), static_cast<uint32_t>(assets.size()));
}

void BrowserWorker::post(const uint32_t i_id, const std::string_view i_bytes) {
  ivWebWorkerPost(i_id, i_bytes.data(), static_cast<uint32_t>(i_bytes.size()));
}

void BrowserWorker::endInput(const uint32_t i_id) { ivWebWorkerEndInput(i_id); }

void BrowserWorker::terminate(const uint32_t i_id) {
  ivWebWorkerTerminate(i_id);
}

}  // namespace iv::platform
