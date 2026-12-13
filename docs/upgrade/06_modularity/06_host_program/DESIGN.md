# Phase 6, step 6: the host program — design

**Status:** the wire format (§2) is agreed. Parts 6a (§4), 6b (§5) and 6c (§6)
are built and committed. Part 6d, the streams (§7), is built: debug and release
879 tests, web 738, 59 Python tests, clang-tidy clean. Not yet done for any
part: ThreadSanitizer and AddressSanitizer (at the end of step 6), the builds on
Linux, the Windows sources, which no compiler here has seen, and a stream from
a real device through the program, which the user tries.

Step 6 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work).

## 1. Decided

| What | Decision |
|---|---|
| The program | A native executable, static on Linux (step 5), that holds one engine |
| Who starts it | The VSCode extension, and the Python SDK: one process for each `Engine` |
| How it is reached | Its stdin and stdout. It ends when stdin does |
| The Python SDK | Plain Python, with the program in the package. No native module |
| File contents | Never cross the pipe: the program reads the files from disk. A host writes what it has only in memory to a file first |
| A file still coming | It is read only once it is whole: no rows while it is unzipped. A host sends `FileCompleted` after the whole file is at its path |
| `VirtualFileSystem` | Python owns the table of files and sends each change to the processes; each keeps the C++ `VirtualFileSystem` as its copy |
| Settings | Command-line arguments: the cache folder, the threads, the timeout of an open, the level of the logs |
| Logs | Frames of their own (§2.4), which a host may keep in a file. stderr is for what a frame cannot carry |

## 2. The wire format

### 2.1 Frames

```
[u32 length, little-endian] [u8 kind] [payload of that length]
```

| `kind` | Name | Payload |
|---|---|---|
| 0 | `ENGINE_MESSAGE` | A `Message` of `logcat.fbs`, as a viewer sends and gets it |
| 1 | `VIRTUAL_FILE_MESSAGE` | A `Message` of `virtual_files.fbs` |
| 2 | `LOG_MESSAGE` | A `LogRecord` of `log.fbs`. Only from the process |

- What a frame says is told by its payload, never by the kind.
- A frame of a kind the reader does not know is skipped, and logged.
- A payload that is not what its kind says ends the connection.
- A length above 256 MiB is taken as garbage, and ends the connection.

### 2.2 The engine's messages

They are the wire that exists, passed through. A request goes in. Event
batches come out, and so does the `RequestErrorBody` of a request that is
refused, when it is refused. Nothing answers a request that is taken, and
nobody waits for an answer. Bytes of this kind that are not a request are
refused the same way, and do not end the connection: the viewer behind it may be
anyone's. (A wrong message about files comes from the host, and does.)

### 2.3 The files' messages

`modules/host/schema/virtual_files.fbs`:

```fbs
namespace iv.host.fb;

// The identifier changes when a field changes what it means.
file_identifier "IVVF";

// To the process. A name is relative, with '/' between its parts; a path is as
// the machine writes it. All are UTF-8.
table FileAdded {
  name: string (required);
  disk_path: string (required);
  identity: string (required);  // unique to this version of the file
}
table FileCompleted { name: string (required); }
table FileFailed {
  name: string (required);
  why: string (required);
}
table FileRemoved { name: string (required); }

// From the process: an engine waits for this file, which is not complete.
table FileWanted { name: string (required); }

union Body { FileAdded, FileCompleted, FileFailed, FileRemoved, FileWanted }

table Message {
  body: Body (required);
}

root_type Message;
```

As in `logcat.fbs`, fields are only added at the end of a table, and members at
the end of a union.

### 2.4 The logs

`modules/host/schema/log.fbs`:

```fbs
namespace iv.host.fb;

file_identifier "IVLG";

// The values of IV_LOG_LEVEL_* in iv/base/Log.h.
enum Severity : ubyte { Unused, Fatal, Error, Warning, Info, Debug, Verbose }

table LogRecord {
  severity: Severity;
  time_ms: ulong;           // since 1970, UTC, when it was logged
  text: string (required);  // "[file:line][function] message", UTF-8
  dropped: uint;            // records lost just before this one
}

root_type LogRecord;
```

- **A log never makes the engine wait.** Records wait in a queue of a fixed
  size for the thread that writes. When it is full, new ones are dropped and
  counted, and the next that gets through says how many.
- **Writing a record never logs.**
- **What is built in and what is sent.** A release build leaves out everything
  below warning. The host program is built with debug and above, and
  `--log-level` says what is sent: warning if nothing says. A message below
  that level is still formatted before it is dropped; what that costs is to be
  measured.
- **stderr** has what no frame can carry: a bad argument, a failure to write
  stdout, an abort, a sanitizer's report. A fatal log goes to both, as the
  process ends right after.
- **The host must read stderr too**, or send it to a file: a full pipe stops
  the process.
- **In the SDK** the records go to Python's `logging`, as the logger
  `ivlogcat.engine`: fatal as critical, verbose as debug. A host saves them to
  a file as it does its own. The VSCode extension writes them to an output
  channel.

### 2.5 Rules of the pipes

- Reading never waits for writing: each side has a thread that only reads.
- The process's reading thread never waits for a file.
- One writer at a time on each pipe.

The buffer of a pipe is small (about 64 KiB on Linux, 16 KiB on macOS, 4 KiB on
Windows by default), but it limits only how much is in the pipe at once, not
the size of a frame: a write of a large frame waits until the reader has taken
all of it, in pieces, and the reader puts the pieces together. The danger is a
deadlock, when both sides write and neither reads. The two rules above stop it:
each side always has a thread that reads, and a call to send only queues. A
host (Python, the extension) must do the same, and drain stderr. On Windows the
small default makes a large frame slower; the host that makes the pipe may ask
for a bigger buffer, which 6b measures.

## 3. To keep in mind

- **The files a viewer may name.** `HostEngine` takes only files of the `HOST`
  volume, which the SDK's host has added. The VSCode extension opens real
  paths. The program must take real paths only when an argument says so, which
  the SDK never passes: else a viewer far away could read any file.
- **Streams.** The extension needs the messages of `Streamer` too. Whether they
  are a kind of their own is open.
- **The size of a copy.** A copy is at most 10,000 rows, but a line has no
  longest length, so a copy of giant lines could pass the 256 MiB of §2.1.
  Either the engine caps the bytes of a copy, or the limit of a frame goes up.
- **A process that dies** is a new case for a host: the SDK raises an error.

## 4. Part 6a: the codec

### 4.1 The parts of step 6

| Part | What | Designed |
|---|---|---|
| **6a** | The codec: frames, the two new schemas, and the two ends of the pipes. No engine in it | here |
| 6b | The program: arguments, the engine, the files and the logs wired to the codec; real paths only if an argument says so; frames that stay under the limit | §5 |
| 6c | The Python SDK on the program, and the end of the native module | §6 |
| 6d | The streams: the messages of `Streamer` and a `CaptureService` in the program | §7 |

6a is first because 6b to 6d, a Python client and the TypeScript of the
extension all stand on its bytes. Nothing in 6a starts a process.

### 4.2 Summary

| | As-is | To-be |
|---|---|---|
| A message to or from a host | A WebSocket message, which has its own length and kind | A frame on a pipe, which has no edge of its own (§2.1) |
| Files a host serves | `VirtualFileSystem`, called in the same process | The same, and also as `virtual_files.fbs` messages |
| Logs of an engine | `LogHandler`: to stderr, or a file | Also `log.fbs` records, for a host to keep |
| A link to a host | `ByteLink`: one whole message per call, which `RpcBridge` sends | The same, with a kind put in front of each message |
| The ends of the pipes | None. A process is reached over a socket | `PipeIn` and `PipeOut`, which `StdioPipes` and a fake make |

### 4.3 Philosophy

- A pipe is a stream of bytes: one reader finds the frames in it.
- The codec only turns bytes into messages and back. What a message means is
  for the program (6b).
- Bytes that are wrong end the connection; they never crash.
- Reading never waits for writing, and a callback never waits for a file.
- One thread writes to a pipe.
- A log never makes anything wait.
- The ends of a pipe are ports: the tests use fakes and real pipes.
- stdout carries frames and nothing else.
- What is built for one platform is checked on it, and said if it is not.

### 4.4 High-level design

```mermaid
flowchart LR
    subgraph process [The program, 6b]
        D[Dispatcher] --> HE[HostEngine]
        D --> VFS[VirtualFileSystem]
        HE -- events --> FL[FrameLink: ENGINE]
        L[LogHandler of the host] --> W
    end
    IN[(stdin)] --> PI[PipeIn] --> RL[ReadLoop] --> FR[FrameReader] --> D
    FL --> W[FrameWriter] --> PO[PipeOut] --> OUT[(stdout)]
    VFS -. wanted .-> W
```

```mermaid
sequenceDiagram
    participant H as Host (Python, VSCode)
    participant R as ReadLoop
    participant D as Dispatcher (6b)
    participant W as FrameWriter

    H->>R: bytes, any cut
    R->>R: FrameReader::feed, next
    R->>D: onFrame(kind, payload)
    D-->>W: send(kind, payload) or sendLog
    W->>H: [length][kind][payload]
    H->>R: end of stdin
    R->>D: onEnd(why)
```

### 4.5 Low-level design

```mermaid
classDiagram
    class FrameKind { <<enum>> ENGINE_MESSAGE=0 VIRTUAL_FILE_MESSAGE=1 LOG_MESSAGE=2 }
    class FrameReader {
        +FrameReader(maxPayload)
        +feed(bytes) expected~void,Error~
        +next() optional~Frame~
    }
    class Frame { +kind: uint8 +payload: vector~byte~ }
    class PipeIn { <<port>> +read(buffer) expected~size_t,Error~ }
    class PipeOut { <<port>> +write(bytes) expected~void,Error~ }
    class ReadLoop {
        +ReadLoop(PipeIn, FrameReader limits, onFrame, onEnd)
        +~ReadLoop()
    }
    class FrameWriter {
        +FrameWriter(PipeOut, onBroken, logCapacity)
        +send(kind, payload) bool
        +sendLog(LogRecord)
        +finish()
    }
    class FrameLink { <<ByteLink>> +send(message) }
    class VirtualFileWire { <<static>> +encode(msg) +decode(bytes) }
    class LogWire { <<static>> +encode(record) +decode(bytes) }
    class StdioPipes { +takeOver() expected~StdioPipes,Error~ +in() +out() }
    ReadLoop --> PipeIn
    ReadLoop --> FrameReader
    FrameWriter --> PipeOut
    FrameLink --> FrameWriter
    StdioPipes ..|> PipeIn
    StdioPipes ..|> PipeOut
```

**In `iv_ports`**, the two ends, which both a real pipe and a fake fit:

```cpp
class PipeIn {
 public:
  virtual ~PipeIn() = default;
  // Waits for bytes, reads at most i_buffer.size() of them into i_buffer.
  // 0 is the end: the other side closed. Called from one thread.
  virtual std::expected<size_t, base::Error> read(std::span<std::byte> i_buffer) = 0;
};
class PipeOut {
 public:
  virtual ~PipeOut() = default;
  // Writes all of i_bytes, or fails. A partial write is not seen here.
  virtual std::expected<void, base::Error> write(std::span<const std::byte> i_bytes) = 0;
};
```

**In `iv_host`:**

- `Frame.h`: `FrameKind`; `Frame {uint8_t kind; std::vector<std::byte> payload;}`;
  `MAX_FRAME_BYTES` (256 MiB); `encodeHeader(kind, length)` (5 bytes).
- `FrameReader`: a parser that is fed any cut of the bytes. `feed` copies them
  in and fails once a length is above the limit: the error is kept, and later
  calls fail the same. `next` gives each whole frame in order. It reserves a
  payload as it arrives, never the whole of an announced length at once, so a
  garbage length costs no memory. The limit is an argument, for tests.
- `ReadLoop`: a thread that reads a `PipeIn` into a buffer of 64 KiB, and feeds
  the reader. `onFrame` is called on that thread for each frame; it must not
  wait for a file, a write or a lock that may be held while waiting. `onEnd` is
  called once, with nothing for the end of the input, and the error for a read
  that failed, a frame that was wrong, or a pipe that closed in the middle of a
  frame (`FrameReader::midFrame`). The destructor waits for the thread and does
  not interrupt a read that waits; 6b adds `PipeIn::cancel` for that (§5.3).
- `FrameWriter`: a thread that writes. Frames wait in a queue; logs in another
  of a fixed length (`FrameWriterLimits::logCapacity`, 1024). The thread takes a frame and a log
  in turn, so neither starves the other.
  - `send` takes the whole payload at once and returns false when it is too
    large for a frame, or the writer is broken or finished. It never waits for
    the pipe.
  - `sendLog` drops the record when its queue is full, and counts it; the next
    record that gets in carries the count as `dropped`.
  - A failed write calls `onBroken` once, from the writer's thread; after that
    everything is dropped.
  - `finish` writes what is queued, then stops the thread. The destructor does
    the same.
- `FrameLink`: a `ByteLink` that puts a kind in front, so `RpcBridge` and
  `HostEngine`'s owner need not know of frames.
- `VirtualFileWire`: `struct` messages `FileAdded`, `FileCompleted`,
  `FileFailed`, `FileRemoved`, `FileWanted`, a `std::variant` of them, and
  `encode`, `decode`. Names and paths are UTF-8 `std::string`, as on the wire:
  turning them into `std::filesystem::path` is for 6b, with `base::PathText`.
- `LogWire`: `LogRecord {severity, timeMs, text, dropped}`, `encode`, `decode`.
  A severity is a `uint8_t` of the same values as `IV_LOG_LEVEL_*`.
- The schemas are `schema/virtual_files.fbs` and `schema/log.fbs` (§2.3, §2.4),
  built like the one of `iv_logcat_wire`, and private to their sources.

**In `iv_platform`:** `StdioPipes`, for a native program.

- `StdioPipes(StdioHandles)` makes the ends of any two handles, which stay the
  caller's: for the tests, which use real pipes.
- `takeOver()` is called once, first thing in `main`. On POSIX it copies fd 1
  to a private descriptor and points fd 1 at stderr, so that a stray
  `printf`, or a library, cannot put bytes between frames; and it ignores
  `SIGPIPE`, so that a closed stdout is a failed write, not a death. On
  Windows it does the same with the handles, and sets stdin and the private
  copy to binary mode.
- `read` retries after a signal, and `write` goes on after a short write, until
  the whole is out.

### 4.6 Pseudo code

```text
FrameReader::feed(bytes):
    if failed: return error
    append bytes to pending
    while true:
        if no header yet:
            if pending < 5: break
            length = u32 little-endian of pending[0..4]
            kind   = pending[4]
            if length > limit: failed = error "frame too large"; return error
            take 5 bytes off pending
            payload = empty, wanted = length
        take min(wanted - payload.size, pending.size) bytes into payload
        if payload.size < wanted: break
        done.push(Frame{kind, payload}); no header yet
    return ok

ReadLoop thread:
    buffer = 64 KiB
    loop:
        n = in.read(buffer)
        if error:  onEnd(error); return
        if n == 0: onEnd(none); return          // stdin closed: the process ends
        if r = reader.feed(buffer[0..n]); !r: onEnd(r.error); return
        while frame = reader.next(): onFrame(frame)

FrameWriter thread:
    loop:
        wait until a frame or a log is queued, or finishing
        take, in turn, one frame and one log (if any)
        for a log: record.dropped = counted since the last one; encode it with LogWire
        bytes = header(kind, size) + payload
        if r = out.write(bytes); !r: broken = true; onBroken(r.error); clear queues; return
        if finishing and both queues empty: return

FrameWriter::send(kind, payload):
    if payload.size > MAX_FRAME_BYTES or broken or finishing: return false
    lock; queue.push(kind, payload); notify; return true

FrameWriter::sendLog(record):       // never waits for the pipe
    lock; if logs.size == logCapacity: dropped += 1; return
    logs.push(record); notify
```

### 4.7 Files to change

| File | What |
|---|---|
| `modules/ports/include/iv/ports/PipeIn.h`, `PipeOut.h` | New: the two ports above |
| `modules/host/schema/virtual_files.fbs`, `log.fbs` | New: §2.3, §2.4 |
| `modules/host/include/iv/host/Frame.h`, `FrameReader.h`, `ReadLoop.h`, `FrameWriter.h`, `FrameLink.h`, `VirtualFileWire.h`, `LogWire.h` | New |
| `modules/host/src/*.cpp` of the same names | New |
| `modules/host/CMakeLists.txt` | The sources, the code made of the two schemas (as `iv_logcat_wire` does), `iv_flatbuffers` private |
| `modules/platform/include/iv/platform/StdioPipes.h`, `src/StdioPipesPosix.cpp`, `src/StdioPipesWindows.cpp` | New; not for the browser |
| `modules/platform/CMakeLists.txt` | The two sources, as the other native ones |
| `tests/host/*Test.cpp`, `tests/host/FakePipes.h` | New, §4.8 |
| `tests/platform/StdioPipesTest.cpp` | New |
| `tests/data/host/frames.hex` | New: the frames below as bytes, for the other languages |
| `tests/CMakeLists.txt` | The tests above |
| `docs/upgrade/06_modularity/ARCHITECTURE.md` | Step 6 is in four parts |

`logcat.fbs` is not touched. No source of the app, the engine or the screens
changes.

### 4.8 Verification

Fakes and real pipes, no mocks. All of it runs on every build, release and
debug, but not on the web build (the host is for a server).

| Test | What it proves |
|---|---|
| `FrameReaderTest` | The same frames come out when the bytes are cut at every point, one byte at a time, and all at once; two frames in one feed; an empty payload; a length of exactly the limit passes and one more ends it, and the error stays; a huge length reserves no memory; an unknown kind is given as it is |
| `VirtualFileWireTest` | Each message goes round with its fields. Cut bytes, other bytes, another identifier, and a body that the union does not know are errors |
| `LogWireTest` | The same, and each severity |
| `FrameWriterTest` | Frames come out whole, in the order sent, with many threads sending (ThreadSanitizer at the end of step 6); a log never waits on a pipe that does not take bytes (a fake that blocks); a full log queue drops, and the next record says how many; a failed write calls `onBroken` once and later sends return false; `finish` writes what waits; a payload above the limit is refused |
| `ReadLoopTest` | Frames from a fake that gives random cuts; the end of the input calls `onEnd` with no error; a bad length calls it with one; a read that fails; `onFrame` is never called after `onEnd` |
| `FrameLinkTest` | A message sent through it is a frame of its kind |
| `StdioPipesTest` (POSIX) | On a real `pipe(2)`: a short write and a signal do not break `write`; a closed reader makes `write` fail and not kill the test; after `takeOver` in a child process, a `printf` goes to stderr and the frames stay clean |
| Golden frames | `frames.hex` is what C++ writes and reads for one of each kind; the Python client (6c) and the TypeScript of the extension (step 8) use the same file. After a format change that is meant, `IV_WRITE_GOLDEN=<path> iv_host_tests "[golden]"` makes it again |

By hand: none. The Windows source cannot be built here (no cross build is set
up, as for the rest of the Windows code); it is written to the same shape as
the POSIX one and is said to be unchecked when it is committed.

### 4.9 Left for the later parts

- **6b:** the cap on a copy's bytes against the 256 MiB of a frame
  (recommended: the engine caps a copy at 64 MiB and says so with a refusal);
  the argument for real paths; how the program ends when stdin does; the
  messages' dispatch.
- **6d:** whether the streams are `STREAM_MESSAGE = 3`. A kind that a reader
  does not know is skipped (§2.1), so adding it later breaks nobody.

## 5. Part 6b: the program

### 5.1 Summary

| | As-is | To-be |
|---|---|---|
| What serves an engine | `HostEngine`, called from Python's native module | The same, in `iv_engine`, a program that speaks the frames of 6a |
| Who runs `HostEngine` | nanobind code, with callbacks into Python | `HostProgram`: a class that reads frames and calls it |
| Settings | Arguments of the Python call | The command line of the program (§5.4) |
| Real paths of the machine | Not reachable: the engine knows only `HOST` files | The same, unless `--open-paths` is given (§5.5) |
| Logs | The default handler, to stderr and stdout | Frames of kind `LOG_MESSAGE`, by `--log-level` |
| An error that a file's open gives | Names the real path: `not a file: /real/path` | Names the file as the viewer knows it (§5.6) |
| A batch of events | One message, of any size | Frames of at most the limit (§5.7) |
| Ending | Python lets go of the engine | stdin ends, or stdout breaks: the program stops in order and exits |
| A read that waits | Cannot be stopped from outside | `PipeIn::cancel` wakes it (§5.3) |

### 5.2 Philosophy

- A program is arguments, the real parts, and a class that does the work: the
  class is tested without a process, and the process is tested once.
- What a viewer may reach is what the host gave it. More needs an argument,
  and the SDK never gives that argument.
- A message that is wrong from a viewer is refused, and the program goes on. A
  message that is wrong from the host ends it.
- Nothing a viewer sees names a file of the machine.
- A frame is never above the limit, and nothing waits to make it so.
- The program ends in order: engine, then pipes. It never needs to be killed.
- The same code runs in the tests, in Python's package and in the extension.

### 5.3 What 6a gets

`PipeIn` gets `cancel()`: a read that waits returns 0, as at the end, and so
does every read after it. Any thread may call it. `ReadLoop`'s destructor calls
it, then waits for the thread, so that it can always be destroyed. `StdioPipes`
reads with `poll` on stdin and on a pipe of its own that `cancel` writes to; on
Windows, `CancelIoEx` on the handle. The fakes of the tests do it with a flag.
6a's wording, "the owner has the pipe closed first", is dropped.

### 5.4 The command line

`iv_engine [options]`; each option takes its value as the next word.

| Option | Meaning | Default |
|---|---|---|
| `--cache-folder <path>` | Where the caches of the host's files (`HOST` volume) are kept, as `RootedCacheStore` keeps them: by name, so a sealed cache is read before the file is unzipped | none: those files are read as text |
| `--threads <n>` | Threads that read and parse, at least 1 | 4 |
| `--open-timeout <seconds>` | How long an open waits for a file that is not complete | none: it waits |
| `--log-level <name>` | `fatal`, `error`, `warning`, `info`, `debug`, `verbose` | `warning` |
| `--open-paths` | A viewer may name files of this machine (§5.5) | off |
| `--help` | The usage, on stdout, and exit 0 | |

A wrong option, a missing or wrong value, or an option twice: the usage on
stderr, exit 2. The arguments are read before the pipes are taken, so nothing
of it goes to stdout but `--help`.

### 5.5 Files of the machine

`HostEngine` serves the `HOST` volume. With `--open-paths`, `FILES` too: the
program gives `HostEngine` a `StdFileSystem` for it, which is the only way in.
Without the argument the pointer is null, and a ref of the `FILES` volume fails
to open, as one of any volume the host does not serve does. The `CAPTURES`
volume belongs to 6d.

**Caches.** A file of the machine keeps its cache beside it, in `.iv_cache/`, as
the desktop app does: `--open-paths` brings that with it, and
`--cache-folder` is not for it. A file the host serves has a virtual name, and
a path on disk that may be temporary or not made yet, so its cache goes under
`--cache-folder` by name, or is not kept if there is none. A `VolumeCacheStore`
(in `iv_host`) picks the store by the volume of the ref: `HOST` the rooted one,
`FILES` the plain disk one, and the others none.

The SDK never passes the argument: a viewer far away could else open any file
the process may read. The VSCode extension passes it, because the viewer is the
user's own.

### 5.6 No path in what a viewer sees

`VirtualFileSystem::open` passes on the error of `StdFileSystem`, which names
the file on disk (`not a file: /real/path`, `cannot open: /real/path`). It now
says what the viewer can use instead: `cannot open the file T1/first.log`, with
the name it was added under. The host's own `FileFailed.why` is its own text,
and 6c checks that the SDK's does not name a path either.

### 5.7 Frames stay under the limit

An engine's events come out as one batch, whose size nobody bounds, and a line
has no longest length. `HostEngine` gets `drainFrames(maxBytes)`, which gives
the waiting events as one or more encoded batches:

- All of them in one if they fit.
- Else split in half, each half again, until each fits.
- An event that alone does not fit is a `RowsReady` or a `CopyReady`, the only
  ones that hold text. It is sent again with its rows left out, and an error is
  logged with its size. The app already takes a copy with fewer rows than
  asked, so a copy is short, not stuck.

`HostEngine::drain` (one batch of any size) was removed in 6c: `drainFrames` is the one way out. The limit a program
uses is `MAX_FRAME_BYTES`; a test makes it small.

**Progress is paced** (added in step 8, for the VSCode extension). The engine
says how far a load or a panel has got after every block: with 16 logs of
100 MB, about 800 times in one pass of a filter. The engine's outbox keeps only
the newest of each, but the program drained it as soon as it woke, so each one
went as a frame. In VSCode each frame is a `postMessage` and a turn of the app
in WASM, and the page froze for up to 1.5 s.

`ProgressPacer` sits between `HostEngine::drainEvents` and
`HostEngine::frames`, in `HostProgram::pump`:

- `LoadProgress`, and `PanelProgress` of each panel, wait; the newest of each
  kind replaces the older, as in the outbox.
- Any other event (rows, an error, the end of a load or a panel) goes at once,
  after the progress that waits, in order. A scroll is not slowed.
- Progress alone goes at once if none went for `progressInterval`
  (`HostSettings`, 200 ms), else when it has: a thread of the program wakes then
  and pumps.
- Progress that waits when the program ends is not sent.

With the 16 logs, a filter now gives about 5 frames where it gave about 3,300
in 4 s.

The 10,000-rows constant that two places repeat (`RequestCheck.cpp`,
`SelectedLines.h`) is not touched by this step.

### 5.8 High-level design

```mermaid
sequenceDiagram
    participant H as Host
    participant R as ReadLoop
    participant P as HostProgram
    participant E as HostEngine
    participant V as VirtualFileSystem
    participant W as FrameWriter

    H->>R: frame: FileAdded, FileCompleted
    R->>P: onFrame
    P->>V: add, complete
    H->>R: frame: engine request (OpenFiles)
    R->>P: onFrame
    P->>E: post(bytes)
    E->>V: open(name) on a pool thread
    V-->>W: FileWanted, if it is not complete
    E-->>P: wake (engine thread)
    P->>E: drainFrames
    P->>W: send(ENGINE, batch)
    W->>H: frame
    H->>R: stdin ends
    R->>P: onEnd(none)
    P->>R: cancel, join
    P->>E: stop
    P->>W: finish
    P-->>H: exit 0
```

### 5.9 Low-level design

```mermaid
classDiagram
    class HostSettings {
        +cacheFolder
        +threads
        +openTimeout
        +logLevel
        +maxFrameBytes
    }
    class HostPorts {
        +caches: CacheStore*
        +disk: FileSystem*
    }
    class HostProgram {
        +HostProgram(PipeIn, PipeOut, HostPorts, HostSettings)
        +run() int
    }
    class FrameLogHandler { <<LogHandler>> }
    class HostArguments { <<static>> +parse(args) expected~HostOptions,string~ +usage() }
    HostProgram --> ReadLoop
    HostProgram --> FrameWriter
    HostProgram --> HostEngine
    HostProgram --> VirtualFileSystem
    HostProgram --> FrameLogHandler
    FrameLogHandler --> FrameWriter
    Main --> HostArguments
    Main --> StdioPipes
    Main --> HostProgram
```

- **`HostProgram`** (`iv_host`). The constructor takes the two pipes, the ports
  the caller decides on (`caches`: the `VolumeCacheStore`, may be
  null; `disk`: null unless `--open-paths`) and the settings. `run()` blocks until the program is over,
  then returns the exit code. It makes, in this order: the log handler, the
  `FrameWriter`, the `VirtualFileSystem`, the `HostEngine`, and last the
  `ReadLoop`, so that no frame comes before what handles it exists.
  - `onFrame` runs on the read thread: `ENGINE_MESSAGE` goes to `post`, and a
    refusal it gives goes back as a frame; `VIRTUAL_FILE_MESSAGE` is decoded and
    applied to the files; a `LOG_MESSAGE`, or a kind not known, is skipped with
    a warning.
  - The wake of the engine runs on an engine thread: it drains and sends,
    under a lock so that two wakes never send their batches out of order. It
    never waits for the pipe, so the engine never does.
  - `VirtualFileSystem::onOpen` sends `FileWanted`.
  - A `FrameWriter` that breaks, or a `ReadLoop` that ends, wakes `run`.
- **`FrameLogHandler`** (`iv_host`) is a `base::LogHandler` that makes a
  `LogRecord` of each message of a level the setting lets through and queues it
  with `sendLog`; the time is the clock's. A fatal message also goes to stderr,
  before the process ends. It holds the writer by `shared_ptr`, so a thread that
  logs while the program ends never reaches a writer that is gone.
- **`HostArguments`** (`apps/engine`) reads the words, with the usage text.
- **`Main`** (`apps/engine`): arguments, then `StdioPipes::takeOver`, then
  a `DiskCacheStore`, a `RootedCacheStore` over it if there is a folder, and a
  `StdFileSystem` if `--open-paths`, joined as a `VolumeCacheStore`, then
  `HostProgram(...).run()`.
- **Exit codes:** 0, stdin ended. 1, a read or a write failed, or a frame from
  the host was wrong. 2, the arguments were wrong.
- **The level of the logs built in.** The libraries decide at compile time what
  a log call is. A CMake variable `IV_LOG_LEVEL` is passed on as a definition
  of every target, and the two Linux presets set it to 5 (debug), so that
  `--log-level debug` has something to send. Other builds are as they were.

### 5.10 Pseudo code

```text
HostProgram::run():
    previous = LogHandler::get()
    writer   = shared FrameWriter(out, onBroken = [] { finish(1) })
    LogHandler::setHandler(FrameLogHandler(writer, settings.logLevel))
    files    = VirtualFileSystem(settings.openTimeout)
    files.onOpen(name -> writer.send(VIRTUAL_FILE, encode(FileWanted{utf8(name)})))
    engine   = HostEngine(files, ports.caches, ports.disk, EngineSettings{},
                          settings.threads, wake = pump)
    loop     = ReadLoop(in, onFrame, onEnd = why -> finish(why ? 1 : 0))
    wait until finish(code) was called
    loop.reset()                 // cancels the read, then joins
    engine.reset()               // an open that waits gives up
    writer.finish()              // what is queued is written, if the pipe still takes it
    LogHandler::setHandler(previous)
    return code

finish(code):            // the first call counts
    lock; if code not set: set it; wake run

pump():                  // on an engine thread
    lock sendLock
    for batch in engine.drainFrames(settings.maxFrameBytes):
        writer.send(ENGINE_MESSAGE, batch)

onFrame(frame):          // on the read thread
    switch frame.kind:
      ENGINE_MESSAGE:
          if refusal = engine.post(frame.payload): writer.send(ENGINE_MESSAGE, refusal)
      VIRTUAL_FILE_MESSAGE:
          message = VirtualFileWire::decode(frame.payload)
          if error: log fatal "a wrong message about files"; finish(1); return
          visit message:
              FileAdded     -> files.add(fromUtf8(name), {fromUtf8(diskPath), identity})
              FileCompleted -> files.complete(fromUtf8(name))
              FileFailed    -> files.fail(fromUtf8(name), {IO, why})
              FileRemoved   -> files.remove(fromUtf8(name))
              FileWanted    -> log warning "from the wrong side"
      other: log warning "a frame of a kind not known"

HostEngine::drainFrames(max):
    events = bridge.drain()
    return fit(events, max)

fit(events, max):
    bytes = Wire::encode(events)
    if bytes.size <= max: return [bytes]
    if events.size > 1: return fit(first half) + fit(second half)
    event = withoutRows(events[0])            // RowsReady, CopyReady
    log error "rows of N bytes do not fit a frame"
    return [Wire::encode([event])]

VirtualFileSystem::open(name):
    disk = StdFileSystem.open(path of name)
    if error: return Error{code, "cannot open the file " + name}
```

### 5.11 Files to change

| File | What |
|---|---|
| `modules/ports/include/iv/ports/PipeIn.h` | `cancel()` |
| `modules/host/src/ReadLoop.cpp`, `include/.../ReadLoop.h` | The destructor cancels, then joins |
| `modules/platform/{include/iv/platform/StdioPipes.h,src/StdioPipesPosix.cpp,src/StdioPipesWindows.cpp}` | `cancel()`; `poll` and a pipe of its own |
| `modules/host/include/iv/host/HostProgram.h`, `src/HostProgram.cpp` | New |
| `modules/host/include/iv/host/FrameLogHandler.h`, `src/FrameLogHandler.cpp` | New |
| `modules/host/include/iv/host/VolumeCacheStore.h`, `src/VolumeCacheStore.cpp` | New: a `CacheStore` that gives each volume its own store, or none |
| `modules/host/include/iv/host/HostEngine.h`, `src/HostEngine.cpp` | A `disk` file system for `FILES`; `drainFrames` |
| `modules/host/src/VirtualFileSystem.cpp` | The error of an open names the file by its name |
| `modules/host/CMakeLists.txt` | The new sources |
| `apps/engine/{CMakeLists.txt,Main.cpp,HostArguments.h,HostArguments.cpp}` | New: the program `iv_engine` |
| `CMakeLists.txt`, `CMakePresets.json` | `apps/engine` is built without `IV_BUILD_UI`; `IV_LOG_LEVEL`, set to 5 by the two Linux presets |
| `tests/host/FakePipes.h` | `cancel()` in the fakes; a pipe that the test feeds while the program runs |
| `tests/host/HostProgramTest.cpp`, `FrameLogHandlerTest.cpp` | New |
| `tests/host/HostEngineTest.cpp`, `VirtualFileSystemTest.cpp` | Cases for `drainFrames`, for `disk`, and for the error without a path |
| `tests/engine/EngineProgramTest.cpp`, `tests/engine/HostArgumentsTest.cpp` | New: the program as a process (POSIX); the arguments |
| `tests/platform/StdioPipesTest.cpp` | `cancel` |
| `sdk/python`, `apps/web/server` | None. They move in 6c |

### 5.12 Verification

| Test | What it proves |
|---|---|
| `HostProgramTest` with fake pipes, the real engine and `tests/data/Sample.log` | `FileAdded` and `FileCompleted`, then an `OpenFiles` of the name: the events of the load come back as frames and decode |
| | An open before `FileCompleted` sends `FileWanted`, and the load ends after `FileCompleted` |
| | `FileFailed`: the load's error says why, with no path in it |
| | A `FILES` ref fails without `disk`, and loads with it |
| | Bytes that are not a request: a `RequestError` frame, and the program goes on and takes the next request |
| | A wrong message about files: exit 1, and a fatal record before it |
| | A frame of a kind not known, and a `LOG_MESSAGE` from the host: skipped, with a warning record at `warning` and none at `error` |
| | The end of stdin: exit 0, the queued frames are out, and the engine's threads are gone |
| | A stdout that breaks: exit 1, with no hang, though stdin stays open |
| | A small `maxFrameBytes`: every frame is at most that; a row that alone is too large comes with no rows, and an error record |
| `VolumeCacheStoreTest` | A `HOST` ref is cached under the folder by its name; a `FILES` ref beside its file, in `.iv_cache`; a volume with no store gets none |
| `FrameLogHandlerTest` | Each severity and the level; fatal also on stderr; a log after the writer finished is dropped, not a crash |
| `HostEngineTest`, `VirtualFileSystemTest` | `drainFrames` splits and keeps the order; `disk`; the error of an open has the name and no path |
| `HostArgumentsTest` | Each option; the defaults; a missing value, a value that is wrong, a twice, an unknown option |
| `EngineProgramTest` (POSIX) | The built `iv_engine` as a process: a conversation over its pipes opens a file and gets rows; stdout holds only frames, though a library prints; stdin closed gives exit 0; a wrong option gives exit 2 and the usage on stderr; `--open-paths` is what lets a `FILES` ref load |
| `StdioPipesTest` | `cancel` wakes a read that waits, from another thread, and later reads give 0 |
| Linux | The musl and glibc builds of step 5 build it and run the same tests. On this Mac only after the rest is done, at 2 jobs |

ThreadSanitizer and AddressSanitizer run once, at the end of step 6, over the
host's tests and `EngineProgramTest`.

### 5.13 Open points

- **The row of a frame that is too large** is sent with no rows (§5.7). The
  other way is to refuse in the engine, by a cap on a copy's bytes, which needs
  the engine to count them and a request error to tell the app. Taken here: it
  costs one function, and a line of 256 MiB is far from a log.
- **The program's name** is `iv_engine`. It is the one the Python package and
  the extension will ship.
- **One engine per process**, as decided: no request names an engine.

## 6. Part 6c: the Python SDK on the program

### 6.1 Summary

| | As-is | To-be |
|---|---|---|
| What `ivlogcat` is | A Python package with a native module (nanobind), which holds the engine in the host's process | Plain Python, which starts `iv_engine` and speaks the frames of §2 |
| Build of the package | Python's headers, nanobind, and a build for each Python version and glibc | Copies of `.py` files, the code `flatc` makes, and the program. One wheel for each platform, any Python 3 |
| A crash in the engine | Ends the host's process, and every viewer in it | Ends one engine's process: its calls raise `EngineError` |
| `VirtualFileSystem` | The C++ class, with Python callbacks from engine threads | A table in Python, which sends each change to the programs that hold an engine |
| `Engine.post` | Returns the bytes of a refused request | Returns nothing: a refusal comes through `drain`, in order with the events |
| `on_open`, `on_wake` | Called on an engine's thread, with the GIL taken there | Called on the thread that reads that engine's stdout |
| Logs of the engine | stderr of the host's process | Python's `logging`, logger `ivlogcat.engine` |
| `FileFailed.why` of the example host | `str(error)`, which may name a path of the host's disk | A text that names none (§5.6) |
| Tests | One test of the module; the engine runs in the test's process | The real program, a fake one written in Python, and the golden frames of 6a |

### 6.2 Philosophy

- The package is Python only: nothing in it is built for a Python version.
- The names of the classes and their calls stay as they were, unless a process
  makes it wrong (§6.1, `post`).
- One `Engine` is one process. It is never shared, and it ends when the `Engine`
  is closed or its host's process ends.
- A thread of the package always reads stdout, another always reads stderr
  (§2.5). A call from the host only writes.
- One writer at a time on each stdin.
- A callback of the host never runs with a lock of the package held.
- A process that ends when it should not is an error that the host sees at its
  next call, after the events it had sent.
- What a viewer may see holds no path of the host's disk.
- The tests use a fake program over a mock, and the real program over both.

### 6.3 High-level design

```mermaid
flowchart LR
    subgraph host [Host process: Python]
        H[host code] -- post, add, complete --> E[Engine]
        H -- drain --> Q[queue of batches]
        VFS[VirtualFileSystem: the table]
        E -- stdin writer, one lock --> IN
        RD[reader thread] --> Q
        RD -- FileWanted --> VFS
        RD -- LogRecord --> LG[logging: ivlogcat.engine]
        ER[stderr thread] --> LG
        VFS -- FileAdded and the rest --> E
        RD -. on_wake .-> H
        VFS -. on_open .-> H
    end
    subgraph program [iv_engine, one for each Engine]
        IN[(stdin)] --> P[HostProgram]
        P --> OUT[(stdout)]
        P --> ERR[(stderr)]
    end
    OUT --> RD
    ERR --> ER
```

```mermaid
sequenceDiagram
    participant H as Host
    participant F as VirtualFileSystem
    participant E as Engine (Python)
    participant P as iv_engine

    H->>F: add(name, path, identity)
    H->>E: Engine(files, on_wake)
    E->>P: start, --threads, --cache-folder, ...
    E->>F: attach(E)
    F->>P: FileAdded (and FileCompleted) for each file already there
    H->>E: post(OpenFiles)
    E->>P: ENGINE_MESSAGE
    P-->>E: FileWanted(name)
    E->>F: wanted(name)
    F->>H: on_open(name)
    H->>F: complete(name)
    F->>P: FileCompleted(name), to each engine
    P-->>E: ENGINE_MESSAGE: EventBatch
    E->>H: on_wake, once the queue was empty
    H->>E: drain() gives the batch
    H->>E: close()
    E->>P: stdin closed
    P-->>E: stdout ends, exit 0
```

### 6.4 Low-level design

```mermaid
classDiagram
    class Engine {
        +Engine(files, on_wake, cache_folder, threads, program, log_level)
        +post(request: bytes)
        +drain() bytes|None
        +close()
    }
    class VirtualFileSystem {
        +VirtualFileSystem(timeout)
        +add(name, disk_path, identity)
        +complete(name) bool
        +fail(name, why) bool
        +remove(name) bool
        +on_open(callback)
        +identity(name) str
        -attach(engine)
        -detach(engine)
        -wanted(name)
    }
    class FrameParser { +feed(bytes) +next() Frame|None }
    class FileMessage { <<module _file_wire>> +encode(msg) +decode(bytes) }
    class LogRecord { <<module _log>> +decode(bytes) }
    class EngineError { <<exception>> }
    Engine --> VirtualFileSystem
    Engine --> FrameParser
    Engine ..> FileMessage
    Engine ..> LogRecord
    Engine ..> EngineError
```

**The modules of `ivlogcat`** (the leading underscore says a host does not use
them; `__init__` exports `Engine`, `VirtualFileSystem`, `EngineError`, `wire`):

- `_frames.py`: `FrameKind`, an `enum.IntEnum` (`ENGINE_MESSAGE`,
  `VIRTUAL_FILE_MESSAGE`, `LOG_MESSAGE`, as in C++), `Frame`, `MAX_FRAME_BYTES`;
  `encode_frame(kind, payload)`; `FrameParser` (`feed`, `next`), which keeps the
  bytes of a frame that is not whole, never reserves an announced length at
  once, and raises `FrameError` for a length above the limit. It is the
  Python twin of `FrameReader` (§4.5).
- `_file_wire.py`: the five messages as `NamedTuple`s (`FileAdded`, ...),
  `encode(message)` and `decode(payload)`, over the Python code `flatc` makes
  of `virtual_files.fbs`. A payload that is not one raises `FrameError`.
- `_log.py`: `decode(payload)` gives `(severity, time_ms, text, dropped)`.
- `_engine.py`: `Engine`, and `find_program` (the `program` argument, else the
  `IV_ENGINE_PROGRAM` variable, else `ivlogcat/bin/iv_engine`, `.exe` on
  Windows; `EngineError` if none is there).
- `_virtual_files.py`: the class `VirtualFileSystem`.

**`Engine(files, on_wake, cache_folder=None, threads=4, program=None, log_level=None)`**

- `program` is a path or a list of words (a fake in a test is `[sys.executable,
  "fake.py"]`). `files` gives `--open-timeout`, rounded up to whole seconds.
- `log_level` is `"fatal"` ... `"verbose"`. None takes the level of the logger
  `ivlogcat.engine` as it is when the engine starts: critical is fatal, error,
  warning, info, and debug is debug.
- It never passes `--open-paths`. A viewer reaches the files the host added, and
  no others (§3).
- `post(request)` writes one `ENGINE_MESSAGE` frame. It returns nothing and
  raises `ValueError` if the engine is closed, `EngineError` if the process has
  ended or the pipe is broken.
- `drain()` gives the next batch, or None if there is none. A batch is the
  payload of an `ENGINE_MESSAGE` frame: an `EventBatch`, or the
  `RequestErrorBody` of a request that was refused. After `close` it raises
  `ValueError`. After the process ended it gives what was queued, then raises
  `EngineError`.
- `on_wake()` is called when the queue goes from empty to not empty, and once
  when the process ends. A host drains until None each time it wakes, so no wake
  is lost.
- `close()` closes stdin, waits up to 10 seconds for the program to end, and
  kills it after that. Both reader threads are joined. It may be called twice,
  and from `__exit__`.
- An `EngineError` has the exit code and the last lines of stderr in its
  message.

**`VirtualFileSystem(timeout=None)`** keeps `name -> entry` under one lock. An
entry is `disk_path`, `identity` and a state: pending, complete, or failed with
its text.

- `add`, `complete`, `fail`, `remove` change the table and, still under the lock,
  write the frame to each attached engine: the writes have the order of the
  changes. `complete`, `fail`, `remove` give False for a name not in the table.
  `identity(name)` raises `KeyError`.
- `attach(engine)` takes the lock, writes `FileAdded` for each entry, then
  `FileCompleted` or `FileFailed` for those that are not pending, and adds the
  engine to the set. A file added during the attach is not lost and not twice.
- `wanted(name)` is the reader thread's call for a `FileWanted`. If the entry
  is pending it calls `on_open(name)`, after the lock is let go. A complete,
  failed or unknown name is ignored: its message is already on the way.
  Two engines may both ask; the host handles that, as before.
- The lock is held while a frame is written to a pipe, which the program always
  reads (§2.5), so the wait is short and ends.

### 6.5 Pseudo code

```python
def Engine.__init__(files, on_wake, ...):
    argv = [*find_program(program), "--threads", n, "--log-level", level]
    argv += ["--cache-folder", folder] if folder
    argv += ["--open-timeout", ceil(files.timeout)] if files.timeout
    process = Popen(argv, stdin=PIPE, stdout=PIPE, stderr=PIPE, bufsize=0)
    start thread read_stdout, thread read_stderr
    files.attach(self)             # replays the table

def write(kind, payload):          # post, and the files' messages
    with write_lock:
        if closed or failed: raise
        try: write_all(process.stdin, encode_frame(kind, payload))
        except BrokenPipeError: fail("the pipe to the program broke"); raise

def read_stdout():
    parser = FrameParser()
    while chunk := os.read(process.stdout, 1 MiB):
        parser.feed(chunk)
        while frame := parser.next():
            match frame.kind:
                ENGINE_MESSAGE: push(frame.payload)            # wakes if the queue was empty
                VIRTUAL_FILE_MESSAGE: m = decode(frame.payload)       # FileWanted only
                        files.wanted(m.name)
                LOG_MESSAGE: log(decode(frame.payload))
                other:  logger.warning("frame of unknown kind skipped")
    # the end of the pipe, or an error of the parser
    code = process.wait()
    if not closing: fail(f"the program ended with code {code}")
    files.detach(self); on_wake()

def read_stderr():
    for line in process.stderr: logger.error("stderr: %s", line)

def close():
    closing = True
    process.stdin.close()
    if process.wait(10) times out: process.kill()
    join both threads; files.detach(self)
```

A wrong frame from the program (a length above the limit, a payload that is not
a message of its kind) fails the engine like a death does, and kills the
process: the host cannot trust what follows.

### 6.6 What the program's logs become

A record goes to `logging.getLogger("ivlogcat.engine")` at the level of its
severity (§2.4), with `created` set from `time_ms`, so that a handler shows the
program's time. A record with `dropped` above 0 is followed by a warning that
says how many were lost. stderr is read by its own thread and logged line by
line as `ivlogcat.engine.stderr`, at error. A host that wants the file of §2.4
adds a handler to the logger.

### 6.7 The package, and what goes away

- `sdk/python/CMakeLists.txt` no longer builds a module. It copies the `.py`
  files, runs `flatc --python` on `logcat.fbs`, `virtual_files.fbs` and
  `log.fbs`, copies FlatBuffers' Python library, and puts `iv_engine` in
  `package/ivlogcat/bin/`. The folder `package/` can be put on a path and used.
- `cmake/Dependencies.cmake`: nanobind and `Development.Module` go. `Python`
  needs only the interpreter, for the test.
- `pyproject.toml`: scikit-build-core stays, to build `iv_engine` with the CMake
  of the repository and install it in `ivlogcat/bin`. The wheel is tagged
  `py3-none-<platform>` (`wheel.py-api = "py3"`), and the floor of Python is 3.9.
  A wheel for Linux that must run on every distribution takes the program
  of the musl build; how it gets there is left (§6.10).
- `HostEngine::drain` (one batch, for the module) goes: `drainFrames` is the
  one way out.
- `apps/web/server` changes nothing: the WebSocket of the example host speaks the
  same binary messages. Only the refusals now arrive through `drain`, in order.
- The example host: `engine.post` has no answer to send; the pump sends only
  what `drain` gives. `Tickets.get` reports a failure to the engine as one
  fixed text (`the log could not be got`) and logs the real error, except a
  `ValueError` of its own, whose text it wrote. `engine.close` stays in a
  thread.

### 6.8 Files to change

| File | What |
|---|---|
| `sdk/python/ivlogcat/__init__.py` | Imports from the new modules; `EngineError`; the doc is about a process, and says `post` has no answer |
| `sdk/python/ivlogcat/_frames.py`, `_file_wire.py`, `_virtual_files.py`, `_log.py`, `_engine.py` | New |
| `sdk/python/src/Module.cpp` | Deleted |
| `sdk/python/CMakeLists.txt`, `pyproject.toml` | As §6.7 |
| `cmake/Dependencies.cmake`, `CMakeLists.txt`, `CMakePresets.json` | No nanobind. `IV_BUILD_PYTHON` needs a Python interpreter, and no more |
| `modules/host/include/iv/host/HostEngine.h`, `src/HostEngine.cpp` | `drain` removed |
| `sdk/python/examples/host.py` | As §6.7 |
| `sdk/python/tests/test_frames.py` | New |
| `sdk/python/tests/test_golden.py` | New: the frames of `tests/data/host/frames.hex` |
| `sdk/python/tests/test_virtual_files.py` | New: the table, with a fake engine that records what it is sent |
| `sdk/python/tests/test_engine.py` | The real program; `test_engine_fake.py` a fake one (below) |
| `sdk/python/tests/test_host.py` | The text of a failure |
| `docs/upgrade/06_modularity/ARCHITECTURE.md`, this file | State |

### 6.9 Verification

| Test | What it proves |
|---|---|
| `test_frames`: a stream cut at every byte, a zero-length frame, many frames in one chunk, a length above the limit, a 4 MiB payload in 1 KiB pieces | The parser gives the same frames for any cut and refuses garbage without reserving it |
| `test_golden`: each frame of `frames.hex` | Python reads what C++ wrote: the fields are those of 6a's test; and what `_file_wire.encode` gives, `decode` reads back, and the C++ program reads (in `test_engine`) |
| `test_virtual_files` with a fake engine | `add` before and after an attach gives every engine each message once, in order; `complete`, `fail`, `remove` of a name that is not there give False; `wanted` calls `on_open` only for a pending entry and after the lock is let go; `identity` |
| `test_engine`, the real `iv_engine` | The test that loaded logs through the host's files (two files, one still to come, `on_open`, `complete`), now through a process; the same files read again from caches with no `on_open`; a refused request comes through `drain` as `InvalidArgument`; bytes that are not a request too; closing while a file is waited for does not hang; an `Engine` closed gives `ValueError`; two engines on one `VirtualFileSystem` both load |
| `test_engine_fake`, a fake program in Python | A program that dies: the queued batches come first, then `EngineError` with the exit code and stderr; `on_wake` is called; a program that writes a frame of a wrong length or a wrong payload: `EngineError`, process killed; stderr is drained: a fake that writes 1 MiB to stderr does not block; log records reach the logger with the level, the time and the drop warning; a fake that never ends: `close` kills it after the wait (the wait is a parameter, short in the test); a program that is not found: `EngineError` before any thread starts; a frame of an unknown kind is skipped with a warning |
| `test_host` | A failure's text holds no path |
| Build | `ivlogcat_package` builds with no Python on the machine; the `package/` folder works on a Python 3.9 and on 3.15, if both are at hand |
| Wheel | One build of the wheel, at 2 jobs, on this Mac, said before it runs: it holds `iv_engine` and no `.so`, and its tag is `py3-none-macosx_*` |
| Sanitizers | Not in 6c: the Python code is not built with them. The program's run is covered at the end of step 6 |

### 6.10 Open points

- **A Linux wheel that is static.** Built on the host's compiler the program
  needs its glibc. The musl program of step 5 must be what goes in the wheel; a
  script that builds the wheel in that container is left until the wheel is
  published.
- **Windows.** `subprocess` and `os.read` on a pipe work there, but the pipe is
  4 KiB (§2.5): a large frame is slow. Not measured: no Windows here.
- **A host that never closes an `Engine`** keeps a process. When the host's own
  process ends, stdin closes and the program ends, so only a long-lived host
  with a leak sees it. `Engine` has `__enter__` and `__exit__`.
- **`threads`** stays per engine, 4 by default, as before.

## 7. Part 6d: the streams

### 7.1 Summary

| | As-is | To-be |
|---|---|---|
| Devices for a remote app | None: `RemoteWiring::streamer()` is null, and the web host's adb is the browser's | The program talks to adb and writes the captures; the app drives it over the pipes |
| `Streamer` | `CaptureService`, in the process of the app | The same class, in the program, and `RemoteStreamer` in the app: a `Streamer` over a `ByteLink` |
| Messages of a stream | None on a wire (step 4 took them out of the engine's wire) | Their own: `stream.fbs`, in `iv_logcat_wire`, as frames of kind `STREAM_MESSAGE = 3` |
| What the engine follows | A host writes no file that its engine follows (`HostEngine` has no `GrowingFiles`) | The engine follows the captures that the program's `CaptureService` writes |
| Volumes the engine reads | `HOST`, and `FILES` with `--open-paths` | Also `CAPTURES`, with `--streams` |
| Caches of a capture | None in the program | Beside the capture, as `FILES` has them |
| Who may stream | Nobody | Only a program started with `--streams`: a viewer far away must not read the devices of the machine, as it must not read its files (§3). The SDK never passes it |
| Listing, saving and deleting past captures | In the app, over the capture store | Not here: see §7.9 |

### 7.2 Philosophy

- A stream is the app's to drive, the program's to run. The program decides
  nothing about when to start.
- The request is a message, and nothing answers it but the events of the
  stream. No call waits for a device (the `Streamer` contract).
- The program that was not asked for streams refuses them in words, and does
  not stay silent.
- The engine reads a capture as it does any file: through the file system of
  its volume, and followed through `GrowingFiles`.
- The messages of `Streamer` are a schema of their own: the engine's wire
  does not change.
- A frame of the wrong direction, or a payload that is not what its kind says,
  ends the connection, as the messages about files do (§2.1).
- The shutdown has an order: no more requests, then the engine, then the
  streams, then the devices, then the writer.
- What is built for one platform is checked on it, and said if it is not.

### 7.3 The wire

`modules/logcat/wire/schema/stream.fbs`, namespace `iv.logcat.stream.fb` (the
names `Message` and `Body` are those of `logcat.fbs` too), file identifier
`IVST` (it is in `iv_logcat_wire` because it carries the messages of
an api type, and the app's WASM needs it):

```fbs
enum DeviceStatus : ubyte { Ready, Offline, Unauthorized, Other }
enum StreamStatus : ubyte { Starting, Running, Stopped }

table StreamError { code: ubyte; message: string (required); }  // ErrorCode of iv/base/Error.h
table Device { serial: string (required); status: DeviceStatus; }

// To the program.
table StartStream { serial: string (required); ticket: ulong; }
table StopStream {}
table RetryDevices {}

// From the program.
table DevicesChanged { devices: [Device]; error: StreamError; }
table StreamChanged {
  ticket: ulong;
  status: StreamStatus;
  error: StreamError;     // why it stopped, if not asked to
  file_path: string;      // of the CAPTURES volume; empty if none was made
}

union Body { StartStream, StopStream, RetryDevices, DevicesChanged, StreamChanged }
table Message { body: Body (required); }
root_type Message;
```

- A frame of kind 3 holds one `Message`. Requests go to the program, events
  come from it; a message in the wrong direction ends the connection.
- `StreamWire` (static, in `iv/logcat/wire/StreamWire.h`) has `encode` and
  `decode` for the two variants `StreamRequest = variant<StartStream, StopStream,
  RetryDevices>` (new structs, beside `Streamer`) and `StreamEvent` (the type
  `Streamer.h` has: `DeviceList`, `StreamChanged`).
- `file_path` is a path of the program's machine: the viewer of a program with
  `--streams` is the user's own (the extension), so it may see it.
- The golden file `frames.hex` gets a frame of each message, for the Python and
  TypeScript readers.

### 7.4 High-level design

```mermaid
flowchart LR
    subgraph app [The app: WASM or native]
        A[app: StreamSource] --> RS[RemoteStreamer]
        AE[RpcBridge]
    end
    subgraph program [iv_engine --streams]
        HP[HostProgram]
        CS[CaptureService]
        HE[HostEngine]
        DS[AdbDeviceService]
        ST[DiskTempFileStore: captures]
        HP -- StartStream, StopStream, RetryDevices --> CS
        CS -- StreamEvent --> HP
        CS --> DS
        CS -- creates, appends --> ST
        CS -- follow, grew --> HE
        HE -- reads CAPTURES --> ST
        HP --> HE
    end
    RS <-- STREAM_MESSAGE --> HP
    AE <-- ENGINE_MESSAGE --> HP
    DS --> ADB[(adb server)]
```

```mermaid
sequenceDiagram
    participant A as App
    participant P as HostProgram
    participant C as CaptureService
    participant E as HostEngine

    A->>P: STREAM: RetryDevices
    P->>C: retry()
    C-->>P: wake, then drain gives DeviceList
    P-->>A: STREAM: DevicesChanged
    A->>P: STREAM: StartStream(serial, ticket)
    P->>C: start(serial, ticket)
    C-->>P: StreamChanged(STARTING, file)
    P-->>A: STREAM: StreamChanged
    A->>P: ENGINE: OpenFiles(file)
    P->>E: post
    E->>C: follow(file)
    C-->>P: StreamChanged(RUNNING)
    P-->>A: STREAM: StreamChanged
    loop whole lines arrive
        C-->>E: grew(extent)
        E-->>P: wake, then the events
        P-->>A: ENGINE: EventBatch
    end
    A->>P: STREAM: StopStream
    P->>C: stop()
    C-->>P: StreamChanged(STOPPED)
```

### 7.5 Low-level design

```mermaid
classDiagram
    class StreamWire { <<static, iv_logcat_wire>> +encode(StreamRequest) +encode(StreamEvent) +decodeRequest(bytes) +decodeEvent(bytes) }
    class StreamRequest { <<variant>> StartStream StopStream RetryDevices }
    class RemoteStreamer {
        +RemoteStreamer(ByteLink, wake)
        +start(serial, ticket)
        +stop()
        +retry()
        +drain() vector~StreamEvent~
        +received(bytes)
        +closed(why)
    }
    class Streamer { <<api>> }
    class HostProgram { -onStreamMessage(Frame) }
    class HostEngine { +HostEngine(files, caches, settings, threads, wake, HostEngineExtras) }
    class HostEngineExtras { <<struct>> disk captures growing }
    class VolumeCaches { <<struct>> files host captures }
    RemoteStreamer ..|> Streamer
    RemoteStreamer ..> StreamWire
    HostProgram ..> StreamWire
    HostProgram --> HostEngine
    HostEngine --> HostEngineExtras
```

- **`RemoteStreamer`** (`iv_bridge_rpc`, beside `RpcBridge`): a `Streamer` over a
  `ByteLink`, as `RpcBridge` is an `Engine`. `start`, `stop`, `retry` encode a
  request and send it. `received` takes a message from the program: a
  `DevicesChanged` or a `StreamChanged`, into a list of events; anything else
  ends the connection. `drain` gives the events and keeps only the newest
  `DeviceList`, as the contract says. `closed(why)` is the connection lost: the
  app is told once, with a `DeviceList` whose error says why and a
  `StreamChanged(STOPPED)` with the error for the stream it knows of, and later
  calls do nothing. Any thread may call it; the wake is called on the thread
  that handed the message in, and must not throw.
- **`HostEngineExtras`** replaces the `i_disk` argument of `HostEngine`:
  `disk` (`FILES`), `captures` (`CAPTURES`, a `FileSystem`) and `growing`, each
  optional. `Files` routes `CAPTURES` to `captures` when there is one. `growing`
  goes into the engine's `Ports`.
- **`VolumeCaches`** gets `captures`, the cache store of the `CAPTURES` volume.
  `Main` gives it the same `DiskCacheStore` as `files`: a capture's cache is
  beside it, and `DiskTempFileStore::remove` removes both.
- **`HostPorts`** gets `streams`: a struct `StreamPorts {devices, captures}`
  with the `DeviceService` and the `TempFileStore`; none means no streams.
  `captures` is also the `CAPTURES` file system of the engine.
- **`HostProgram`** with streams makes a `CaptureService(devices, captures,
  wake)` before the engine, and passes it to the engine as `growing`. Its wake
  is its own: `pumpStreams()` drains it, under a lock of its own. The service
  tells the engine of growth with its lock held, and so may be the one that
  wakes the engine; a single pump that took both locks could meet itself from
  both ends. `pump()`, the engine's, never touches the service.
  - `onFrame` takes kind 3 to `onStreamMessage`: decode; a request calls
    `start`, `stop` or `retry` of the service; an event, or a payload that is
    not a message, ends the program (exit 1, a fatal record), as for files.
  - Without streams the same requests are answered at once: `retry` by a
    `DevicesChanged` with no device and the error "this program streams
    nothing", `start` by a `StreamChanged(STOPPED)` with that error and the
    ticket it came with, `stop` by nothing.
  - `pumpStreams()` sends each event of the service as a kind 3 frame.
  - The order of the shutdown is `ReadLoop`, engine, `CaptureService`, the
    files, the writer (§5.3), with the device service and the store living in
    `Main` until after `HostProgram` is gone.
- **`apps/engine`:** two options. `--streams` turns streams on, and needs
  `--capture-folder <path>`, where captures are written: an error (exit 2)
  without it, and `--capture-folder` alone is an error as well. `Main` then
  makes `SocketTransport(AdbLocator::serverPort())`, `ProcessServerLauncher`,
  `AdbDeviceService` with the default `AdbTimes`, and
  `DiskTempFileStore(folder, "logcat")`, as the desktop's `Provider` does. Before it
  serves it calls `removeOlderThan` of the store with 3 days, which is what
  `PruneTask` of `apps/common` does at the desktop (that class is the app's, so
  the program does not link it).

### 7.6 Pseudo code

```cpp
// HostProgram::onStreamMessage(frame)
auto message = StreamWire::decode(frame.payload);          // a request or an event
if (!message || !std::holds_alternative<StreamRequest>(*message)) fatalWrongFrame();
if (!m_capture) {                                          // no --streams
  std::visit(overloaded{
    [&](const StartStream& s) { send(StreamChanged{s.ticket, STOPPED, notOn(), {}}); },
    [&](const RetryDevices&)  { send(DeviceList{{}, notOn()}); },
    [&](const StopStream&)    {}},
    request);
  return;
}
std::visit(overloaded{
  [&](const StartStream& s) { m_capture->start(s.serial, s.ticket); },
  [&](const StopStream&)    { m_capture->stop(); },
  [&](const RetryDevices&)  { m_capture->retry(); }},
  request);

// HostProgram::pump()                       under m_pumpMutex
for (auto& batch : m_engine->drainFrames(max)) writer.send(ENGINE_MESSAGE, batch);
if (m_capture) for (auto& event : m_capture->drain())
  writer.send(STREAM_MESSAGE, StreamWire::encode(event));

// RemoteStreamer::received(bytes)
auto event = StreamWire::decodeEvent(bytes);
if (!event) { close("a message of streams that is wrong"); return; }
lock; m_events.push_back(std::move(*event)); unlock; m_wake();

// RemoteStreamer::drain()
lock; take all; keep only the newest DeviceList; return in order.
```

### 7.7 Files to change

| File | What |
|---|---|
| `modules/logcat/wire/schema/stream.fbs` | New |
| `modules/logcat/wire/include/iv/logcat/wire/StreamWire.h`, `src/StreamWire.cpp`, `CMakeLists.txt` | New; the schema made like `logcat.fbs` |
| `modules/logcat/api/include/iv/logcat/api/Streamer.h` | `StartStream`, `StopStream`, `RetryDevices` and `StreamRequest`: plain data |
| `modules/bridge/rpc/include/iv/bridge/RemoteStreamer.h`, `src/RemoteStreamer.cpp`, `CMakeLists.txt` | New |
| `modules/host/include/iv/host/Frame.h` | `FRAME_KIND_STREAM_MESSAGE = 3` |
| `modules/host/include/iv/host/HostEngine.h`, `src/HostEngine.cpp` | `HostEngineExtras`; `CAPTURES` routed; `growing` |
| `modules/host/include/iv/host/VolumeCacheStore.h`, `src/VolumeCacheStore.cpp` | `captures` |
| `modules/host/include/iv/host/HostProgram.h`, `src/HostProgram.cpp` | `StreamPorts`; `CaptureService`; `onStreamMessage`; pump; shutdown |
| `modules/host/CMakeLists.txt` | `iv_logcat_capture` and `iv_bridge_rpc` are linked |
| `apps/engine/HostArguments.h`, `.cpp`, `Main.cpp`, `CMakeLists.txt` | `--streams`, `--capture-folder`; the adb parts; `iv_device` |
| `tests/host/GoldenFramesTest.cpp`, `tests/data/host/frames.hex` | Frames of kind 3 |
| `tests/logcat/wire/StreamWireTest.cpp`, `tests/bridge/RemoteStreamerTest.cpp` | New |
| `tests/host/HostProgramTest.cpp` | Cases of §7.8 |
| `tests/host/HostEngineTest.cpp`, `VolumeCacheStoreTest.cpp`, `tests/engine/HostArgumentsTest.cpp`, `EngineProgramTest.cpp` | Cases of §7.8 |
| `modules/logcat/app/include/iv/logcat/app/Cmd.h` | `StartStream`, `StopStream` and `RetryDevices` left it: the app's commands are now those of `Streamer.h` |
| `sdk/python/ivlogcat/_frames.py`, `tests/test_golden.py` | `FrameKind.STREAM_MESSAGE = 3` for the sake of the name; the SDK never sends or reads it, and a test finds the frames of kind 3 whole |
| `docs/upgrade/06_modularity/ARCHITECTURE.md`, this file | State |

### 7.8 Verification

| Test | What it proves |
|---|---|
| `StreamWireTest` | Each message goes round, with its fields; the devices of each status; an error with its code and text; a request is not an event; bytes that are not a message are an error; a changed byte never crashes |
| Golden | The frames of kind 3 in `frames.hex` are what is written, and read |
| `RemoteStreamerTest` with a fake link | `start`, `stop`, `retry` send the request; events come back in order; only the newest `DeviceList` is kept; a message that is wrong closes it once, with an error to the app; later calls are quiet; the wake is called |
| `HostProgramTest` with fake pipes, the real `CaptureService` and `FakeDeviceService` (`tests/logcat/capture/FakeDevices.h`), a temp folder | `RetryDevices` gives a `DevicesChanged`; `StartStream` gives `StreamChanged(STARTING, file)`; a fake device's lines are in the capture; `OpenFiles` of the file loads, follows the growth, and gives the rows as they come; `StopStream` ends it with `STOPPED` and the whole file loads; the cache of the capture is beside it |
| | Without `--streams`: `RetryDevices` and `StartStream` are answered with the error, with the ticket kept; `OpenFiles` of a `CAPTURES` file gives an error of the engine |
| | An event in a request frame, and bytes that are no message: exit 1 and a fatal record |
| | The end of stdin while streaming: exit 0, the device's log is closed, the threads are gone |
| `HostEngineTest` | `CAPTURES` is read through `captures`, and with none it is refused as not the host's |
| `VolumeCacheStoreTest` | A `CAPTURES` ref is cached beside its file |
| `HostArgumentsTest` | `--streams` with and without `--capture-folder`; `--capture-folder` alone |
| `EngineProgramTest` (POSIX) | The built `iv_engine --streams --capture-folder` against a fake adb server of the test (a socket that answers `host:devices`), for one conversation: devices listed over the pipes. With no adb: a `DevicesChanged` with an error, and no hang |
| Sanitizers | At the end of step 6, over these tests too |
| By hand | A real device, `iv_engine --streams` driven by `RemoteStreamer` from `iv_cli`, which the user does |

### 7.9 Open points

- **Past captures in a remote app.** Listing, deleting and saving them (the
  `past-streaming-data` volume of the explorer) need the capture store. They
  are another pair of messages, and belong with the explorer of the webview:
  step 8 decides them. The program already has the store, so adding them here
  later is a schema change only.
- **The folder pruned at start** uses the 3 days that `PruneTask` has. If the
  extension keeps its captures in VSCode's storage, the extension chooses
  `--capture-folder`.
- **A capture's path crosses the pipe** (§7.3). That is fine for the user's own
  extension; a host that wants streams for a viewer far away must send a name
  and keep the path, which this schema can do later with a `name` field.
- **One stream** at a time, as `CaptureService` has: a second `StartStream`
  ends the first.
- **`DeviceStatus` and `StreamStatus` are copied** into the schema, as
  `Severity` is: a test checks that each value matches the C++ enum.
