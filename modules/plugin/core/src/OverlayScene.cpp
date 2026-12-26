#include "iv/plugin/core/OverlayScene.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace iv::plugin {
namespace {

bool isMove(const PointerEvent& i_event) {
  return i_event.kind == POINTER_KIND_MOVE ||
         i_event.kind == POINTER_KIND_HOVER;
}

SelectionBox boxOf(const PointerEvent& i_from, const PointerEvent& i_to) {
  return {std::min(i_from.x, i_to.x), std::min(i_from.y, i_to.y),
          std::abs(i_to.x - i_from.x), std::abs(i_to.y - i_from.y)};
}

bool isShort(const PointerEvent& i_from, const PointerEvent& i_to,
             const float i_shortest) {
  return std::max(std::abs(i_to.x - i_from.x), std::abs(i_to.y - i_from.y)) <
         i_shortest;
}

}  // namespace

void OverlayScene::resize(const size_t i_slots) {
  m_drawings.resize(i_slots);
  ++m_version;
}

size_t OverlayScene::slots() const { return m_drawings.size(); }

const Drawing& OverlayScene::drawing(const uint32_t i_slot) const {
  return m_drawings.at(i_slot);
}

bool OverlayScene::add(const uint32_t i_slot, Shape i_shape) {
  Drawing& drawing = m_drawings.at(i_slot);
  if (drawing.shapes.size() >= MOST_SHAPES) {
    return false;
  }
  drawing.shapes.push_back(std::move(i_shape));
  ++m_version;
  return true;
}

void OverlayScene::clear(const uint32_t i_slot) {
  if (i_slot < m_drawings.size()) {
    m_drawings[i_slot].shapes.clear();
    ++m_version;
  }
}

void OverlayScene::clearAll() {
  for (Drawing& drawing : m_drawings) {
    drawing.shapes.clear();
  }
  ++m_version;
}

void OverlayScene::setVisible(const uint32_t i_slot, const bool i_visible) {
  Drawing& drawing = m_drawings.at(i_slot);
  if (drawing.visible != i_visible) {
    drawing.visible = i_visible;
    ++m_version;
  }
}

uint64_t OverlayScene::version() const { return m_version; }

void OverlayScene::setShown(const bool i_shown) {
  if (!i_shown) {
    endCapture(CAPTURE_END_CANCELLED);
  }
  if (m_shown != i_shown) {
    m_shown = i_shown;
    ++m_version;
  }
}

bool OverlayScene::shown() const { return m_shown; }

void OverlayScene::setMouse(std::optional<PointerEvent> i_mouse) {
  m_mouse = i_mouse;
}

const std::optional<PointerEvent>& OverlayScene::mouse() const {
  return m_mouse;
}

std::optional<uint64_t> OverlayScene::startCapture(const uint32_t i_slot,
                                                   const uint64_t i_task,
                                                   const CaptureKind i_kind) {
  if (m_capture) {
    return std::nullopt;
  }
  Capture capture;
  capture.id = ++m_lastCapture;
  capture.slot = i_slot;
  capture.task = i_task;
  capture.kind = i_kind;
  m_capture = std::move(capture);
  ++m_version;
  return m_capture->id;
}

const std::optional<OverlayScene::Capture>& OverlayScene::capture() const {
  return m_capture;
}

bool OverlayScene::pointer(const PointerEvent& i_event,
                           const float i_shortest) {
  bool taken = false;
  switch (i_event.kind) {
    case POINTER_KIND_PRESS:
      // The answer of the whole gesture is fixed here.
      m_down = true;
      m_downTaken = m_shown && m_capture.has_value();
      taken = m_downTaken;
      break;
    case POINTER_KIND_MOVE:
      taken = m_down && m_downTaken;
      break;
    case POINTER_KIND_RELEASE:
      taken = m_down && m_downTaken;
      m_down = false;
      m_downTaken = false;
      break;
    case POINTER_KIND_WHEEL:
    case POINTER_KIND_HOVER:
      taken = m_shown && m_capture.has_value();
      break;
    case POINTER_KIND_MAX:
      break;
  }
  // A capture that ended during a gesture that it took drops the rest of it.
  if (!taken || !m_capture) {
    return taken;
  }
  Capture& capture = *m_capture;
  if (capture.kind == CAPTURE_KIND_EVENTS) {
    push(capture, i_event);
    return true;
  }
  // A selection.
  m_shortest = i_shortest;
  switch (i_event.kind) {
    case POINTER_KIND_PRESS:
      capture.from = i_event;
      capture.at = i_event;
      ++m_version;
      break;
    case POINTER_KIND_MOVE:
      if (capture.from) {
        capture.at = i_event;
        ++m_version;
      }
      break;
    case POINTER_KIND_RELEASE:
      if (!capture.from) {
        break;
      }
      if (capture.kind == CAPTURE_KIND_POINT) {
        finish({CAPTURE_END_SELECTED, {i_event.x, i_event.y, 0.0F, 0.0F}});
      } else if (isShort(*capture.from, i_event, i_shortest)) {
        // A click: wait for a drag.
        capture.from.reset();
        capture.at.reset();
        ++m_version;
      } else {
        finish({CAPTURE_END_SELECTED, boxOf(*capture.from, i_event)});
      }
      break;
    case POINTER_KIND_WHEEL:
    case POINTER_KIND_HOVER:
    case POINTER_KIND_MAX:
      break;
  }
  return true;
}

void OverlayScene::push(Capture& o_capture, const PointerEvent& i_event) {
  std::deque<PointerEvent>& events = o_capture.events;
  // The moves that wait join into the last one.
  if (isMove(i_event) && !events.empty() &&
      events.back().kind == i_event.kind) {
    events.back() = i_event;
    return;
  }
  if (events.size() >= MOST_EVENTS) {
    // The oldest move goes. A press, a release and a wheel step never go.
    const auto move = std::ranges::find_if(events, isMove);
    if (move != events.end()) {
      events.erase(move);
    } else if (isMove(i_event)) {
      return;
    }
  }
  events.push_back(i_event);
}

std::optional<PointerEvent> OverlayScene::takeEvent(const uint64_t i_capture) {
  if (!m_capture || !hasEvent(i_capture)) {
    return std::nullopt;
  }
  const PointerEvent event = m_capture->events.front();
  m_capture->events.pop_front();
  return event;
}

bool OverlayScene::hasEvent(const uint64_t i_capture) const {
  return m_capture && m_capture->id == i_capture && !m_capture->events.empty();
}

std::optional<CaptureResult> OverlayScene::result(
    const uint64_t i_capture) const {
  const auto found = m_ended.find(i_capture);
  if (found == m_ended.end()) {
    return std::nullopt;
  }
  return found->second.result;
}

void OverlayScene::forget(const uint64_t i_capture) {
  m_ended.erase(i_capture);
}

void OverlayScene::finish(CaptureResult i_result) {
  if (!m_capture) {
    return;
  }
  m_ended[m_capture->id] = {m_capture->slot, i_result};
  m_capture.reset();
  ++m_version;
}

void OverlayScene::endCapture(const CaptureEnd i_end) {
  if (m_capture) {
    finish({i_end, {}});
  }
}

void OverlayScene::release(const uint64_t i_capture) {
  if (m_capture && m_capture->id == i_capture) {
    finish({CAPTURE_END_CANCELLED, {}});
  }
}

void OverlayScene::endCaptureOfTask(const uint32_t i_slot,
                                    const uint64_t i_task) {
  if (m_capture && m_capture->slot == i_slot && m_capture->task == i_task) {
    finish({CAPTURE_END_CANCELLED, {}});
  }
}

void OverlayScene::endCaptureOf(const uint32_t i_slot) {
  if (m_capture && m_capture->slot == i_slot) {
    finish({CAPTURE_END_CANCELLED, {}});
  }
}

void OverlayScene::dropSlot(const uint32_t i_slot) {
  endCaptureOf(i_slot);
  std::erase_if(m_ended, [i_slot](const auto& i_entry) {
    return i_entry.second.slot == i_slot;
  });
  clear(i_slot);
  if (i_slot < m_drawings.size()) {
    m_drawings[i_slot].visible = true;
  }
}

std::optional<SelectionBox> OverlayScene::selection() const {
  if (!m_capture || m_capture->kind != CAPTURE_KIND_REGION ||
      !m_capture->from || !m_capture->at ||
      isShort(*m_capture->from, *m_capture->at, m_shortest)) {
    return std::nullopt;
  }
  return boxOf(*m_capture->from, *m_capture->at);
}

}  // namespace iv::plugin
