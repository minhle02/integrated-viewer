#pragma once

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/app/Host.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/TempFileStore.h"

namespace iv::web {

// What differs between a page that runs its own engine and one whose host runs
// it: the engine, the files to choose and to show, and whether there are
// devices. A page gets one of the two, once.
class Wiring {
 public:
  virtual ~Wiring() = default;

  virtual logcat::Engine& engine() = 0;

  // As Host::chooseFiles, but the caller wakes the window for the answer.
  virtual void chooseFiles(logcat::Host::FilesDone i_done) = 0;

  // Adds the volumes the explorer shows on this page. This object must outlive
  // them.
  virtual void addVolumes(logcat::Volumes& o_volumes) = 0;

  // The way to the page's devices, or null where it has none.
  virtual logcat::Streamer* streamer() = 0;

  // The devices that the streamer streams from, for the device bar, or null
  // where the page has none.
  virtual ports::DeviceService* devices() = 0;

  // The captures that the streamer writes, which a fork reads, or null where
  // the page has no devices.
  virtual ports::TempFileStore* captures() = 0;
};

}  // namespace iv::web
