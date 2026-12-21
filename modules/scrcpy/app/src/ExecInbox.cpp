#include "iv/scrcpy/app/ExecInbox.h"

#include <utility>

namespace iv::scrcpy {

void ExecInbox::push(ShellDone i_done) {
  m_waiting.push_back(std::move(i_done));
}

std::vector<ShellDone> ExecInbox::take() {
  return std::exchange(m_waiting, {});
}

}  // namespace iv::scrcpy
