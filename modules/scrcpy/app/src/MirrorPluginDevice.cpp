#include "iv/scrcpy/app/MirrorPluginDevice.h"

#include <utility>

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

MirrorPluginDevice::MirrorPluginDevice(mvu::Dispatch<MirrorMsg> i_dispatch)
    : m_dispatch(std::move(i_dispatch)) {}

void MirrorPluginDevice::key(const plugin::KeyAction i_action,
                             const uint32_t i_code) {
  m_dispatch.send(PluginKey{keyActionOf(i_action), i_code});
}

void MirrorPluginDevice::touch(const plugin::TouchAction i_action,
                               const float i_x, const float i_y,
                               const uint32_t i_finger) {
  m_dispatch.send(PluginTouch{touchActionOf(i_action), i_x, i_y, i_finger});
}

void MirrorPluginDevice::text(std::string i_utf8) {
  m_dispatch.send(PluginText{std::move(i_utf8)});
}

void MirrorPluginDevice::shell(std::string i_command) {
  m_dispatch.send(PluginShell{std::move(i_command)});
}

}  // namespace iv::scrcpy
