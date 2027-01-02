#pragma once

#include <cstdint>

#include "iv/logcat/app/save/SaveMsg.h"
#include "iv/logcat/app/save/SaveOut.h"
#include "iv/logcat/app/save/SaveState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The save feature: asking where, writing, and what became of it. One save at
// a time.
class SaveUpdate {
 public:
  using State = SaveState;
  using Msg = SaveMsg;
  using Out = SaveOut;

  // Whether a save is under way: the user is naming the file, or it is written.
  static bool isBusy(const SaveState& i_state);

  // Whether a source saves now.
  static bool isSaving(const SaveState& i_state, uint64_t i_source);

  // How the files of a volume are saved.
  static SaveKind kindOf(const SaveState& i_state,
                         const ports::VolumeId i_volume);

  // Whether any files can be saved.
  static bool savesAny(const SaveState& i_state);

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
