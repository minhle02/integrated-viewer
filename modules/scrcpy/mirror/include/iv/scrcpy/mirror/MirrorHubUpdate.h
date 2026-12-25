#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/adb/StreamUpdate.h"
#include "iv/base/ByteSource.h"
#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"
#include "iv/ports/VideoPacket.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/api/MirrorPush.h"
#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/api/MirrorStream.h"
#include "iv/scrcpy/core/ConfigJoiner.h"
#include "iv/scrcpy/core/ControlMessage.h"
#include "iv/scrcpy/core/PacketReader.h"
#include "iv/scrcpy/core/ServerLog.h"
#include "iv/scrcpy/core/SpsReader.h"
#include "iv/scrcpy/core/StreamIntro.h"
#include "iv/scrcpy/mirror/MirrorTimes.h"

namespace iv::scrcpy {

// The messages of the mirror services. Each names its mirror, the number that
// MirrorHub gave the service.

// A mirror service is made. i_decoder may be null: a start then fails.
struct HubJoin {
  uint32_t mirror = 0U;
  ports::VideoSink* decoder = nullptr;
};

// A mirror service ends: all its work ends, with no news.
struct HubLeave {
  uint32_t mirror = 0U;
};

struct HubStart {
  uint32_t mirror = 0U;
  MirrorRequest request;
  uint32_t scid = 0U;      // keeps the sockets of two servers apart
  uint32_t modified = 0U;  // the time of the server file, in seconds
};

struct HubStop {
  uint32_t mirror = 0U;
};

struct HubControl {
  uint32_t mirror = 0U;
  ControlMessage message;
};

struct HubListDisplays {
  uint32_t mirror = 0U;
  std::string serial;
  uint64_t ticket = 0U;
};

// A shell command of a plugin. With reads, ShellDone tells its output.
struct HubShell {
  uint32_t mirror = 0U;
  std::string serial;
  std::string command;
  bool reads = false;
  uint64_t ticket = 0U;
  std::chrono::milliseconds time{0};  // of a command that reads
};

struct HubOpenStream {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;  // the service's number
  std::string serial;
  StreamTarget target;
};

// Bytes for a stream, and maybe the end of its input after them.
struct HubStreamWrite {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
  std::string bytes;
  bool inputEnds = false;
};

// The stream has too much output that waits, or room again.
struct HubStreamFill {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
  bool full = false;
};

// The app closed the stream: its connection ends, with no news.
struct HubStreamClose {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
};

// A copy of a file of a plugin to the device.
struct HubPush {
  uint32_t mirror = 0U;
  uint32_t copy = 0U;  // the service's number
  std::string serial;
  std::shared_ptr<const base::ByteSource> data;
  std::string path;
  uint32_t mode = 0U;
  uint32_t modified = 0U;  // in seconds
};

// The device is gone: the streams and the copies end, with no news.
struct HubEndDeviceWork {
  uint32_t mirror = 0U;
};

// The results of the hub's tasks.

// A DecodeTask ended, and gives the decoder back.
struct HubDecoded {
  uint32_t mirror = 0U;
  uint32_t run = 0U;  // the number of the run of its packets
  std::optional<base::Error> error;
};

// A piece of the file of a copy was read. Empty: it could not be read.
struct HubPieceRead {
  uint32_t mirror = 0U;
  uint32_t copy = 0U;
  std::vector<std::byte> bytes;
};

using MirrorHubMsg =
    std::variant<ports::IoEvent, io::TimerFired, HubJoin, HubLeave, HubStart,
                 HubStop, HubControl, HubListDisplays, HubShell, HubOpenStream,
                 HubStreamWrite, HubStreamFill, HubStreamClose, HubPush,
                 HubEndDeviceWork, HubDecoded, HubPieceRead>;

// The news of the hub, for the mirror services.

struct HubEvent {
  uint32_t mirror = 0U;
  MirrorEvent event;
};

struct HubStreamOpened {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
  bool separate = false;  // stderr apart, with an exit code
};

struct HubStreamOutput {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
  StreamOutput output = STREAM_OUTPUT_STDOUT;
  std::vector<std::byte> bytes;
};

struct HubStreamExited {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
  int32_t code = 0;
};

struct HubStreamEnded {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
  StreamFault fault = STREAM_FAULT_NONE;
  std::string message;
};

// What was given with HubStreamWrite is written: the next bytes may come.
struct HubStreamSent {
  uint32_t mirror = 0U;
  uint32_t stream = 0U;
};

struct HubCopyEnded {
  uint32_t mirror = 0U;
  uint32_t copy = 0U;
  PushStatus status = PUSH_STATUS_OK;
  std::string message;
};

using MirrorHubNews =
    std::variant<HubEvent, HubStreamOpened, HubStreamOutput, HubStreamExited,
                 HubStreamEnded, HubStreamSent, HubCopyEnded>;

// What a number of a channel or a timer is for. Each piece of work takes a
// block of numbers when it begins, and gives them back when it ends.
enum HubPart : uint8_t {
  HUB_PART_RUN = 0,  // the mirror itself
  HUB_PART_LISTING,  // the list of displays
  HUB_PART_COMMAND,  // the shell command that runs
  HUB_PART_COPY,     // the copy that runs
  HUB_PART_STREAM,   // a stream of a plugin
  HUB_PART_MAX,
};

struct HubTag {
  uint32_t mirror = 0U;
  HubPart part = HUB_PART_RUN;
  uint32_t item = 0U;  // the stream's number, for HUB_PART_STREAM
};

// Where a run of a mirror is.
enum RunStage : uint8_t {
  RUN_STAGE_QUEUED = 0,  // another mirror starts its server
  RUN_STAGE_PUSHING,     // the server file is copied
  RUN_STAGE_STARTING,    // the server starts, and the video channel connects
  RUN_STAGE_CONTROL,     // the control channel connects
  RUN_STAGE_RUNNING,
  RUN_STAGE_FLUSHING,    // a stop waits for the control bytes to be written
  RUN_STAGE_LAST_WORDS,  // the video ended: the server may say why
  RUN_STAGE_MAX,
};

// One run of a mirror, from its start to Stopped. Its numbers are base and
// the ones after it, in the order of the CHANNEL_ and TIMER_ offsets of
// MirrorHubUpdate.
struct HubRun {
  uint32_t base = 0U;
  MirrorRequest request;
  uint32_t scid = 0U;
  uint32_t modified = 0U;
  RunStage stage = RUN_STAGE_QUEUED;

  adb::StreamState push;
  std::vector<std::byte> pushAnswer;
  bool serverOpen = false;  // its channel is open
  adb::StreamState server;
  ServerLog log;
  adb::StreamState video;
  adb::StreamState control;
  std::optional<base::Error> lastTry;  // why the last connection failed
  std::string fallback;  // LAST_WORDS: the error if the server says none

  StreamIntro intro;
  PacketReader reader;
  ConfigJoiner joiner;
  SpsInfo sps;
  uint32_t width = 0U;
  uint32_t height = 0U;
  bool started = false;
  std::vector<std::byte> early;  // of the video, before the control is open
  std::deque<ports::VideoPacket> waiting;  // for the decoder
  bool skipToKey = false;       // packets were dropped: wait for a key frame
  uint32_t controlQueued = 0U;  // messages that are not written yet
};

// The list of displays that runs.
struct HubListing {
  uint32_t base = 0U;
  uint64_t ticket = 0U;
  adb::StreamState stream;
  std::string text;
};

// A shell command, in the queue or running.
struct HubCommand {
  HubShell shell;
  uint32_t base = 0U;  // 0: it waits
  adb::StreamState stream;
  std::string output;
};

// A copy of a plugin, in the queue or running.
struct HubCopy {
  HubPush push;
  uint32_t base = 0U;  // 0: it waits
  adb::StreamState stream;
  uint64_t offset = 0U;  // the bytes that were read
  bool headerSent = false;
  bool reading = false;  // a task reads the next piece
  bool sending = false;  // a piece is not written yet
  bool done = false;     // the last piece is sent
  std::vector<std::byte> answer;
};

enum HubStreamStage : uint8_t {
  HUB_STREAM_STAGE_FEATURES = 0,  // the device's features are asked
  HUB_STREAM_STAGE_OPENING,
  HUB_STREAM_STAGE_OPEN,
  HUB_STREAM_STAGE_MAX,
};

// A stream of a plugin.
struct HubStream {
  uint32_t base = 0U;
  std::string serial;
  StreamTarget target;
  HubStreamStage stage = HUB_STREAM_STAGE_OPENING;
  adb::StreamState stream;
  std::string features;  // the answer, while it comes
  bool separate = false;
  adb::ShellPacketReader packets;
  std::string input;  // waits for the stream to open
  bool inputEnds = false;
  bool writing = false;  // a write is given, and not yet written
};

struct HubMirror {
  ports::VideoSink* decoder = nullptr;  // none: no start can work
  bool decoderOut = false;              // a DecodeTask has it
  bool resetDue = false;                // a run ended while the decoder was out
  std::optional<HubRun> run;
  std::optional<HubListing> listing;
  std::deque<HubCommand> commands;  // the first one runs
  std::deque<HubCopy> copies;       // the first one runs
  std::map<uint32_t, HubStream> streams;
};

struct MirrorHubState {
  io::Reply<MirrorHubMsg> self;  // for the tasks
  MirrorTimes times;
  std::shared_ptr<const std::vector<std::byte>> server;  // the server file
  std::map<uint32_t, HubMirror> mirrors;
  // The mirrors whose runs copy and start a server, one at a time: the first
  // one does, until its video channel is open.
  std::deque<uint32_t> starts;
  uint32_t nextNumber = 1U;
  std::map<uint32_t, HubTag> tags;  // of the numbers in use
};

// All the mirrors of a program on the device loop: their runs, the lists of
// displays, and the shell commands, streams and copies of their plugins.
//
// A run copies the server file, starts the server and connects its video
// channel, then its control channel. One run at a time does this, as the
// server file has one place on the device. The video goes to the mirror's
// decoder in a DecodeTask on the CPU pool, one at a time, with the packets
// that waited. When more than MOST_WAITING_PACKETS wait, the hub drops them up
// to the last key frame, or all of them, and asks the server for a new video.
//
// The shell commands of a mirror run one after the other. So do its copies.
// Its streams run side by side.
class MirrorHubUpdate {
 public:
  using State = MirrorHubState;
  using Msg = MirrorHubMsg;
  using Event = MirrorHubNews;
  using Out = std::variant<io::Effect, Event>;

  // The offsets of the numbers of a run from its base.
  static constexpr uint32_t CHANNEL_PUSH = 0U;
  static constexpr uint32_t CHANNEL_SERVER = 1U;
  static constexpr uint32_t CHANNEL_VIDEO = 2U;
  static constexpr uint32_t CHANNEL_CONTROL = 3U;
  static constexpr uint32_t TIMER_LIMIT = 4U;  // the copy, or a connection
  static constexpr uint32_t TIMER_RETRY = 5U;
  static constexpr uint32_t TIMER_GRACE = 6U;  // the last words
  static constexpr uint32_t TIMER_WRITE = 7U;  // of the control channel
  static constexpr uint32_t RUN_NUMBERS = 8U;
  // The other work has one channel, base, and one timer, base + 1.
  static constexpr uint32_t WORK_NUMBERS = 2U;

  // Packets that may wait for the decoder.
  static constexpr size_t MOST_WAITING_PACKETS = 30U;
  // Control messages that may wait to be written. More are dropped.
  static constexpr uint32_t LARGEST_QUEUE = 4096U;
  // The most of the output of a command that is kept for an answer.
  static constexpr size_t MOST_ANSWER = size_t{64} << 10U;

  static State initial(io::Reply<Msg> i_self, std::vector<std::byte> i_server,
                       const MirrorTimes& i_times);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::scrcpy
