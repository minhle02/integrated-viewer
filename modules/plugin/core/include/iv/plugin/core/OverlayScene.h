#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "iv/plugin/core/CustomCanvas.h"

namespace iv::plugin {

enum ShapeKind : uint8_t {
  SHAPE_KIND_LINE = 0,
  SHAPE_KIND_RECT,
  SHAPE_KIND_CIRCLE,
  SHAPE_KIND_TEXT,
  SHAPE_KIND_MAX,
};

// A shape on the overlay. Positions and the radius are in display pixels; the
// width of a line and the size of text are in UI units.
struct Shape {
  ShapeKind kind = SHAPE_KIND_LINE;
  float x = 0.0F;  // a line's first point, a rectangle's corner, a circle's
  float y = 0.0F;  // center, the top left corner of text
  // A line: its second point. A rectangle: its width and height.
  float x2 = 0.0F;
  float y2 = 0.0F;
  float radius = 0.0F;  // a circle
  std::string text;
  DrawStyle style;
  float alpha = 1.0F;  // from 0 to 1
};

// The shapes of one plugin, in the order of its calls.
struct Drawing {
  std::vector<Shape> shapes;
  bool visible = true;
};

enum PointerKind : uint8_t {
  POINTER_KIND_PRESS = 0,
  POINTER_KIND_MOVE,
  POINTER_KIND_RELEASE,
  POINTER_KIND_WHEEL,
  POINTER_KIND_HOVER,  // a move with no button
  POINTER_KIND_MAX,
};

// The mouse on the picture, in display pixels.
struct PointerEvent {
  PointerKind kind = POINTER_KIND_MOVE;
  float x = 0.0F;
  float y = 0.0F;
  float steps = 0.0F;  // a wheel: as ui.mouse() gives them, down is positive

  bool operator==(const PointerEvent&) const = default;
};

enum CaptureKind : uint8_t {
  CAPTURE_KIND_EVENTS = 0,  // overlay.capture(): the plugin reads the events
  CAPTURE_KIND_REGION,      // overlay.selectRegion()
  CAPTURE_KIND_POINT,       // overlay.selectPoint()
  CAPTURE_KIND_MAX,
};

enum CaptureEnd : uint8_t {
  CAPTURE_END_CANCELLED = 0,
  CAPTURE_END_NO_DEVICE,
  CAPTURE_END_SELECTED,  // a selection that the user made
  CAPTURE_END_MAX,
};

// A rectangle in display pixels. A point has no size.
struct SelectionBox {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;

  bool operator==(const SelectionBox&) const = default;
};

// How a capture ended, until the plugin reads it.
struct CaptureResult {
  CaptureEnd end = CAPTURE_END_CANCELLED;
  SelectionBox box;  // of CAPTURE_END_SELECTED
};

// The one overlay of all plugins: the shapes of each plugin, apart, and the one
// capture of the input. The host owns it; each plugin works on its own slot.
// Used on the UI thread only.
class OverlayScene {
 public:
  static constexpr size_t MOST_SHAPES = 4096U;
  static constexpr size_t MOST_EVENTS = 256U;

  // The capture that has the input now.
  struct Capture {
    uint64_t id = 0U;
    uint32_t slot = 0U;
    uint64_t task = 0U;  // the task that made it, which ends it when it ends
    CaptureKind kind = CAPTURE_KIND_EVENTS;
    std::deque<PointerEvent> events;  // of CAPTURE_KIND_EVENTS
    // A selection: where the drag started, and where the mouse is now.
    std::optional<PointerEvent> from;
    std::optional<PointerEvent> at;
  };

  // A drawing for each slot. The shapes of slots that stay are kept.
  void resize(size_t i_slots);
  size_t slots() const;
  const Drawing& drawing(uint32_t i_slot) const;
  // False: the plugin has MOST_SHAPES already.
  bool add(uint32_t i_slot, Shape i_shape);
  void clear(uint32_t i_slot);
  void clearAll();
  void setVisible(uint32_t i_slot, bool i_visible);
  // Changes each time a shape changes, so that a painter that keeps them knows.
  uint64_t version() const;

  // The overlay button. A hidden overlay ends the capture.
  void setShown(bool i_shown);
  bool shown() const;

  // The mouse over the picture, in display pixels, or none.
  void setMouse(std::optional<PointerEvent> i_mouse);
  const std::optional<PointerEvent>& mouse() const;

  // A new capture of the slot's task, or none when another has the input.
  std::optional<uint64_t> startCapture(uint32_t i_slot, uint64_t i_task,
                                       CaptureKind i_kind);
  const std::optional<Capture>& capture() const;
  // An event of the mouse on the picture. True: the capture takes it, and the
  // device must not get it. The answer of a gesture is the one of its press.
  // A selection shorter than i_shortest display pixels is a click.
  bool pointer(const PointerEvent& i_event, float i_shortest);
  // The next event of the capture, if one waits.
  std::optional<PointerEvent> takeEvent(uint64_t i_capture);
  bool hasEvent(uint64_t i_capture) const;
  // How the capture ended, once it has.
  std::optional<CaptureResult> result(uint64_t i_capture) const;
  void forget(uint64_t i_capture);
  // Ends the capture that has the input, if any.
  void endCapture(CaptureEnd i_end);
  // Ends the capture i_capture, if it is the one that has the input.
  void release(uint64_t i_capture);
  // Ends the capture of the slot's task, or of the slot.
  void endCaptureOfTask(uint32_t i_slot, uint64_t i_task);
  void endCaptureOf(uint32_t i_slot);
  // The slot stops: its shapes, its capture and its results go.
  void dropSlot(uint32_t i_slot);
  // The rectangle of a selection that is being dragged, in display pixels.
  std::optional<SelectionBox> selection() const;

 private:
  void finish(CaptureResult i_result);
  void push(Capture& o_capture, const PointerEvent& i_event);

  std::vector<Drawing> m_drawings;
  uint64_t m_version = 0U;
  bool m_shown = true;
  std::optional<PointerEvent> m_mouse;
  std::optional<Capture> m_capture;
  uint64_t m_lastCapture = 0U;
  // The captures that ended and that a plugin may still read, with their slot.
  struct Ended {
    uint32_t slot = 0U;
    CaptureResult result;
  };
  std::unordered_map<uint64_t, Ended> m_ended;
  // A gesture that is down, and whether the capture took its press.
  bool m_down = false;
  bool m_downTaken = false;
  // A drag of a selection shorter than this, in display pixels, is a click.
  float m_shortest = 0.0F;
};

}  // namespace iv::plugin
