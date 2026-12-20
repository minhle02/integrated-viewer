#pragma once

#include "iv/kvstorage/Store.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"
#include "iv/terminal/api/Shell.h"
#include "iv/terminal/app/TerminalCmd.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/core/Feed.h"

namespace iv::terminal {

// Carries out the app's commands: those about a shell go to the shell service,
// the notes to the feed, the groups to the store, and the retry to the devices.
class TerminalEffects final
    : public mvu::EffectRunner<TerminalCmd, TerminalMsg> {
 public:
  // All must outlive this object. i_store may be null: nothing is then kept.
  TerminalEffects(Shell& o_shell, ports::DeviceService& o_devices, Feed& o_feed,
                  kvstorage::Store* const o_store);

  void run(const TerminalCmd& i_cmd,
           const mvu::Dispatch<TerminalMsg>& i_dispatch) override;

 private:
  Shell& m_shell;
  ports::DeviceService& m_devices;
  Feed& m_feed;
  kvstorage::Store* m_store;
};

}  // namespace iv::terminal
