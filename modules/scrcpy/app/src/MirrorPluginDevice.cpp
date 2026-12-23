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

plugin::ExecStatus execStatusOf(const ShellStatus i_status) {
  switch (i_status) {
    case SHELL_STATUS_OK:
      return plugin::EXEC_STATUS_OK;
    case SHELL_STATUS_TIMEOUT:
      return plugin::EXEC_STATUS_TIMEOUT;
    case SHELL_STATUS_NO_DEVICE:
      return plugin::EXEC_STATUS_NO_DEVICE;
    case SHELL_STATUS_FAILED:
    case SHELL_STATUS_MAX:
      break;
  }
  return plugin::EXEC_STATUS_FAILED;
}

}  // namespace

MirrorPluginDevice::MirrorPluginDevice(mvu::Dispatch<MirrorMsg> i_dispatch,
                                       ExecInbox& o_inbox)
    : m_dispatch(std::move(i_dispatch)), m_inbox(o_inbox) {}

void MirrorPluginDevice::key(const plugin::KeyAction i_action,
                             const uint32_t i_code) {
  m_dispatch.send(PluginKey{keyActionOf(i_action), i_code});
}

void MirrorPluginDevice::touch(const plugin::TouchAction i_action,
                               const float i_x, const float i_y,
                               const uint64_t i_pointer) {
  m_dispatch.send(PluginTouch{touchActionOf(i_action), i_x, i_y, i_pointer});
}

void MirrorPluginDevice::text(std::string i_utf8) {
  m_dispatch.send(PluginText{std::move(i_utf8)});
}

void MirrorPluginDevice::shell(std::string i_command) {
  m_dispatch.send(PluginShell{std::move(i_command)});
}

uint64_t MirrorPluginDevice::exec(std::string i_command,
                                  const std::chrono::milliseconds i_time) {
  const uint64_t ticket = ++m_lastTicket;
  m_dispatch.send(PluginExec{ticket, std::move(i_command), i_time});
  return ticket;
}

std::vector<plugin::ExecDone> MirrorPluginDevice::takeExecDone() {
  std::vector<plugin::ExecDone> out;
  for (ShellDone& done : m_inbox.take()) {
    out.push_back({done.ticket, execStatusOf(done.status),
                   std::move(done.output)});
  }
  return out;
}

}  // namespace iv::scrcpy
