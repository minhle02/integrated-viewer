#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace iv::platform {

// What a Worker of BrowserWorker gives. Called on the main thread of the page.
class BrowserWorkerSink {
 public:
  BrowserWorkerSink() = default;
  BrowserWorkerSink(const BrowserWorkerSink&) = delete;
  BrowserWorkerSink& operator=(const BrowserWorkerSink&) = delete;
  virtual ~BrowserWorkerSink() = default;

  // The bytes of one message of the Worker.
  virtual void output(std::span<const std::byte> i_bytes) = 0;
  // One call of console.error in the Worker.
  virtual void errorLine(std::string_view i_line) = 0;
  // The Worker ended: with a code when it called close(), else with the
  // reason. Nothing comes after this.
  virtual void ended(std::optional<int32_t> i_code, std::string_view i_why) = 0;
};

// The Workers of the page that run the helpers of the plugins. Web only. Any
// thread; each call waits for the main thread, where the Workers run.
class BrowserWorker {
 public:
  // Starts a Worker from the bytes of a script. Its first message is
  // { args, assets }: assets gives a URL for each path of i_assets, when the
  // page has a URL for the plugin's folder. 0: it did not start. The sink
  // must live until the Worker ends, or until terminate.
  static uint32_t start(BrowserWorkerSink& o_sink, std::string_view i_script,
                        std::span<const std::string> i_args,
                        const std::string& i_folder,
                        std::span<const std::string> i_assets);
  // One message to the Worker: an ArrayBuffer with the bytes.
  static void post(uint32_t i_id, std::string_view i_bytes);
  // The message null: the end of the input.
  static void endInput(uint32_t i_id);
  // Ends the Worker. Its sink hears nothing after this.
  static void terminate(uint32_t i_id);
};

}  // namespace iv::platform
