# Phase 6, step 6: the host program — design

**Status:** started. The wire format (§2) is agreed; the rest of the design is
to be written, after step 5.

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
