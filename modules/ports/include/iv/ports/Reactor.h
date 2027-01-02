#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/base/Waiter.h"

namespace iv::ports {

// A channel of one owner, such as a feature of a loop: the owner's id and its
// own number for the channel.
struct ChannelKey {
  uint32_t owner = 0U;
  uint32_t local = 0U;
};

// Where a channel goes: the adb server of this machine.
struct AdbServer {};

// Where a channel goes: a service of the helper that Reactor::serveFrom names
// for it. Each send is one message of the service, and each Received has one:
// only the two ends know what is in it. Opened says only that there is a
// helper. Reading cannot be paused, and Sent does not come.
struct HelperService {
  // The services that the app has.
  static constexpr std::string_view MIRROR = "mirror";

  std::string name;
};

// Where a channel goes: a new process of a program of this machine. What the
// channel sends goes to the process's input. Its output and its errors come in
// as one flow, unless separateErrors. Closed comes when the process ends, with
// its exit code. A close by the owner ends the process: it is asked to end,
// then killed after a short time. Not on the web.
struct Process {
  std::filesystem::path program;
  std::vector<std::string> words;  // after the program's name
  // Where it starts. Empty: where this program is.
  std::filesystem::path folder;
  // Names and values that it gets on top of the environment of this program.
  std::vector<std::pair<std::string, std::string>> environment;
  // Its errors come apart, as Received with errors.
  bool separateErrors = false;
  // The end of the channel ends the programs that it started too: its process
  // group (POSIX), or its job (Windows).
  bool ownGroup = false;
};

using Endpoint = std::variant<AdbServer, Process, HelperService>;

// The channel is open: bytes can be sent, and bytes come in.
struct Opened {
  ChannelKey channel;
};

// Bytes came in, in order.
struct Received {
  ChannelKey channel;
  std::vector<std::byte> bytes;
  // Of the error output of a process with separateErrors. Each output is in
  // order; the two are not in order with each other.
  bool errors = false;
  // Not bytes of the output: what a helper that serves says of its source.
  // bytes is then one byte, 1 for connected. See Reactor::serveAdbFrom.
  bool sourceStatus = false;
};

// All the bytes sent so far are written.
struct Sent {
  ChannelKey channel;
};

// The channel is closed: the other end closed it, it could not open, or it
// failed. A channel that the owner closes does not report this.
struct Closed {
  ChannelKey channel;
  std::optional<base::Error> error;  // none for an end of the other side
  // Of a process that ended by itself. None for a process that a signal
  // ended (see error), and for other channels.
  std::optional<int32_t> exitCode;
};

using IoEvent = std::variant<Opened, Received, Sent, Closed>;

// Gets the events of a reactor's channels, on the loop's thread.
class IoSink {
 public:
  virtual ~IoSink() = default;
  virtual void deliver(IoEvent i_event) = 0;
};

// Channels that never wait, and the waiter of the loop that runs them. Calls
// other than wake are made on the loop's thread. Events come to the sink only
// from wait, never from inside another call, so an owner can open, send and
// close while it handles an event.
class Reactor : public base::Waiter {
 public:
  // The sink must outlive the reactor's use. Call it before the first open.
  virtual void setSink(IoSink& i_sink) = 0;

  // Opened or Closed comes later. A key that is open must not be opened again.
  virtual void open(ChannelKey i_channel, const Endpoint& i_to) = 0;

  // Keeps what the channel cannot take yet. Sent comes when all of it is
  // written. Bytes sent before Opened wait for it.
  virtual void send(ChannelKey i_channel, std::vector<std::byte> i_bytes) = 0;

  // The process of the channel sees the end of its input, once what was sent
  // before is written. Later sends are dropped. Only a process channel can do
  // this: the others ignore it, as does a reactor with no processes.
  virtual void closeInput(ChannelKey /*i_channel*/) {}

  // Received does not come while reading is paused. A channel starts reading.
  virtual void pauseRead(ChannelKey i_channel) = 0;
  virtual void resumeRead(ChannelKey i_channel) = 0;

  // Closes the channel at once, dropping what was not written. No event of it
  // comes after this. A key that is not open is ignored.
  virtual void close(ChannelKey i_channel) = 0;

  // Where the channels to AdbServer go: to the server of this machine, or,
  // remote, through the helper that serveAdbFrom names. Each open one closes,
  // with Closed. Remote, with no helper, a channel to AdbServer cannot open.
  // A reactor with no processes ignores both.
  virtual void useAdb(bool /*i_remote*/) {}
  // The process channel of the helper of the remote adb server. It runs. Its
  // output is the reactor's from now on; its errors and its end still come to
  // the sink.
  virtual void serveAdbFrom(ChannelKey /*i_helper*/) {}
  // The same for the channels to a HelperService of this name. One helper can
  // serve adb and several services. None: no helper serves it. Each open
  // channel to the service closes, with Closed, unless its helper stays.
  virtual void serveFrom(const std::string& /*i_service*/,
                         std::optional<ChannelKey> /*i_helper*/) {}
};

}  // namespace iv::ports
