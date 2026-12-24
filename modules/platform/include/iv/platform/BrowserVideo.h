#pragma once

#include <emscripten/proxying.h>

#include <expected>
#include <mutex>
#include <optional>
#include <span>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/VideoPacket.h"
#include "iv/ports/VideoSink.h"

namespace iv::platform {

// A window of the page that is over the video, in Dear ImGui's units.
struct VideoHole {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

// Decodes with the browser's VideoDecoder and draws on a canvas over the page.
// Each BrowserVideo has its own decoder and its own canvas, named
// iv-video-<n>: n is the lowest number that no other has when it is made. The
// plugins' shapes are over the canvas of the lowest number. Web only.
//
// Only the main thread can reach the decoder, so push and reset give their work
// to that thread and do not wait for it. A busy page cannot stall the mirror.
class BrowserVideo final : public ports::VideoSink {
 public:
  // Takes its number, which names its canvas. Waits for the main thread.
  BrowserVideo();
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
  // canvas fills. The canvas is cut where the holes are, so that what is
  // under them shows: they may overlap, and may reach past the canvas. Any
  // thread, but the UI thread calls it.
  void place(float i_x, float i_y, float i_width, float i_height,
             float i_displayWidth, float i_displayHeight,
             std::span<const VideoHole> i_holes = {});
  void hide();

  // Called by BrowserVideo.js, on the main thread, when the decoder fails.
  void fail(const std::string& i_message);

 private:
  emscripten::ProxyingQueue m_queue;
  std::mutex m_mutex;
  std::optional<base::Error> m_error;  // set by the main thread
};

}  // namespace iv::platform
