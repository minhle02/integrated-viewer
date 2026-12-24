#pragma once

#include <memory>

#include "Wiring.h"
#include "iv/platform/BrowserRemote.h"
#include "iv/platform/RemoteFilePicker.h"
#include "iv/platform/RemoteHostFiles.h"
#include "iv/ui/Window.h"

namespace iv::web {

// A page whose host runs the engine, reached through window.ivRemote. The files
// are the host's: it chooses them, and may list and save them. There are no
// devices.
class RemoteWiring final : public Wiring {
 public:
  // i_window must outlive this object.
  explicit RemoteWiring(ui::Window& i_window);

  logcat::Engine& engine() override { return *m_engine; }
  void chooseFiles(logcat::Host::FilesDone i_done) override;
  void addVolumes(logcat::Volumes& o_volumes) override;
  logcat::Streamer* streamer() override { return nullptr; }
  ports::DeviceService* devices() override { return nullptr; }
  ports::TempFileStore* captures() override { return nullptr; }

 private:
  ui::Window& m_window;
  std::unique_ptr<platform::BrowserRemote> m_remote;
  std::unique_ptr<platform::RemoteFilePicker> m_picker;
  std::unique_ptr<platform::RemoteHostFiles> m_hostFiles;
  // Last, as it uses what is above.
  std::unique_ptr<logcat::Engine> m_engine;
};

}  // namespace iv::web
