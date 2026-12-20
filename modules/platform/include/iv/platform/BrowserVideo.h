#pragma once

#include <emscripten/proxying.h>

#include <expected>
#include <mutex>
#include <optional>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/VideoPacket.h"
#include "iv/ports/VideoSink.h"

namespace iv::platform {

// Decodes with the browser's VideoDecoder and draws on a canvas over the page.
// Web only.
//
// Only the main thread can reach the decoder, so push and reset give their work
// to that thread and do not wait for it. A busy page cannot stall the mirror.
class BrowserVideo final : public ports::VideoSink {
 public:
  BrowserVideo() = default;
  BrowserVideo(const BrowserVideo&) = delete;
  BrowserVideo& operator=(const BrowserVideo&) = delete;
  // Waits for the main thread, so that no work of this object is left there.
  ~BrowserVideo() override;

  // Whether the browser has VideoDecoder.
  static bool isOffered();

  // Called on the mirror thread. Gives the packet to the main thread, without a
  // wait. Returns the error of an earlier packet, if the browser could not
  // decode it.
  std::expected<void, base::Error> push(ports::VideoPacket i_packet) override;
  void reset() override;  // on the mirror thread too, without a wait

  // Puts the canvas at a rectangle in Dear ImGui's units. i_displayWidth and
  // i_displayHeight are the size of Dear ImGui's display, which the page's
  // canvas fills. Any thread, but the UI thread calls it.
  void place(float i_x, float i_y, float i_width, float i_height,
             float i_displayWidth, float i_displayHeight);
  void hide();

  // Called by BrowserVideo.js, on the main thread, when the decoder fails.
  void fail(const std::string& i_message);

 private:
  emscripten::ProxyingQueue m_queue;
  std::mutex m_mutex;
  std::optional<base::Error> m_error;  // set by the main thread
};

}  // namespace iv::platform
