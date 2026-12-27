#include "iv/scrcpy/app/MirrorScrcpyChannel.h"

#include <utility>
#include <variant>

#include "iv/scrcpy/app/MirrorUpdate.h"

namespace iv::scrcpy {
namespace {

// The numbers of the plugins are not those of Android: they are mapped.
KeyAction keyActionOf(const plugin::KeyAction i_action) {
  return i_action == plugin::KEY_ACTION_UP ? KEY_ACTION_UP : KEY_ACTION_DOWN;
}

TouchAction touchActionOf(const plugin::TouchAction i_action) {
  switch (i_action) {
    case plugin::TOUCH_ACTION_MOVE:
      return TOUCH_ACTION_MOVE;
    case plugin::TOUCH_ACTION_UP:
      return TOUCH_ACTION_UP;
    case plugin::TOUCH_ACTION_DOWN:
    case plugin::TOUCH_ACTION_MAX:
      break;
  }
  return TOUCH_ACTION_DOWN;
}

}  // namespace

MirrorScrcpyChannel::MirrorScrcpyChannel(
    mvu::Dispatch<MirrorMsg> i_dispatch,
    std::function<const MirrorState&()> i_state)
    : m_dispatch(std::move(i_dispatch)), m_state(std::move(i_state)) {}

bool MirrorScrcpyChannel::ready() const {
  return std::holds_alternative<MirrorRunning>(m_state().phase);
}

plugin::ScreenInfo MirrorScrcpyChannel::display() const {
  const VideoSize size = MirrorUpdate::displaySize(m_state());
  return {size.width, size.height};
}

void MirrorScrcpyChannel::key(const plugin::KeyAction i_action,
                              const uint32_t i_code) {
  m_dispatch.send(PluginKey{keyActionOf(i_action), i_code});
}

void MirrorScrcpyChannel::touch(const plugin::TouchAction i_action,
                                const float i_x, const float i_y,
                                const uint64_t i_pointer) {
  m_dispatch.send(PluginTouch{touchActionOf(i_action), i_x, i_y, i_pointer});
}

void MirrorScrcpyChannel::text(std::string i_utf8) {
  m_dispatch.send(PluginText{std::move(i_utf8)});
}

}  // namespace iv::scrcpy
