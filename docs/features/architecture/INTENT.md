# Architecture: intent

This file states what the structure of the code must give. It also states why. The owner of the project gives the reasons in their own words. See [asset/USER-INTENT.md](asset/USER-INTENT.md).

## 1. Why

This section explains the problems that the structure must solve.

The first engine read logs at up to 1.1 GB/s on Windows. That speed is the limit of the disk. Two problems remained:

| Problem | Detail |
|---|---|
| Large logs | At 20 GB, each filter change reads 20 GB again. Windows machines have about 256 GB of disk. Development servers have 1.5 TB or more. |
| Code | Modules show many headers. The headers do not show which ones are public and which are internal. The filters, the quick filter and search were coordinated by hand. This caused errors. The app could not change its engine. An app could hold only one engine. The cause was static state and lifecycle. |

## 2. Goals

This section lists the goals of the structure.

1. A new filter on a 20 GB log reads much less than 20 GB from the disk. A compressed cache of each file does this. See [engine-cache](../engine-cache/INTENT.md).
2. The engine can run on a server. The app then shows its results over a network. The engine can also run in the same process as the app. See [remote-engine](../remote-engine/INTENT.md).
3. Filters and search use one model. The model uses numbered layers. See [engine-filters](../engine-filters/INTENT.md).
4. Each module has a small public interface.
5. The viewer keeps and shows lines that are not logcat. See [engine-loading](../engine-loading/INTENT.md).
6. The engine stores timestamps without loss. It does not guess the year.
7. One app logic serves every front end. The front ends are the desktop window, the browser and VSCode.

## 3. Rules

This section lists the rules for the structure.

### 3.1 The app and the engine

This subsection states how the app and the engine relate.

- The app knows only the engine interface. It never includes the engine.
- The interface assumes that the engine is always remote:
  - Every call is asynchronous.
  - Rows travel in batches.
  - The engine returns nothing that points into its memory. For example, it returns no pointers, spans or `string_view`s.
- The same interface serves an engine in the same process. It also serves an engine at the other end of a connection. The app does not change between the two.
- An app can hold any number of engines. An engine has no static state.

### 3.2 What each part does

This subsection says what each part does.

- The engine indexes, caches and queries logs. It does not manage devices. It does not decide where files are.
- The platform opens and makes files. The engine receives a reference to a file. It gives the reference back to the platform. It does not read the path.
- The app decides what the user sees. A front end only draws and takes input.
- Only the wire crosses between processes.
- The build checks the layers. A forbidden include does not compile.

### 3.3 Targets

This subsection lists the targets.

The tool runs in these targets:

- a desktop app,
- a browser,
- VSCode,
- an engine program that a host or an SDK starts.

The [index](../../index.md) lists the targets and their state.

## 4. Open questions

This section lists the questions that are still open.

1. How fast are the cache-format conversion and the text rebuild on Windows? They are measured on macOS only. To find out, run `iv_cache_proto` on a Windows machine.
2. What will layers 4 and 5 hold? The engine has three layers now.
