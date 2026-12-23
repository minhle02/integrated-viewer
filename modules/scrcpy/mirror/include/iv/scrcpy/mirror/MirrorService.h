#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "iv/ports/DeviceLink.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/api/Mirror.h"
#include "iv/scrcpy/mirror/MirrorTimes.h"

namespace iv::scrcpy {

class DisplayRun;
class MirrorRun;
class PushRun;
class ShellRun;
class StreamRun;
struct MirrorContext;

// Runs the mirror of a device: copies the scrcpy server to it, starts it,
// reads its video into the sink, and sends it the control messages. One mirror
// runs at a time, and a start ends the one before. The threads are its own,
// not a pool's: they wait for the device nearly all the time.
//
// The destructor ends what runs, and waits for the threads.
class MirrorService final : public Mirror {
 public:
  // The link and the sink must outlive this object. i_sink may be null, where
  // there is no decoder: a start then ends with an error. i_server is the file
  // of the scrcpy server. i_wake is called when events are waiting, on any
  // thread. It must not throw.
  MirrorService(ports::DeviceLink& i_link, ports::VideoSink* const i_sink,
                std::vector<std::byte> i_server, std::function<void()> i_wake,
                const MirrorTimes& i_times = {});
  ~MirrorService() override;

  void start(const MirrorRequest& i_request) override;
  void stop() override;
  void send(ControlMessage i_message) override;
  void listDisplays(const std::string& i_serial,
                    const uint64_t i_ticket) override;
  void shell(const std::string& i_serial,
             const std::string& i_command) override;
  void exec(const std::string& i_serial, const std::string& i_command,
            const uint64_t i_ticket,
            const std::chrono::milliseconds i_time) override;
  void openStream(const std::string& i_serial,
                  std::shared_ptr<MirrorStream> i_stream,
                  const StreamTarget& i_target) override;
  void push(const std::string& i_serial, std::shared_ptr<MirrorPush> i_push,
            std::shared_ptr<const base::ByteSource> i_data,
            const std::string& i_path, uint32_t i_mode) override;
  void endDeviceWork() override;
  std::vector<MirrorEvent> drain() override;

 private:
  void emit(MirrorEvent i_event);

  std::vector<std::byte> m_server;
  std::function<void()> m_wake;
  std::unique_ptr<MirrorContext> m_context;

  std::mutex m_eventMutex;
  std::vector<MirrorEvent> m_events;

  std::mutex m_mutex;  // of the runs
  std::unique_ptr<MirrorRun> m_run;
  std::unique_ptr<DisplayRun> m_display;
  std::unique_ptr<ShellRun> m_shell;  // starts at the first command
  // The streams of the plugins. One goes once its threads have ended.
  std::vector<std::shared_ptr<StreamRun>> m_streams;
  std::unique_ptr<PushRun> m_pushes;  // starts at the first copy
};

}  // namespace iv::scrcpy
