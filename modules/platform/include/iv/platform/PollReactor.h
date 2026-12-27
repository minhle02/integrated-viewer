#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/base/Error.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {

struct ChildProcess;

// The reactor of desktop: sockets that do not wait, and one poll for all of
// them and for a wake pair. A wait reads at most READ_PIECE bytes from each
// channel, so that a busy channel does not hold the others back.
//
// A process channel is a child process. While one runs, or ends, a wait
// returns after PROCESS_CHECK at most, to see whether it ended: the end of
// its output is not its end, because a process that it started may hold the
// output open. On Windows, where a pipe cannot be polled, that pass also reads
// and writes the pipes. While they move bytes, a wait returns after PIPE_BUSY.
class PollReactor final : public ports::Reactor {
 public:
  static constexpr size_t READ_PIECE = size_t{64U} * 1024U;
  static constexpr std::chrono::milliseconds PROCESS_CHECK{50};
  // The check while pipes move bytes, and how long after the last bytes.
  static constexpr std::chrono::milliseconds PIPE_BUSY{1};
  static constexpr std::chrono::milliseconds PIPE_BUSY_FOR{100};
  // From the request to end to the kill, for a process that the owner closes.
  static constexpr std::chrono::milliseconds STOP_GRACE{500};

  // i_adbPort is the port of the adb server on this machine.
  static std::expected<std::unique_ptr<PollReactor>, base::Error> make(
      uint16_t i_adbPort);

  PollReactor(const PollReactor&) = delete;
  PollReactor& operator=(const PollReactor&) = delete;
  ~PollReactor() override;

  void wait(std::optional<base::Clock::time_point> i_deadline) override;
  void wake() override;

  void setSink(ports::IoSink& i_sink) override;
  void open(ports::ChannelKey i_channel, const ports::Endpoint& i_to) override;
  void send(ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override;
  void closeInput(ports::ChannelKey i_channel) override;
  void pauseRead(ports::ChannelKey i_channel) override;
  void resumeRead(ports::ChannelKey i_channel) override;
  void close(ports::ChannelKey i_channel) override;

 private:
  struct Channel {
    ports::ChannelKey key;
    int64_t socket = -1;  // to poll; -1 for a process that cannot be polled
    bool connecting = false;
    bool paused = false;
    bool dead = false;  // closed in this wait, to be removed
    std::deque<std::vector<std::byte>> out;
    size_t outTaken = 0U;  // of out.front()
    // A process channel: its process, until it ends.
    std::shared_ptr<ChildProcess> child;
    bool outputEnded = false;
    // The error output of a process whose errors come apart: the end to poll,
    // as socket. errorsEnded: none comes, or it ended.
    int64_t errorSocket = -1;
    bool errorsEnded = true;
    // The owner ended the input: it ends once out is written.
    bool inputEnds = false;
    bool inputClosed = false;
  };

  // A process of a channel that closed, until it ends.
  struct Ending {
    std::shared_ptr<ChildProcess> child;
    base::Clock::time_point killAt;
  };

  // i_wake is the reading end and the writing end of a wake pair.
  PollReactor(uint16_t i_adbPort, std::pair<int64_t, int64_t> i_wake);

  Channel* find(ports::ChannelKey i_channel);

  void openProcess(ports::ChannelKey i_channel, const ports::Process& i_to);
  // Writes what waits, until the socket takes no more.
  void flush(Channel& o_channel);
  // Ends the input of a process when the owner asked and all is written.
  void endInputIfWritten(Channel& o_channel);
  void readOnce(Channel& o_channel);
  void readErrorsOnce(Channel& o_channel);
  // Reads each output of a process channel once, where it can.
  void readProcess(Channel& o_channel);
  // Writes and reads the pipes of a process that cannot be polled.
  void servicePipes(Channel& o_channel);
  void fail(Channel& o_channel, std::optional<base::Error> i_error);
  // Closes the socket or the process of a channel.
  void release(Channel& o_channel);
  // Ends the channels whose process ended, and kills the processes of closed
  // channels after their grace. Also reads and writes the pipes that cannot
  // be polled.
  void checkProcesses();
  bool hasProcesses() const;
  // Closes and removes the channels that failed.
  void sweep();
  void deliverPending();

  uint16_t m_adbPort;
  int64_t m_wakeReader;
  int64_t m_wakeWriter;
  ports::IoSink* m_sink = nullptr;
  std::vector<Channel> m_channels;
  std::vector<Ending> m_ending;
  std::vector<ports::IoEvent> m_pending;  // to deliver from the next wait
  std::vector<std::byte> m_buffer;
  base::Clock::time_point m_pipesBusyUntil{};
};

}  // namespace iv::platform
