#include "iv/terminal/app/TerminalEffects.h"

#include <utility>
#include <variant>

#include "iv/mvu/Overloaded.h"
#include "iv/terminal/app/QuickSettings.h"

namespace iv::terminal {

TerminalEffects::TerminalEffects(Shell& o_shell,
                                 ports::DeviceService& o_devices, Feed& o_feed,
                                 kvstorage::Store* const o_store)
    : m_shell(o_shell),
      m_devices(o_devices),
      m_feed(o_feed),
      m_store(o_store) {}

void TerminalEffects::run(const TerminalCmd& i_cmd,
                          const mvu::Dispatch<TerminalMsg>& /*i_dispatch*/) {
  std::visit(
      mvu::Overloaded{
          [this](const StartShell& i_start) {
            if (!i_start.keepScreen) {
              // Before the start, so that the old shell's late output is
              // dropped, and a reader that waits for room is let go.
              m_feed.reset(i_start.request.ticket);
            }
            m_shell.start(i_start.request);
          },
          [this](const StopShell&) { m_shell.stop(); },
          [this](const WriteShell& i_write) { m_shell.write(i_write.bytes); },
          [this](const ResizeShell& i_size) {
            m_shell.resize(i_size.cols, i_size.rows);
          },
          [this](const RestartAdbd& i_restart) {
            m_shell.restartAdbd(i_restart.serial, i_restart.user,
                                i_restart.ticket);
          },
          [this](const Note& i_note) {
            m_feed.note(i_note.ticket, i_note.text, i_note.error);
          },
          [this](const SaveQuick& i_save) {
            if (m_store != nullptr) {
              QuickSettings::write(*m_store, i_save.groups, i_save.open);
            }
          },
          [this](const RetryDevices&) { m_devices.retry(); },
      },
      i_cmd);
}

}  // namespace iv::terminal
