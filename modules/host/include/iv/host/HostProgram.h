#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

#include "iv/base/Log.h"
#include "iv/host/Frame.h"
#include "iv/host/FrameWriter.h"
#include "iv/host/HostEngine.h"
#include "iv/host/ProgressPacer.h"
#include "iv/host/ReadLoop.h"
#include "iv/host/VirtualFileSystem.h"
#include "iv/io/DeviceLoop.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/PipeIn.h"
#include "iv/ports/PipeOut.h"
#include "iv/ports/TempFileStore.h"

namespace iv::host {

struct HostSettings {
  uint32_t threads = 4U;  // that read and parse, at least 1
  // How long an open waits for a file that is not complete: no longer than
  // that, or for ever.
  std::optional<std::chrono::milliseconds> openTimeout;
  uint8_t logLevel = IV_LOG_LEVEL_WARNING;  // the most chatty that is sent
  uint32_t maxFrameBytes = MAX_FRAME_BYTES;
  // The least time between two sends of progress alone: see ProgressPacer.
  std::chrono::milliseconds progressInterval{200};
};

// The devices of this machine, and where the logs of their streams are
// written. A viewer may then stream, and read what was streamed.
struct StreamPorts {
  ports::DeviceService* devices = nullptr;
  ports::TempFileStore* captures = nullptr;
  // The loop of the device features, not started yet: the program adds the
  // streams to it, starts it, and stops it before the streams end.
  io::DeviceLoop* loop = nullptr;
};

// What the caller decides on: the machine that the program may reach.
struct HostPorts {
  ports::CacheStore* caches = nullptr;  // none: files are read as text
  // The files of this machine, which a viewer may then name. None: it may
  // name only the files the host serves.
  ports::FileSystem* disk = nullptr;
  // Streams of the devices. None: a request for one is answered with an error.
  StreamPorts streams;
};

// The program that holds one engine for a host at the other end of two pipes:
// the host's frames in, the engine's events and the logs out. It runs until the
// input ends or the output breaks, then ends in order.
class HostProgram {
 public:
  // The pipes and the ports must outlive this object.
  HostProgram(ports::PipeIn& i_in, ports::PipeOut& i_out, HostPorts i_ports,
              const HostSettings& i_settings);
  HostProgram(const HostProgram&) = delete;
  HostProgram& operator=(const HostProgram&) = delete;

  // Serves the host until the program is over, and returns the exit code: 0 if
  // the input ended, 1 if a read or a write failed or a frame of the host was
  // wrong. Once: not to be called again.
  int run();

 private:
  void onFrame(Frame i_frame);
  void onFilesMessage(const Frame& i_frame);
  void onStreamMessage(const Frame& i_frame);
  void onEnd(const std::optional<base::Error>& i_why);
  // Sends the waiting events of the engine, in the order they came, but for
  // progress that must wait: the pacing thread sends it when it is due.
  void pump();
  // Tells the pacing thread when the waiting progress is due, if any is.
  void setDue(std::optional<ProgressPacer::Clock::time_point> i_due);
  // The pacing thread: pumps when the waiting progress is due.
  void pace(const std::stop_token& i_stop);
  // The same for the news of the streams. Apart from pump, which takes the
  // engine's locks: the streams call the engine, and so may be the one that
  // wakes it.
  void pumpStreams();
  // The first call sets the exit code, and wakes run.
  void finish(int i_code);

  ports::PipeIn& m_in;
  ports::PipeOut& m_out;
  HostPorts m_ports;
  HostSettings m_settings;

  std::mutex m_mutex;
  std::condition_variable m_finished;
  std::optional<int> m_code;  // set when the program is over

  std::shared_ptr<FrameWriter> m_writer;
  std::unique_ptr<VirtualFileSystem> m_files;
  std::mutex m_pumpMutex;  // also guards m_engine and m_pacer
  std::unique_ptr<HostEngine> m_engine;
  ProgressPacer m_pacer;
  std::mutex m_dueMutex;  // guards m_due
  std::condition_variable_any m_dueChanged;
  std::optional<ProgressPacer::Clock::time_point> m_due;
  std::jthread m_pacing;
  std::mutex m_streamMutex;  // guards m_streams, and the order of its news
  std::unique_ptr<logcat::CaptureService> m_streams;  // if there are streams
  std::unique_ptr<ReadLoop> m_loop;
};

}  // namespace iv::host
