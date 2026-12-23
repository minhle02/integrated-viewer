#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>

#include "MirrorContext.h"
#include "iv/ports/ProcessChannel.h"
#include "iv/scrcpy/api/MirrorStream.h"

namespace iv::scrcpy {

// One stream of a device. A thread opens the connection and reads it into the
// stream. A second thread sends what the app gives, from the first bytes or the
// end of the input.
//
// The UI thread must never wait for these threads: on the web, they wait for
// that thread to reach the device. So the service lets a run go only once it
// has finished. The destructor waits for the threads.
class StreamRun : public std::enable_shared_from_this<StreamRun> {
 public:
  static std::shared_ptr<StreamRun> start(
      const MirrorContext& i_context, std::string i_serial,
      std::shared_ptr<MirrorStream> i_stream, StreamTarget i_target);

  StreamRun(const MirrorContext& i_context, std::string i_serial,
            std::shared_ptr<MirrorStream> i_stream, StreamTarget i_target);
  StreamRun(const StreamRun&) = delete;
  StreamRun& operator=(const StreamRun&) = delete;
  ~StreamRun();

  // Ends the stream with i_fault, and the connection. Does not wait.
  void end(StreamFault i_fault);
  // Its threads have ended: it can go without a wait.
  bool finished() const;

 private:
  void begin();
  void read();
  void send();
  void startSending();
  void cancel();

  MirrorContext m_context;
  std::string m_serial;
  std::shared_ptr<MirrorStream> m_stream;
  StreamTarget m_target;

  std::mutex m_mutex;
  std::shared_ptr<ports::ProcessChannel> m_channel;  // once open
  bool m_cancelled = false;
  bool m_wantSender = false;  // before the channel opened

  std::atomic<bool> m_readEnded{false};
  std::atomic<bool> m_sendEnded{true};  // no sender yet

  // Last, so that they end before what they use.
  std::jthread m_sender;
  std::jthread m_reader;
};

}  // namespace iv::scrcpy
