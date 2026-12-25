# I/O loop: design

This document describes how the design meets [INTENT.md](INTENT.md). The words loop, event, state machine, effect, task, lease, mailbox, CPU pool and file worker have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

The protocol code of the apps does no I/O already. `adb::Handshake`, `adb::SyncPush`, `adb::ShellPacketReader`, `adb::DeviceListDecoder`, and the `PacketReader`, `StreamIntro` and `ControlCodec` of scrcpy take bytes and give results. Threads drive them with blocking reads. The design keeps the parsers and replaces the threads. A state machine for each feature drives the parsers from the events of one loop. In code, each state machine is an `mvu::Feature`, as the features of the app are: its step is `apply`. One handler, `io::Router`, gives each message to its feature and does the effects. One port, `ports::Reactor`, gives the loop its channels and its timers. The app does not change: `Mirror`, `Shell` and `DeviceService` keep their calls, and the app still drains their events.

| As is | To be |
|---|---|
| The device ports block: `adb::Stream`, `LiveSource`, `DeviceChannel`, `ShellChannel`, `ProcessChannel`, `DeviceLink`, `ShellLink`. A read waits with a time limit, and another thread cancels it. | One port, `ports::Reactor`, opens channels and timers, and reports events. Nothing in it waits. |
| Each connection has one or two threads. A mirror has 3. A shell has 2, and a restart of the adb daemon 1 more. A log stream has 1. The device watcher has 1. | One loop thread runs all state machines: `DeviceWatchUpdate`, `MirrorHubUpdate`, `ShellUpdate` and `IngestUpdate`. |
| `MirrorRun` checks `m_cancelled` under a lock after each step. A global lock, `serverStarts()`, keeps two server starts apart. | A stop is an event. The starts wait in a queue in `MirrorHubState`. |
| `OpenH264Sink` decodes on the video thread, and puts the picture in `PictureSlot`. | The mirror hub leases the decoder (`ports::VideoSink`) to a task of the CPU pool, with the packets that wait. The decoder puts the picture in `PictureSlot`, as before. |
| The engine's `Looper` is in `modules/logcat/engine/src` and has no timers. `JournalWatcher` has a thread of its own. | `base::Looper` has timers. A run's `JournalWatcher` starts a timer, and leases the journals to a task of the engine's pool. |
| On the web, two OPFS stores have a thread each. Each call proxies to that thread and sleeps. | One file worker serves both stores and the log stream. |
| On the web, each adb call proxies from a worker to the main thread, and the worker sleeps. | The loop runs on the main thread. `BrowserAdb.js` calls the loop back. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- One loop does the device I/O of a process. The engine has its own looper of the same type.
- A looper calls one handler. The engine's handler is its `Session`. The device loop's handler is `io::Router`.
- A state machine is an `mvu::Feature`. Its step, `apply`, is pure: a state and a message in, a state and outputs out.
- Effects do the I/O. A step never reads, writes, sleeps or waits.
- The parsers that do no I/O stay as they are. Only their drivers change.
- A feature lives in its own module. The router knows no feature.
- A feature names its channels and timers with its own small numbers.
- A time limit is a timer. A stop is a message.
- A task is stateless. It carries leases and gives them back in its one result.
- Data crosses threads only through mailboxes.
- The platform owns the reactor and the executors. The modules see ports only.
- The app's calls and messages stay as they are.
- No library comes in for the reactor.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Choice | Reason |
|---|---|---|
| Coroutines or state machines? | State machines, as `mvu::Feature`s with `apply` | The app and the engine use this model. `apply` is a pure function, so a test needs no thread. |
| How does a lease come back through `apply`? | `mvu::Feature` calls `apply` with the message as an rvalue, not as `const Msg&`. | A result can carry what was on lease, such as a `unique_ptr`, which cannot move out of a `const` reference. A feature of the app with `const Msg&` still fits, because a `const` reference binds to an rvalue. |
| Who gets the messages of the device loop? | `io::Router`, the `base::Handler` of the loop's `base::Looper` | The engine's looper calls its `Session` the same way. The router knows features only through their types. |
| Which reactor? | `poll` on POSIX and `WSAPoll` on Windows, with a wake pipe | The `PollReactor` uses them. A process has tens of sockets, not thousands. |
| How many loops? | One for the device features of a process | A count of threads that does not grow with the devices. |
| How does `apply` name a channel or a timer, and stay pure? | The feature picks a small number. The router adds the feature's id. | The router does not hand out ids, so `apply` needs nothing from it. |
| What does a feature give out? | `Out = std::variant<io::Effect, Event>`. `io::Effect` is the I/O. `Event` is the feature's news for the app. | The router does the effects of every feature the same way. It gives the news to the feature's outbox and does not know its type. |
| How does a message reach a feature? | `io::Router::post(handle, msg)`. The handle has the feature's type. The looper's queue holds an `io::Envelope`: the feature's id and the message as a closure. | The type is checked where the message is made. The queue needs one type only. |
| Does the decode use the engine's pool? | No. The loop has a CPU pool of its own: 2 threads on desktop, and the main thread on the web. | The user decided this. A large filter does not hold back a picture, and the size of the engine's pool stays for the engine alone. |
| Which priority does a decode have? | A new level, `TASK_PRIORITY_VIDEO`, above `TASK_PRIORITY_HIGH` | A picture has a time limit of about 16 ms. Rows that the user waits for can take longer. |
| Can one busy channel hold the others back? | No. A turn reads at most 64 KB from each channel that has bytes. | A video channel must not hold back the keys or the shell. |
| Can a busy queue hold the channels back? | No. On desktop, the loop looks at the channels after 64 messages in a row. On the web, a run of the loop gives the main thread back after 8 ms. | The reactor reports events only from `wait`, and a looper waits only when no message waits. |
| How does the web wake the loop? | `emscripten_proxy_async` to the main thread, and a JavaScript `setTimeout` for timers | The main thread must not wait. The browser runs it when an event comes. `emscripten_clear_timeout` does not release the hold that `emscripten_set_timeout` puts on the runtime. |
| What waits on the system and is not an event? | Disk writes, large copies, and OPFS. They are tasks of the file worker. | No port of the system reports them as events. |
| How does a feature run a program? | A process channel: `ports::Process` is an `Endpoint`. What the channel sends goes to the input of the process. Its output and its errors come in as `Received`. `Closed` comes when the process ends, with `exitCode`. The adb server starts this way. | Plugin helpers need to start programs too, so the loop can do it, and a start does not take a thread. |
| What does a close of a process channel do? | It ends the process: a request to end (SIGTERM), then a kill after 500 ms. The reactor reaps it. | The owner does not need it any more, and no process stays behind. A kill of `adb start-server` does not end the server that it started, and the device watch connects again. |
| Which step is too long? | Longer than 4 ms, in a debug build. This answers open question 2 of the intent. | A frame at 60 Hz is 16 ms. Four steps of that length still leave time for a frame. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

This diagram shows the threads, and the mailboxes between them.

```mermaid
flowchart LR
    subgraph UI["UI thread"]
        Runtime["MVU runtime and views"]
        Outboxes["outboxes of the services<br/>(drain)"]
        Pictures["PictureSlot<br/>(newest wins)"]
    end
    subgraph Loop["Loop thread (main thread on the web)"]
        Looper["base::Looper"]
        Router["io::Router"]
        Reactor["ports::Reactor"]
        Features["DeviceWatchUpdate, MirrorHubUpdate,<br/>ShellUpdate, IngestUpdate"]
    end
    subgraph Cpu["CPU pool"]
        Decode["DecodeTask"]
    end
    subgraph EnginePool["Engine's pool"]
        EngineTasks["engine tasks"]
    end
    subgraph Files["File worker"]
        FileTasks["WriteTask, CopyTask,<br/>StartServerTask, OPFS calls"]
    end
    subgraph Engine["Engine looper"]
        Session["Session"]
    end

    Runtime -- "start, stop, send (post)" --> Looper
    Looper -- "handle(envelope)" --> Router
    Router -- "apply" --> Features
    Reactor -- "channel events" --> Looper
    Router -- "effects" --> Reactor
    Router -- "Submit" --> Decode
    Router -- "Submit" --> FileTasks
    Decode -- "one result (post)" --> Looper
    FileTasks -- "one result (post)" --> Looper
    Router -- "news" --> Outboxes
    Decode -- "picture" --> Pictures
    Outboxes -- "waker" --> Runtime
    Runtime -- "requests" --> Session
    Session -- "Submit" --> EngineTasks
    EngineTasks -- "one result (post)" --> Session
    Session -- "EventOutbox" --> Runtime
```

This table lists the parts. Each feature `XUpdate` has its `XState` and `XMsg`, as the features of the app have.

| Part | Module | Does |
|---|---|---|
| `base::Looper<Message>` | `modules/base` | A queue of messages and a heap of timers, on one thread. It sleeps through a `base::Waiter`, and gives each message to one `base::Handler`. It moves here from the engine. |
| `base::CondVarWaiter` | `modules/base` | Sleeps on a condition variable. The engine's looper uses it. |
| `ports::Reactor` | `modules/ports` | A `base::Waiter` that also opens channels, sends bytes, and reports the events of channels. |
| `platform::PollReactor` | `modules/platform` | The reactor of desktop: `poll` or `WSAPoll` on the sockets and on a wake pipe. It also runs process channels, through `PollProcesses` (one file for each system). |
| `platform::BrowserReactor` | `modules/platform`, `src/web/` | The reactor of the web: channels through `window.ivAdbHost`, callbacks on the main thread. |
| `io::Router` | `modules/io` | The `base::Handler` of the device loop's looper, and the sink of its reactor. It gives each envelope to its feature's host, which calls `apply`, and does the effects. |
| `io::DeviceLoop` | `modules/io` | The device loop: a reactor, a looper and a router. The app adds the features to `router()`, then calls `start()`. |
| `io::ThreadLoop` | `modules/io` | The `io::DeviceLoop` of desktop, on a thread of its own. It takes any reactor. |
| `platform::BrowserLoop` | `modules/platform`, `src/web/` | The `io::DeviceLoop` of the web, on the main thread. The `BrowserReactor` runs it. |
| `platform::ProgramLoop` | `modules/platform` | The device loop of a program and its file worker, made the same way on desktop and on the web. `start()` gives a guard that stops the loop before the features that were made before it end. |
| `io::FeatureHost<F>` | `modules/io` | Holds the state of one feature `F`, as `mvu::Runtime` holds the state of the app. It turns the feature's outputs into effects and news. |
| `adb::StreamUpdate` | `modules/adb` | A part of a feature's state, not a feature of its own: one stream to the adb server, from the handshake to its end. |
| `device::DeviceWatchUpdate` | `modules/device` | Follows `host:track-devices`, and starts the adb server with a process channel (`adb start-server`, at most 15 s) when it cannot reach it. `AdbDeviceService` adds it to the router, and tells its listeners of its news on the loop's thread. |
| `scrcpy::MirrorHubUpdate` | `modules/scrcpy/mirror` | All mirrors of the process, their queue of server starts, the lists of displays, and the shell commands, streams and copies of plugins. Its steps are in `HubRunSteps`, `HubShellSteps`, `HubCopySteps` and `HubStreamSteps`. Each piece of work takes a block of channel and timer numbers, and gives it back at its end. |
| `scrcpy::MirrorHub` | `modules/scrcpy/mirror` | Adds `MirrorHubUpdate` to the router, once for the program, and gives its news to the mirror services. |
| `scrcpy::MirrorService` | `modules/scrcpy/mirror` | One mirror: the app's port `Mirror`. It posts the calls to the hub, and takes the hub's news for its events, its streams and its copies. |
| `terminal::ShellUpdate` | `modules/terminal/session` | One shell, and the restarts of the adb daemon. `ShellService` adds it to the router. The output goes to the `Feed` on the loop's thread. The feed tells the shell when it is full and when it has room again, under the feed's lock, so the two come in order. |
| `logcat::IngestUpdate` | `modules/logcat/capture` | The log streams of a program, each into its capture file. `CaptureService` adds it to the router, posts `StartIngest` and `CancelIngest`, and takes its news on the loop's thread. Its tasks are in `IngestTasks`. |
| `platform::ThreadPool` | `modules/platform` | The CPU pool, and the engine's pool. It runs tasks by priority. |
| `platform::InlineExecutor` | `modules/platform` | Runs a task at once, on the thread that posts it. The CPU role of the web's loop. |
| `platform::FileWorker` | `modules/platform` | An `Executor` with one thread. On the web it is the thread that makes the OPFS calls. |
| `ports::VideoSink` | `modules/ports` | The decoder of one mirror. It takes the packets in order, and shows the pictures itself. `OpenH264Sink` on desktop puts them in `PictureSlot`. `BrowserVideo` on the web gives them to the browser's `VideoDecoder`, which draws on a canvas. |
| `platform::PictureSlot` | `modules/platform` | The newest picture of a mirror on desktop. The decoder puts it, and the UI takes it. A picture that the UI did not take is dropped for a newer one. |

### 2.2 Threads on each target

This subsection lists the threads that stay.

| Target | Threads |
|---|---|
| Desktop | The UI thread, the loop, the file worker, the loop's CPU pool (2, for the decoders), the engine's looper, the engine's pool (2 to 6), and the system's own threads. |
| Web, integrated page | The main thread (UI and loop), the file worker, the engine's looper, the engine's pool (6), and spare Workers for plugin helpers. `PTHREAD_POOL_SIZE` is 12 on each web page. The log uses 10 of them while the OPFS stores have their own threads, and 8 after they share the file worker. |
| Web, with WebCodecs | No thread decodes. The CPU role of the loop is an `InlineExecutor`: `DecodeTask` runs on the main thread, and `BrowserVideo` gives the packets to the browser at once. |

### 2.3 A mirror starts

This diagram shows the start of a mirror. Each arrow into `MirrorHubUpdate` is one call of `apply`.

```mermaid
sequenceDiagram
    participant A as App (UI thread)
    participant S as MirrorService
    participant L as Looper and io::Router
    participant H as MirrorHubUpdate
    participant R as Reactor

    A->>S: start(request)
    S->>L: post(hub, Start)
    L->>H: apply(Start)
    H-->>L: Open(push), news PhaseChanged(PUSHING)
    R-->>L: Opened(push)
    L->>H: apply(Opened)
    H-->>L: Send(handshake: host:transport, sync:)
    Note over H,R: Handshake and SyncPush parse the replies.<br/>The server file goes in pieces of 64 KB.
    R-->>L: Received(push, OKAY)
    L->>H: apply(Received)
    H-->>L: Close(push), Open(server), news PhaseChanged(STARTING)
    Note over H: The server's log stays open on its channel.
    H-->>L: Open(video)
    R-->>L: Closed(video, nothing listens)
    L->>H: apply(Closed)
    H-->>L: StartTimer(retry, 100 ms)
    R-->>L: TimerFired(retry)
    L->>H: apply(TimerFired)
    H-->>L: Open(video)
    R-->>L: Opened(video)
    L->>H: apply(Opened)
    H-->>L: Open(control)
    R-->>L: Received(video, intro and size)
    L->>H: apply(Received)
    H-->>L: news Started(device name, size)
    L-->>A: outbox, then the waker
```

- The mirror hub starts one server at a time. A second start waits in `starts`, a queue in `MirrorHubState`. It leaves the queue when the first one has its video channel. This takes the place of the global lock `serverStarts()`.
- The time limit to connect, `MirrorTimes::connectLimit`, is a timer. When it fires first, the start ends with the error of the last try. The control channel has a limit of its own, from the open video channel.
- `Started` comes when the control channel is open too. Until then the video channel is paused, and the bytes that came with its `OKAY` wait in the state.
- A server whose shell ends before the channels connect ends the start at once, with the error that the server wrote.

### 2.4 A video packet

This diagram shows one packet, from the socket to the screen.

```mermaid
sequenceDiagram
    participant R as Reactor
    participant L as Looper and io::Router
    participant H as MirrorHubUpdate
    participant P as CPU pool
    participant U as UI thread

    R-->>L: Received(video, bytes)
    L->>H: apply(Received)
    Note over H: PacketReader and ConfigJoiner make packets.<br/>The packets go in the queue of the mirror.
    H-->>L: Submit(CPU, DecodeTask{decoder, packets})
    Note over H: The decoder is on lease.<br/>New packets wait in the queue.
    L->>P: post(task), TASK_PRIORITY_VIDEO
    P->>P: decoder.push(each packet)
    P->>U: PictureSlot.put, then the waker
    P-->>L: post(hub, HubDecoded{run, error})
    L->>H: apply(HubDecoded)
    Note over H: Packets waited, so the next lease goes at once.
    U->>U: take from PictureSlot, upload to a texture
```

- The decoder of a mirror is on lease to one task at a time, so it gets the packets in order. A run that ends while the decoder is out resets it when it comes back, before the packets of the next run.
- A failure of the decoder comes back in `HubDecoded`. It ends the run whose packets it had.
- When more than 30 packets wait, the hub drops the packets before the last key frame. With no key frame, it drops them all, skips the packets up to the next key frame, and asks the device for a new video with the reset-video message of scrcpy. Its type is 17, with no data, in the server of version 4.1. `ControlCodec::resetVideo` encodes it.
- On the web, `DecodeTask` runs at once on the main thread. `BrowserVideo` gives the packet to the browser and returns, so the queue never grows there.

### 2.5 A key press

This diagram shows a key, from the UI to the device.

```mermaid
sequenceDiagram
    participant A as App (UI thread)
    participant L as Looper and io::Router
    participant H as MirrorHubUpdate
    participant R as Reactor

    A->>L: post(hub, Control{key})
    L->>H: apply(Control)
    H-->>L: Send(control, ControlCodec::encode(key))
    L->>R: send
    R-->>L: Sent(control)
```

The reactor keeps the bytes that the socket did not take, and writes them when the socket can take more. A feature never waits for a write.

### 2.6 A log stream

This diagram shows the log of a device, into its capture file.

```mermaid
sequenceDiagram
    participant L as Looper and io::Router
    participant I as IngestUpdate
    participant F as File worker
    participant A as App (UI thread)

    L->>I: apply(StartIngest)
    I-->>L: Submit(FILE, IngestMakeTask)
    F-->>L: post(ingest, IngestFileMade{file})
    I-->>L: Open(AdbServer), StartTimer(reply, 10 s)
    Note over I: host:transport:serial, then<br/>exec:logcat -v threadtime -T 1
    L->>I: apply(Received(bytes))
    Note over I: LineAssembler keeps whole lines.
    I-->>L: Submit(FILE, IngestWriteTask{file, lines}), StartTimer(write, 100 ms)
    F-->>L: post(ingest, IngestWritten{file, count})
    L->>I: apply(IngestWritten)
    I-->>L: news IngestGrew(size)
    L-->>A: outbox, then the waker
```

- The first lines are written at once. Each write starts the write timer. The next write goes when the timer fires, or at once when 1 MB waits. While the file is on lease, new lines wait in the state.
- When 8 MB waits, the feature gives `PauseRead`. When a write ends and less waits, it gives `ResumeRead`.
- The ingest does not start the adb server. `DeviceWatchUpdate` starts it. If the server does not answer in 10 s, the stream fails.
- A stream that joins another capture holds its lines until its first line. Then `IngestLookTask` looks for that line in the other capture, every 50 ms, for 2 s at most. `IngestCopyTask` copies the other capture up to that line, or all its whole lines.

### 2.7 A stop

- `Stop` is a message. The feature goes to `Stopping`, and gives `Close` for each of its channels and `CancelTimer` for each of its timers.
- A lease that is out comes back later as a result. In `Stopping`, the feature destroys what comes back.
- When no channel is open and no lease is out, the feature gives its last news, such as `Stopped` or `Ended`.
- If the loop ends first, a task that cannot post its result destroys its leases on its own thread. Each resource has one owner, so it is freed once.

### 2.8 The engine follows the caches of another tab

- Each run has its `JournalWatcher`, as now. It runs on the session's thread and has no thread of its own.
- While it follows a cache, the watcher has a timer of the looper, with the period `EngineSettings::followPeriod`. The timer's key holds the run's number, so a watcher cancels only its own timer.
- When the timer fires, the session gives `JournalPeriod` to its run. The watcher posts a `JournalTask` to the engine's pool, at `TASK_PRIORITY_LOW`, with the caches on lease.
- The task reads the journals, tries the writers' locks, and posts one result, `JournalLooked`: the caches to follow on, and for each cache `JournalGrew`, `WriterGone`, or nothing.
- The session drops a result of a run that was replaced. Otherwise the watcher takes the caches back and starts the timer again, and the run handles what the task found.

### 2.9 The web

- The loop has no thread of its own. `BrowserLoop` gives the reactor a pump. The pump calls `looper.loopOnce(router)` until no message waits, or for 8 ms at most. Then it asks the reactor to run it again when the next timer is due, or soon if messages still wait. `loopOnce` never sleeps.
- A post from another thread, such as the result of a task, wakes the reactor. The wake goes to the main thread with `emscripten_proxy_async`. A wake on the main thread goes with `emscripten_set_timeout` and a delay of 0, because the pump can be running.
- A wake that comes after the reactor is gone does nothing. Each wake holds a shared target, which the reactor's destructor clears.
- `BrowserReactor.js` gets calls that do not wait: `open`, `send`, `pause` and `close`. It calls the reactor back with `opened`, `received`, `sent` and `closed`. No call of it proxies to another thread or sleeps.
- `OpfsCacheStore` and `OpfsTempFileStore` share the thread of the file worker. The engine's tasks still call them and sleep, as now, because they run on the engine's pool, not on the main thread.

## 3. Low-level design

This section shows the classes.

```mermaid
classDiagram
    class Waiter {
        <<interface>>
        +wait(deadline)
        +wake()
    }
    class CondVarWaiter
    class Looper~Message~ {
        +post(Message)
        +startTimer(TimerKey, duration)
        +cancelTimer(TimerKey)
        +loop(Handler)
        +loopOnce(Handler) bool
        +quit()
    }
    class Reactor {
        <<interface>>
        +setSink(IoSink)
        +open(ChannelKey, Endpoint)
        +send(ChannelKey, bytes)
        +pauseRead(ChannelKey)
        +resumeRead(ChannelKey)
        +close(ChannelKey)
    }
    class PollReactor
    class BrowserReactor
    class Handler~Message~ {
        <<interface>>
        +handle(Message)
    }
    class Router {
        +add~F~(State, Outbox) FeatureHandle~F~
        +post~F~(FeatureHandle~F~, Msg)
        +handle(Envelope)
    }
    class FeatureHost~F~ {
        -State state
        -Outbox outbox
        +deliver(Msg)
    }
    class Session
    class Reply {
        +post(Msg)
    }
    class Executor {
        <<interface>>
        +post(Task)
    }
    class Task {
        <<interface>>
        +priority()
        +run()
    }
    class ThreadPool
    class FileWorker
    class VideoSink {
        <<interface>>
        +push(VideoPacket)
        +reset()
    }
    class OpenH264Sink
    class BrowserVideo
    class MirrorHubUpdate
    class ShellUpdate
    class DeviceWatchUpdate
    class IngestUpdate
    class DecodeTask
    class PictureSlot {
        +put(Picture)
        +take(Picture) bool
    }
    class MirrorHub
    class MirrorService

    Waiter <|.. CondVarWaiter
    Waiter <|-- Reactor
    Reactor <|.. PollReactor
    Reactor <|.. BrowserReactor
    Looper~Message~ --> Waiter
    Looper~Message~ --> Handler~Message~ : calls
    Handler~Message~ <|.. Router
    Handler~Message~ <|.. Session
    Router --> Looper~Message~ : post
    Router --> Reactor
    Router *-- FeatureHost~F~
    FeatureHost~F~ ..> MirrorHubUpdate : F
    FeatureHost~F~ ..> ShellUpdate : F
    FeatureHost~F~ ..> DeviceWatchUpdate : F
    FeatureHost~F~ ..> IngestUpdate : F
    Executor <|.. ThreadPool
    Executor <|.. FileWorker
    Task <|.. DecodeTask
    DecodeTask --> VideoSink : lease
    DecodeTask --> Reply
    VideoSink <|.. OpenH264Sink
    VideoSink <|.. BrowserVideo
    OpenH264Sink --> PictureSlot : put
    Router --> Executor : Submit
    MirrorHub --> Router : add, post
    MirrorService --> MirrorHub : join, post
```

- A feature `F` is an `mvu::Feature`: the types `State`, `Msg` and `Out`, and the function `apply`. A feature of the device loop also has `Event`, and its `Out` is `std::variant<io::Effect, Event>`. The concept `io::DeviceFeature` checks this.
- `F::Msg` is a `std::variant`. It holds `io::IoEvent`, the requests of the app, and the results of the feature's tasks.
- `apply` gives `mvu::Step<State, Out>`. `FeatureHost<F>` does each `io::Effect`, and puts each `Event` in the feature's `io::Outbox`, which the service's `drain()` empties.
- The state holds `self`, an `io::Reply` that the router gives when it adds the feature. `apply` copies it into the tasks that it makes. In a test, a fake `Reply` keeps what tasks post.
- `adb::StreamState` is a value in the state of a feature, and `adb::StreamUpdate::apply` changes it, as a child feature of the app does. It holds a `Handshake`, and says when the stream is open. `MirrorHubState`, `ShellState`, `DeviceWatchState` and `IngestState` each hold some.
- The design has no blocking device ports: no `adb::Stream`, no `adb::Transport`, no `LiveSource`, `DeviceChannel`, `ShellChannel`, `ProcessChannel`, `DeviceLink` or `ShellLink`, and no `DeviceService::openLogcat`. `ports::Reactor` replaces them. `VideoSink` is a port: the decode task leases it. The app's ports are `Mirror`, `Shell` and `DeviceService` (`watch`, `unwatch` and `retry`).
- `MirrorStream` and `MirrorPush` are mailboxes between the loop and the UI, and no call of them waits. A stream that has 1 MB of output tells the hub through its `fill` hook, under its lock, and the hub pauses the channel. When the app reads it below 1 MB, the hook tells the hub to read again. The bytes to send go one write at a time: the service takes the next bytes when the hub reports that the write before is done.
- The engine's `Session` stays a `base::Handler` that does its own work, not an `mvu::Feature`. A `Handler` is the name for code that acts. An `mvu::Feature` is the name for code that only gives outputs.

## 4. Pseudocode

This section sketches the main interfaces.

### 4.1 The reactor

```cpp
namespace iv::ports {

// A channel of one owner: the owner's id and a number. The router gives each
// channel that a feature opens a serial number of its own, so that an event
// of a channel closed since is dropped.
struct ChannelKey { uint32_t owner; uint32_t local; };

// Where a channel goes: the adb server, or a new process of a program. A
// process gets what the channel sends as its input. Its output and errors
// come in as one flow. A close by the owner ends it. Not on the web.
struct AdbServer {};
struct Process { std::filesystem::path program; std::vector<std::string> words; };
using Endpoint = std::variant<AdbServer, Process>;

struct Opened { ChannelKey channel; };
struct Received { ChannelKey channel; std::vector<std::byte> bytes; };
struct Sent { ChannelKey channel; };
struct Closed {
  ChannelKey channel;
  std::optional<base::Error> error;
  std::optional<int32_t> exitCode;  // of a process that ended by itself
};
using IoEvent = std::variant<Opened, Received, Sent, Closed>;

class IoSink {
 public:
  virtual void deliver(IoEvent i_event) = 0;  // on the loop's thread
};

// Channels that do not block. All calls are made on the loop's thread. Events
// come to the sink only from wait, never from inside another call.
class Reactor : public base::Waiter {
 public:
  virtual void setSink(IoSink& i_sink) = 0;
  virtual void open(ChannelKey i_channel, const Endpoint& i_to) = 0;
  // Keeps what the socket does not take yet. Sent comes when all is written.
  virtual void send(ChannelKey i_channel, std::vector<std::byte> i_bytes) = 0;
  virtual void pauseRead(ChannelKey i_channel) = 0;
  virtual void resumeRead(ChannelKey i_channel) = 0;
  // Closed does not come after close.
  virtual void close(ChannelKey i_channel) = 0;
};

}  // namespace iv::ports
```

### 4.2 The looper

```cpp
namespace iv::base {

using Clock = std::chrono::steady_clock;

// A timer of one owner, such as a feature: the owner's id and its own number.
struct TimerKey { uint32_t owner; uint32_t local; };

class Waiter {
 public:
  // Returns at the deadline, on wake(), or when the waiter has events. A
  // reactor delivers its events before it returns.
  virtual void wait(std::optional<Clock::time_point> i_deadline) = 0;
  virtual void wake() = 0;  // any thread
};

template <class Message>
class Looper {
 public:
  Looper();                           // sleeps on a CondVarWaiter of its own
  explicit Looper(Waiter& i_waiter);  // the waiter must outlive the looper
  void post(Message i_message);  // any thread; wakes the waiter
  // On the looper's thread. A timer with the same key takes the place of the
  // one there was. A timer fires as the message that it was started with.
  void startTimer(TimerKey i_key, Clock::duration i_after, Message i_message);
  void cancelTimer(TimerKey i_key);
  void loop(Handler<Message>& i_handler);      // until quit
  bool loopOnce(Handler<Message>& i_handler);  // never sleeps; for the web
  std::optional<Clock::time_point> nextDue();  // for a loop that sleeps outside
  void quit();
};

}  // namespace iv::base
```

### 4.3 The router and its features

```cpp
namespace iv::io {

// A feature names its channels and timers with numbers of its own choice.
struct Open { uint32_t channel; ports::Endpoint to; };
struct Send { uint32_t channel; std::vector<std::byte> bytes; };
struct Close { uint32_t channel; };
struct PauseRead { uint32_t channel; };
struct ResumeRead { uint32_t channel; };
struct StartTimer { uint32_t timer; base::Clock::duration after; };
struct CancelTimer { uint32_t timer; };
enum ExecutorRole : uint8_t { EXECUTOR_ROLE_CPU = 0, EXECUTOR_ROLE_FILE, ... };
struct Submit { ExecutorRole on; std::unique_ptr<ports::Task> task; };
using Effect = std::variant<Open, Send, Close, PauseRead, ResumeRead,
                            StartTimer, CancelTimer, Submit>;

struct TimerFired { uint32_t timer; };

// Where a feature's news waits for the app: the drain() of its service. A put
// wakes the UI.
template <class Event>
class Outbox {
 public:
  void put(Event i_event);           // on the loop's thread
  std::vector<Event> drain();        // on the UI thread
};

// What a feature's state keeps to get results back. Tasks copy it. After the
// router is gone, a result is dropped, and its leases are freed on the task's
// thread. A test gives a Reply a target of its own.
template <class Msg>
class Reply {
 public:
  explicit Reply(std::shared_ptr<ReplyTarget<Msg>> i_target);
  void post(Msg i_msg) const;  // any thread
};

// An mvu::Feature of the device loop: its Out is an effect or news, and it
// takes the events of channels and timers.
template <class F>
concept DeviceFeature =
    mvu::Feature<F> &&
    std::same_as<typename F::Out, std::variant<Effect, typename F::Event>> &&
    std::constructible_from<typename F::Msg, ports::IoEvent> &&
    std::constructible_from<typename F::Msg, TimerFired>;

// What the looper's queue holds: which feature, and what for it: a message,
// the event of a channel, or a timer.
struct Envelope {
  uint32_t feature;
  std::unique_ptr<Delivery> delivery;  // Delivery::deliverTo(FeatureHostBase&)
};

struct Executors { ports::Executor& cpu; ports::Executor& file; };

// The handler of the device loop. Desktop: ThreadLoop runs looper.loopOnce(
// router) on its thread, and looks at the channels after 64 messages in a row.
// Web: BrowserLoop runs looper.loopOnce(router) on the main thread, until it
// is false or 8 ms pass.
class Router final : public base::Handler<Envelope>, public ports::IoSink {
 public:
  Router(base::Looper<Envelope>& o_looper, ports::Reactor& o_reactor,
         Executors i_executors);
  // i_make makes the state from the feature's own Reply. Before the loop
  // runs, or on the loop's thread.
  template <DeviceFeature F, class MakeState>
  FeatureHandle<F> add(Outbox<typename F::Event>& o_outbox, MakeState&& i_make);
  template <DeviceFeature F>
  void post(FeatureHandle<F> i_to, typename F::Msg i_msg);  // any thread
  // Gives the envelope to its feature's host: apply, then the effects.
  void handle(Envelope i_envelope) noexcept override;
  // From the reactor: posts the event to the looper, to its feature.
  void deliver(ports::IoEvent i_event) override;
};

}  // namespace iv::io
```

### 4.4 A part of the mirror hub's apply

```cpp
// While a mirror runs: the data of its video channel (HubRunSteps.cpp).
void onVideo(MirrorHubState& o_state, uint32_t i_mirror,
             std::span<const std::byte> i_bytes, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  auto units = run.reader.feed(i_bytes);  // after the intro
  for (Unit& unit : *units) {
    // A session packet: Started or VideoSized. A packet: joined to its
    // config, and skipped while the run waits for a key frame.
    run.waiting.push_back(packetOf(run, std::move(unit)));
  }
  trimWaiting(o_state, run, o_out);  // past 30: drop to a key frame
  leaseDecoder(o_state, i_mirror, o_out);
}

// Gives the decoder and the waiting packets to one task, if the decoder is
// home.
void leaseDecoder(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (mirror.decoder == nullptr || mirror.decoderOut || !mirror.run ||
      mirror.run->waiting.empty()) {
    return;
  }
  mirror.decoderOut = true;
  o_out.emplace_back(io::Submit{
      io::EXECUTOR_ROLE_CPU,
      std::make_unique<DecodeTask>(o_state.self, i_mirror, mirror.run->base,
                                   *mirror.decoder,
                                   std::exchange(mirror.run->waiting, {}),
                                   false)});
}
```

### 4.5 A decode task

```cpp
class DecodeTask final : public ports::Task {
 public:
  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_VIDEO;
  }
  void run() noexcept override {
    if (m_reset) {
      m_decoder.reset();  // the run before ended
    }
    HubDecoded decoded{m_mirror, m_run, std::nullopt};
    for (ports::VideoPacket& packet : m_packets) {
      if (auto pushed = m_decoder.push(std::move(packet)); !pushed) {
        decoded.error = std::move(pushed.error());
        break;
      }
    }
    // The one result. It gives the decoder back.
    m_reply.post(std::move(decoded));
  }

 private:
  io::Reply<MirrorHubMsg> m_reply;  // carried back, never called otherwise
  uint32_t m_mirror;
  uint32_t m_run;                   // the number of the run of the packets
  ports::VideoSink& m_decoder;      // on lease
  std::deque<ports::VideoPacket> m_packets;
  bool m_reset;
};
```

The decoder belongs to the app, which makes it before the loop starts and ends it after the loop stops. `ProgramLoop::shutdown` stops the loop and then the CPU pool, so no task holds the decoder after it.

### 4.6 The engine's timer

```cpp
void JournalWatcher::period() {  // the timer fired
  m_armed = false;
  if (m_leased || m_watched.empty()) {
    return;
  }
  m_leased = true;
  m_executor.post(std::make_unique<JournalTask>(
      m_looper, m_run, std::exchange(m_watched, {})));  // on lease
}

std::vector<JournalNews> JournalWatcher::looked(JournalLooked i_looked) {
  m_leased = false;
  m_watched = std::move(i_looked.watched);  // back from lease
  arm();  // m_looper->startTimer(key(), m_period, JournalPeriod{m_run})
  return std::move(i_looked.news);
}
```

## 5. Tests

This section lists how the design is tested.

- **Features.** A test makes a state, gives a list of messages, and checks the state and the outputs. It needs no thread, no socket and no device. Examples:
  - a mirror start where the video socket refuses twice, then connects;
  - a stop while the decoder is on lease, then the `HubDecoded` result;
  - more than 30 waiting packets, which drop to a key frame and send the reset-video message;
  - a log stream that flushes by time, and one that flushes at 1 MB;
  - a shell whose daemon restarts as root, and whose device comes back.
- **Tasks.** A test runs a task on its own thread and checks the one result that its fake `Reply` keeps.
- **The router.** `FakeReactor` gives channel events. A test checks that each envelope reaches its feature, that timers fire in order, that a turn reads at most 64 KB from a channel, and that a debug build reports a step longer than 4 ms.
- **The reactors.** `PollReactor` connects to a local socket server in the test. Its process tests run `/bin/sh`: output and exit codes, input, a signal, a program that is not there, a child that keeps the output, a close that ends the process, a kill after the grace, and the end of the reactor. `BrowserReactor` runs in the web tests with a fake `ivAdbHost`.
- **Threads.** Only `Looper`, `PollReactor`, `ThreadPool`, `FileWorker`, `PictureSlot` and the mailboxes `MirrorStream` and `MirrorPush` hold locks. TSan runs on their tests and on the apps.
- **The web page.** The project owner checks it in a browser.

## 6. Risks

This section lists what can go wrong, and the answer of the design.

| Risk | Effect | Answer |
|---|---|---|
| A step takes long. | Every device waits. On the web, the UI stutters. | A debug build reports a step longer than 4 ms. Heavy work goes to tasks. The parsers are linear in their bytes. |
| A video channel sends much. | The keys and the shell wait behind it. | A turn reads at most 64 KB from each channel. |
| A log stream sends 100,000 lines each second. | The loop has much to do. | `LineAssembler` only cuts lines. The file worker writes. The rate is to be measured against the target in the engine-loading intent. |
| OpenH264 runs on a different thread for each lease. | A decoder that keeps state in a thread fails. | The app does not ask OpenH264 for threads of its own, so its decoder keeps its state in itself. The lease orders one task before the next. |
| The features replace much working code. | Old bugs come back, or new ones come in. | The tests of each feature repeat the cases of the code that it replaces. The parsers do not change. |
| On Windows, a pipe does not work with `WSAPoll`. | The reactor cannot wait on the output of a process. | The pipes do not wait (`PIPE_NOWAIT`). While a process runs, the reactor wakes every 50 ms and reads and writes them. The output of a process comes up to 50 ms late. |
| A process that a process started keeps its output open, as the server of `adb start-server` can. | The end of the output does not come, so it is not the end of the process. | The reactor finds the end with `waitpid` (or `WaitForSingleObject`) every 50 ms while a process runs. It then reads what is left, and gives `Closed`. |
| The engine's tasks read files and wait. | A CPU thread waits for the disk. | As now. The engine's reading is not in this feature. |
