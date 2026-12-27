#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/adb/StreamUpdate.h"
#include "iv/adbdevicejobs/JobPush.h"
#include "iv/adbdevicejobs/JobStream.h"
#include "iv/base/ByteSource.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"

namespace iv::adbdevicejobs {

struct JobTimes {
  // How long a shell command may run, from its start.
  std::chrono::milliseconds shellLimit{30000};
  // How long a write of a stream may take, before the stream fails.
  std::chrono::milliseconds streamWrite{5000};
  // How long the device may take for a copy: to take a piece of the file, or
  // to answer after the last one.
  std::chrono::milliseconds copyLimit{30000};
  // How long the adb server may take to open a stream.
  std::chrono::milliseconds reply{10000};
};

// How a shell command whose output is wanted ended.
enum ShellStatus : uint8_t {
  SHELL_STATUS_OK = 0,
  SHELL_STATUS_TIMEOUT,    // it did not end in time
  SHELL_STATUS_NO_DEVICE,  // the app had no device to give it to: never from
                           // the hub
  SHELL_STATUS_FAILED,     // it did not start, or its connection broke
  SHELL_STATUS_MAX,
};

// The answer to a command whose output is wanted.
struct ShellDone {
  uint64_t ticket = 0U;
  ShellStatus status = SHELL_STATUS_OK;
  std::string output;  // what the command wrote, if OK
};

// The messages of the hub. Each names its client, the number that
// AdbDeviceJobsHub gave the client.

// A client is made.
struct JobsJoin {
  uint32_t client = 0U;
};

// A client ends: all its work ends, with no news.
struct JobsLeave {
  uint32_t client = 0U;
};

// A shell command. With reads, JobsShellDone tells its output.
struct JobsShell {
  uint32_t client = 0U;
  std::string serial;
  std::string command;
  bool reads = false;
  uint64_t ticket = 0U;
  std::chrono::milliseconds time{0};  // of a command that reads
};

struct JobsOpenStream {
  uint32_t client = 0U;
  uint32_t stream = 0U;  // the client's number
  std::string serial;
  StreamTarget target;
};

// Bytes for a stream, and maybe the end of its input after them.
struct JobsStreamWrite {
  uint32_t client = 0U;
  uint32_t stream = 0U;
  std::string bytes;
  bool inputEnds = false;
};

// The stream has too much output that waits, or room again.
struct JobsStreamFill {
  uint32_t client = 0U;
  uint32_t stream = 0U;
  bool full = false;
};

// The app closed the stream: its connection ends, with no news.
struct JobsStreamClose {
  uint32_t client = 0U;
  uint32_t stream = 0U;
};

// A copy of a file to the device.
struct JobsPush {
  uint32_t client = 0U;
  uint32_t copy = 0U;  // the client's number
  std::string serial;
  std::shared_ptr<const base::ByteSource> data;
  std::string path;
  uint32_t mode = 0U;
  uint32_t modified = 0U;  // in seconds
};

// The client's device changed or went: its streams and copies end, with no
// news. Its shell commands run to their end.
struct JobsEndClient {
  uint32_t client = 0U;
};

// The result of a task: a piece of the file of a copy was read. Empty: it
// could not be read.
struct JobsPieceRead {
  uint32_t client = 0U;
  uint32_t copy = 0U;
  std::vector<std::byte> bytes;
};

using AdbDeviceJobsMsg =
    std::variant<ports::IoEvent, io::TimerFired, JobsJoin, JobsLeave, JobsShell,
                 JobsOpenStream, JobsStreamWrite, JobsStreamFill,
                 JobsStreamClose, JobsPush, JobsEndClient, JobsPieceRead>;

// The news of the hub, for the clients.

struct JobsShellDone {
  uint32_t client = 0U;
  ShellDone done;
};

struct JobsStreamOpened {
  uint32_t client = 0U;
  uint32_t stream = 0U;
  bool separate = false;  // stderr apart, with an exit code
};

struct JobsStreamOutput {
  uint32_t client = 0U;
  uint32_t stream = 0U;
  StreamOutput output = STREAM_OUTPUT_STDOUT;
  std::vector<std::byte> bytes;
};

struct JobsStreamExited {
  uint32_t client = 0U;
  uint32_t stream = 0U;
  int32_t code = 0;
};

struct JobsStreamEnded {
  uint32_t client = 0U;
  uint32_t stream = 0U;
  StreamFault fault = STREAM_FAULT_NONE;
  std::string message;
};

// What was given with JobsStreamWrite is written: the next bytes may come.
struct JobsStreamSent {
  uint32_t client = 0U;
  uint32_t stream = 0U;
};

struct JobsCopyEnded {
  uint32_t client = 0U;
  uint32_t copy = 0U;
  PushStatus status = PUSH_STATUS_OK;
  std::string message;
};

using AdbDeviceJobsNews =
    std::variant<JobsShellDone, JobsStreamOpened, JobsStreamOutput,
                 JobsStreamExited, JobsStreamEnded, JobsStreamSent,
                 JobsCopyEnded>;

// What a number of a channel or a timer is for. Each piece of work takes a
// channel, base, and a timer, base + 1, when it begins, and gives them back
// when it ends.
enum JobPart : uint8_t {
  JOB_PART_COMMAND = 0,  // the shell command that runs
  JOB_PART_COPY,         // the copy that runs
  JOB_PART_STREAM,       // a stream
  JOB_PART_MAX,
};

struct JobTag {
  uint32_t client = 0U;
  JobPart part = JOB_PART_COMMAND;
  uint32_t item = 0U;  // the stream's number, for JOB_PART_STREAM
};

// A shell command, in the queue or running.
struct CommandWork {
  JobsShell shell;
  uint32_t base = 0U;  // 0: it waits
  adb::StreamState stream;
  std::string output;
};

// A copy, in the queue or running.
struct CopyWork {
  JobsPush push;
  uint32_t base = 0U;  // 0: it waits
  adb::StreamState stream;
  uint64_t offset = 0U;  // the bytes that were read
  bool headerSent = false;
  bool reading = false;  // a task reads the next piece
  bool sending = false;  // a piece is not written yet
  bool done = false;     // the last piece is sent
  std::vector<std::byte> answer;
};

enum StreamStage : uint8_t {
  STREAM_STAGE_FEATURES = 0,  // the device's features are asked
  STREAM_STAGE_OPENING,
  STREAM_STAGE_OPEN,
  STREAM_STAGE_MAX,
};

// A stream.
struct StreamWork {
  uint32_t base = 0U;
  std::string serial;
  StreamTarget target;
  StreamStage stage = STREAM_STAGE_OPENING;
  adb::StreamState stream;
  std::string features;  // the answer, while it comes
  bool separate = false;
  adb::ShellPacketReader packets;
  std::string input;  // waits for the stream to open
  bool inputEnds = false;
  bool writing = false;  // a write is given, and not yet written
};

struct JobClient {
  std::deque<CommandWork> commands;  // the first one runs
  std::deque<CopyWork> copies;       // the first one runs
  std::map<uint32_t, StreamWork> streams;
};

struct AdbDeviceJobsState {
  io::Reply<AdbDeviceJobsMsg> self;  // for the tasks
  JobTimes times;
  std::map<uint32_t, JobClient> clients;
  uint32_t nextNumber = 1U;
  std::map<uint32_t, JobTag> tags;  // of the numbers in use
};

// The work on devices over ADB that is not a mirror, a log or a terminal: the
// shell commands, the streams and the copies of a program's clients, on the
// device loop. Each request names the serial of its device.
//
// The shell commands of a client run one after the other. So do its copies.
// Its streams run side by side.
class AdbDeviceJobsUpdate {
 public:
  using State = AdbDeviceJobsState;
  using Msg = AdbDeviceJobsMsg;
  using Event = AdbDeviceJobsNews;
  using Out = std::variant<io::Effect, Event>;

  // Each piece of work has one channel, base, and one timer, base + 1.
  static constexpr uint32_t WORK_NUMBERS = 2U;

  // The most of the output of a command that is kept for an answer.
  static constexpr size_t MOST_ANSWER = size_t{64} << 10U;

  static State initial(io::Reply<Msg> i_self, const JobTimes& i_times);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::adbdevicejobs
