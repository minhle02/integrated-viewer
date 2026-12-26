#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/adb/StreamUpdate.h"
#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/core/LineAssembler.h"
#include "iv/mvu/Step.h"
#include "iv/ports/FileRef.h"
#include "iv/ports/GrowingFiles.h"
#include "iv/ports/Reactor.h"
#include "iv/ports/TempFile.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// From the app: a new stream of a device's log into a new file. i_join is
// another capture that this one continues.
struct StartIngest {
  uint32_t capture = 0U;  // from 1, one for each
  std::string serial;
  std::optional<ports::FileRef> join;
};
// From the app: the stream stops. What it has is written first.
struct CancelIngest {
  uint32_t capture = 0U;
};

// From the tasks of the file worker. Each gives the file back.
struct IngestFileMade {
  uint32_t capture = 0U;
  std::expected<std::unique_ptr<ports::TempFile>, base::Error> file;
};
struct IngestWritten {
  uint32_t capture = 0U;
  std::unique_ptr<ports::TempFile> file;
  uint64_t count = 0U;  // bytes written
  std::optional<base::Error> error;
};
struct IngestLooked {
  uint32_t capture = 0U;
  std::optional<uint64_t> at;  // where the first line is in the other capture
  uint64_t seen = 0U;          // how far the other capture was looked at
};
struct IngestCopied {
  uint32_t capture = 0U;
  std::unique_ptr<ports::TempFile> file;
  uint64_t count = 0U;
  std::expected<bool, base::Error> copied;  // false: not all of it was read
};
struct IngestReleased {
  uint32_t capture = 0U;
};

using IngestMsg = std::variant<ports::IoEvent, io::TimerFired, StartIngest,
                               CancelIngest, IngestFileMade, IngestWritten,
                               IngestLooked, IngestCopied, IngestReleased>;

// The news of a stream, in this order: made, started (if the log opens),
// joined (if it joins another capture), grew, and ended last, always.
struct IngestMade {
  uint32_t capture = 0U;
  std::filesystem::path path;  // the file, still empty
};
struct IngestStarted {
  uint32_t capture = 0U;
};
struct IngestJoined {
  uint32_t capture = 0U;
  JoinState state = JOIN_STATE_NONE;  // JOINED, or GAP if lines may be missing
};
struct IngestGrew {
  uint32_t capture = 0U;
  ports::FileExtent extent;
};
struct IngestEnded {
  uint32_t capture = 0U;
  ports::FileExtent extent;
  std::optional<base::Error> error;  // why, if it was not asked to stop
};

using IngestNews = std::variant<IngestMade, IngestStarted, IngestJoined,
                                IngestGrew, IngestEnded>;

// Where a stream is.
enum IngestPhase : uint8_t {
  INGEST_PHASE_MAKING = 0,  // its file is being made
  INGEST_PHASE_OPENING,     // the log of the device is asked for
  INGEST_PHASE_HOLDING,     // a join holds the lines until a first one
  INGEST_PHASE_LOOKING,     // a join looks for that line in the other capture
  INGEST_PHASE_COPYING,     // a join copies the other capture
  INGEST_PHASE_FOLLOWING,   // the lines go to the file
  INGEST_PHASE_CLOSING,     // the last lines go to the file
  INGEST_PHASE_RELEASING,   // the file is let go
  INGEST_PHASE_MAX,
};

// One stream, and its file.
struct IngestStream {
  uint32_t capture = 0U;
  std::string serial;
  std::optional<ports::FileRef> join;
  IngestPhase phase = INGEST_PHASE_MAKING;
  bool cancelled = false;

  adb::StreamState stream;
  bool channelOpen = false;  // asked to open, and not closed
  bool paused = false;       // its reads wait for the file
  LineAssembler lines;       // what came and is not written yet

  // Null while a task has it.
  std::unique_ptr<ports::TempFile> file;
  bool busy = false;  // a task of the file worker runs for it
  bool due = true;    // the next lines may be written now
  uint64_t size = 0U;
  bool deviceEnded = false;
  std::optional<base::Error> error;  // why it ends, if not asked to

  // Of a join.
  bool alone = false;  // the device is not read: the copy is all of it
  std::vector<std::byte> firstLine;
  std::optional<uint64_t> at;
  uint64_t seen = 0U;
  bool patienceOver = false;
  bool lookWaits = false;  // the timer of the next look runs
};

struct IngestState {
  io::Reply<IngestMsg> self;
  ports::TempFileStore* store = nullptr;
  std::chrono::milliseconds reply{10000};  // for the adb server's answer
  std::vector<IngestStream> streams;
};

// Writes the logs of devices into files of a store, all on the device loop.
// The file work is done by tasks of the file worker, each with the file on
// lease.
//
// Only whole lines are written, but for a last one without its end. What has
// arrived is written at once, and then at most every 100 ms, or when 1 MB is
// waiting. With 8 MB waiting, the device is not read until a write ends.
//
// A stream that joins another capture, which another window may still write,
// first holds its lines. It waits for its first line, a divider aside, then up
// to 2 s for that line to show in that capture. It copies the capture up to
// that line, or all its whole lines if the line never shows. Then it writes
// what it holds, from that line, and goes on as any stream.
class IngestUpdate {
 public:
  using State = IngestState;
  using Msg = IngestMsg;
  using Event = IngestNews;
  using Out = std::variant<io::Effect, Event>;

  static constexpr std::chrono::milliseconds WRITE_EVERY{100};
  static constexpr size_t WRITE_SIZE = size_t{1} << 20U;
  static constexpr size_t HOLD_LIMIT = size_t{8} << 20U;
  static constexpr std::chrono::milliseconds LOOK_EVERY{50};
  static constexpr std::chrono::milliseconds LOOK_PATIENCE{2000};

  // The timers of a stream: its number, then the kind.
  enum TimerKind : uint8_t {
    TIMER_KIND_WRITE = 0,
    TIMER_KIND_LOOK,
    TIMER_KIND_PATIENCE,
    TIMER_KIND_REPLY,
    TIMER_KIND_MAX,
  };

  static uint32_t timerOf(uint32_t i_capture, TimerKind i_kind);

  static State initial(io::Reply<Msg> i_self, ports::TempFileStore& o_store,
                       std::chrono::milliseconds i_reply);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::logcat
