# I/O loop: intent

This file states what the I/O loop must give, and why. The I/O loop is the way that the apps wait for devices, sockets, pipes and timers without a thread for each wait.

These words have one meaning in the I/O loop documents:

| Term | Meaning |
|---|---|
| wait | A time when code does nothing until bytes, a timer or another event comes. |
| blocking call | A call that holds its thread during a wait, such as a read with a time limit. |
| I/O thread | A thread that spends almost all its time in a blocking call. |
| CPU thread | A thread that spends its time on work, such as parsing, filtering or decoding. |
| loop | One thread that waits for many events at the same time, and gives each event to the code that waits for it. |
| event | Something that the loop gives: bytes arrived, a write is done, a connection closed, a timer fired, or a message from another thread. |
| state machine | The code of one connection or one task, written as a state and a step. The step takes the state and one event, and gives the new state and a list of effects. In code, a state machine is an `mvu::Feature`, and its step is `apply`. |
| effect | A request that a step gives to the loop, such as "write these bytes", "start a timer" or "tell the app". The loop does it. The step does not. |
| port | An interface in `modules/ports` or a module's `api`. A platform gives one implementation for each target. |
| CPU pool | The one pool of threads that the app gives to CPU work: the engine's tasks and the decoding of video. The app makes it, and the engine and the mirrors use it. |
| lease | A resource that a state machine gives to a task with its work, such as a decoder with packets, or a file with bytes to write. While the task has it, the state machine does not. The task gives it back in an event. |
| task | One piece of work that a state machine gives to an executor, such as the CPU pool or the file worker. |
| mailbox | The thread-safe queue of one thread, where other threads put events for it: the queue of a loop, the queue of the UI, and the engine's outbox to the app. A mailbox can keep only the newest event of a kind, as the UI does for pictures. |
| file worker | One thread that does the work that waits on the system and cannot be an event: writes, large copies, on the web the calls to the browser's private file system (OPFS), and the start of the adb server. The loop and the engine give it tasks, and it sends back events. |

## 1. Why

This section explains the problems that the I/O loop must solve.

The apps use one thread for each wait. The `adb::Stream` port is blocking: a read waits with a time limit, and another thread cancels it. So each connection needs its own thread, and often two: one to read and one to write.

These are the threads of the integrated app. The desktop numbers are measured with `ps -M` and `sample` on macOS, with the release build. The web numbers come from the `PTHREAD_POOL_SIZE` of each page and from the count in its build file.

| Case | Threads | I/O threads |
|---|---|---|
| Desktop, idle, no device | 12 | 1: the device watcher |
| Desktop, two mirrors | 19 | 7: the device watcher, and 3 for each mirror (video and start-up, the server's log, the control channel) |
| Desktop, mirror, terminal and log stream | 21 | 7: the device watcher, 3 for the mirror, 2 for the shell (read, write), 1 for the log stream |
| Web, integrated page | 31 Workers, all made before `main()` | 13 outside logcat: 4 for each of 2 mirrors, 2 for the shell, 1 for an ADB daemon restart, 1 for the devices. 5 more for the streams of plugins. In logcat: 1 for the log stream, 1 that follows the caches of another tab, and 1 for each of the 2 OPFS stores. |

The other threads are the UI thread, the engine's pool and looper, and the system's own threads.

This causes these problems:

| Problem | Detail |
|---|---|
| The web | Each thread is a Web Worker. The page makes all the Workers of its pool before it starts, and each Worker loads the program. A larger pool makes the page slower to open and uses more memory. A thread also needs `SharedArrayBuffer`, so the host must send COOP and COEP headers. |
| Code | Each I/O thread brings locks, condition variables, a cancel from another thread, and an order of shutdown. Many headers say "last, so that it ends before what it uses". Each such rule is a place for a race. |
| Checks | Each feature needs a TSan run, because each feature adds threads. |
| Next features | Plugin helpers, the issue recorder, clipboard sync, device files and terminal tabs each add connections. With one thread for each wait, each one adds threads. |

None of the measured I/O threads does CPU work. Each one waits in `poll` on a socket, or on a condition variable.

## 2. Goals

This section lists the goals of the I/O loop.

1. On the web, the apps use at most 4 threads outside the logcat threads. The logcat threads are the CPU pool, the engine's looper, and the file worker.
2. The web pages make fewer Workers before they start. The pool of each page holds only what the page uses.
3. On desktop, one loop thread does the waits of all devices. The count of threads does not grow with the count of mirrors, shells or connections.
4. The user sees the same behavior as before. The speed, the time limits, the messages and the order of events do not change.
5. Each state machine can be tested without a thread, a socket or a device: a test gives it events and checks its state and effects.
6. Later features add connections without new threads.
7. The logcat side has no I/O thread of its own. The log stream runs on the loop, the engine follows the caches of another tab with its looper and pool, and one file worker does the file work.

## 3. Rules

This section lists the rules of the I/O loop.

### 3.1 The loop

- A thread that waits for I/O is a fault. Code waits only in the loop.
- One loop does the waits of the device features: the device watcher, the mirrors, the shells, and later the plugin helpers.
- The loop gives one event at a time. A state machine never runs on two threads at the same time. So a state machine needs no lock.
- A step never blocks. It does not read, write, sleep or wait. It gives effects, and the loop does them.
- A step is short. A step that takes long stops every connection. A debug build reports a step that takes longer than a limit.
- Work that uses the CPU stays on a CPU thread. Examples are the engine's work and the decoding of video. The CPU thread sends its result to the loop as an event.
- The loop reads the video of a mirror from its socket, and gives each packet to the CPU pool to decode. A decode of one picture takes some milliseconds, so on the loop it would hold back the keys, the shell and the log. On the web, WebCodecs decodes in the browser, with no thread of ours. The OpenH264 fallback decodes on the CPU pool.
- The engine and the decoding of video share one CPU pool. There is no thread for each mirror. The CPU pool keeps these rules:
  - The decoding of video starts before any task of the engine, also before the rows that the user waits for. A picture waits at most for one task of the engine to end.
  - The state machine of a mirror owns its decoder and its waiting packets. It leases the decoder and the waiting packets to one task, and leases again only when the decoder comes back. So the packets decode in their order, one task at a time, on any thread of the pool.
  - A decoder keeps its state in itself, not in a thread. OpenH264 does not start threads of its own.
  - The task gives back the decoder and the picture in one event. The state machine sends the picture to the UI, which keeps only the newest one.
  - The state machine owns a few picture buffers. It leases one with each decode, and the UI gives it back after it shows the picture. So the decode makes no new buffer for each picture.
  - If the decoder falls behind past a limit, the state machine drops the packets up to the next key frame, and asks the device for one.
  - The tasks of the engine are short, about one block each, so a picture does not wait long.
- File work is an effect. The loop gives it to the file worker, and gets an event when it is done. A disk can be slow, and on the web the main thread cannot use OPFS while it waits. One file worker serves the log stream, the caches and the temporary files.

### 3.2 State machines

- Data goes from one thread to another only through mailboxes. A task writes only to the mailbox of its state machine's loop. Only a loop writes to the mailbox of the UI or of the app.
- Each connection or task is a state machine: a state, and a step that takes the state and one event.
- The state is a value. It can be printed, compared, and shown in the UI.
- A time limit is a timer event. A cancel is an event. Neither comes from another thread.
- The model is the model of the app (the Elm Architecture) and of the engine's looper. The code base has one way to write a task that waits.
- C++ code does not use coroutines. A script that runs steps one after another is a Lua plugin, which has its own tasks and waits.

### 3.3 Tasks

- A task holds no state of its own between runs. An executor holds no state of a connection. It runs tasks by their priority, and does nothing more.
- A task can carry only these:
  - a leased resource, which it gives back in its result;
  - shared data that does not change, such as a snapshot of the filters;
  - its owner, which it carries back in its result and never calls.
- A task does not lock, and does not change data that another thread can read. It does not call its owner or another state machine. It does not start another task, and does not wait for one.
- A task ends with exactly one event to its state machine, also when it fails. That event is its only output.
- The state machine decides the order of its tasks, which ones run one at a time, and what to do after a failure. The executor does not.
- A resource has one owner at a time: the state machine, or the task that has it on lease. So it needs no lock.
- The tasks of the engine follow these rules: a row task takes its row reader on lease and gives it back with the rows.

### 3.4 The engine

- The engine uses the same looper type as the I/O loop, from `base`, but its own looper. The engine has no link to the device loop, because it can run in another process.
- A time in the engine, such as the period that follows the caches of another tab, is a timer of its looper. The file work of that period is a task of the pool.

### 3.5 Ports

- An I/O port does not block. It reports events to the loop. It has no read with a time limit, and no cancel from another thread.
- The app does not change. It still sends commands and gets messages. Only the code under the ports changes.
- The loop and its ports belong to the platform. The modules see only the port interfaces. A library that the platform uses does not show in the interfaces of the modules.

### 3.6 Targets

- On desktop, the loop is one thread of its own.
- On the web, the loop runs on the main thread, where the browser gives the results of I/O. The steps are short, so the UI does not stutter.
- In VSCode, the app runs in WebAssembly, as on the web. The same rules apply.

## 4. What the user gets

This section lists what the user sees.

- The apps behave as before.
- The web pages open faster and use less memory, because they make fewer Workers.
- A state can show in the UI, such as "Starting: waiting for video".

## 5. Targets

This section lists the targets.

| Item | Target |
|---|---|
| Web, integrated page: threads outside logcat | at most 4 |
| Web, integrated page: logcat threads | 8: the CPU pool's 6, the engine's looper, the file worker |
| Web, integrated page: Worker pool | the logcat threads and at most 4 others, about 12 |
| Desktop: I/O threads | 2, the loop and the file worker, for any count of mirrors, shells, log streams and connections |
| Desktop: threads for video | 0 of its own: the CPU pool decodes |
| Time from a video packet on the socket to its picture, during a large filter | at most one task of the engine longer than with no filter |
| Time from a key or a touch to the device | not longer than before |
| Time from a log line or a video frame on the socket to the app | not longer than before |
| Debug build: a step longer than the limit | reported |

## 6. Not in this feature

This section lists what the I/O loop does not change. Each item can come later.

- The engine's looper. It gets timers, but it stays a thread of its own. The pool becomes the CPU pool, and the engine is one of its users.
- The host program `iv_logcat_host` and its pipes.
- The plugin API. Plugin API 3 comes after the I/O loop, and its channels and taps use the loop.
- Coroutines in C++.

## 7. Open questions

This section lists the questions that are still open.

1. On Windows, a pipe does not work with `WSAPoll`. Do the pipes of plugin helpers use overlapped I/O on the loop, or a small bridge thread?
2. What limit for a step does the debug build use?
