# Phase 6, step 6: the host program — design

**Status:** the wire format (§2) is agreed. Part 6a, the codec (§4 on), is
built: debug and release 821 tests, web 724, clang-tidy clean on the new
sources. Not yet done: ThreadSanitizer and AddressSanitizer (at the end of step
6), the build on Linux, and the Windows source, which no compiler here has
seen. Parts 6b to 6d are named in §4.1 and designed when their turn comes.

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
nobody waits for an answer.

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
| 6b | The program: arguments, the engine, the files and the logs wired to the codec; real paths only if an argument says so; the cap on a copy | later |
| 6c | The Python SDK on the program, and the end of the native module | later |
| 6d | The streams: the messages of `Streamer` and a `CaptureService` in the program | later |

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
  not interrupt a read that waits (a pipe cannot be): the owner has the pipe
  closed first, as 6b does when stdin ends.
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
