# User Intent for the logcat viewer tool

## The latest version

- The latest logcat version work by:
  - Splitting a file into chunk, save information about each chunk on RAM
  - When user request, each chunk is loaded from disk and display to RAM
  - Each line have a visible bit, so searching skip many of them
  - Use multithread model with well-coordinated threads

1. What worked:
  - Deliver an extremely fast logcat viewer tool, upto 1.1 GB/s (measured) on Windows machine.
  - The speed limit is currently ceiling by the disk read speed.
  - Well-thought and clean architecture

2. The limitations:
  - Realities:
    - At 20GB of logs and 1 GB/s disk read, the engine struggles a lot.
  - Codebase:
    - While the code does split into modules, each modules expose a **large** number of API to call
    - Handling search / filter take an PHD level of coordination between features, making it bug prone
    - The app and engine cannot easily swap
    - Each app must have 1 engine instance and only 1 (due to some static functions and lifecycle)

## What I suggest to improve

1. Logcat is structured, and is compressible, so compress the log before saving on disk can boost the read speed by order of magnitude
    - Measured with zstd3: Each 1MB can be compressed at ration 1:19 or 1:20 by employing:
      - Convert time in each block to int and delta
      - Pid / Tid / Tag are repeatable and sparse data, ideal for dictionary encoding
      - Level take 3 bits to encode
      - After convert logcat into compact format, it can save ~30% of memory
      - zstd3 on messages, push the total logcat storage down to 1:20
      - The compress take less than 100ms per each 1MB of logs (1 core, scale approximately linearly)
      - Decomress also take less than 100ms

2. Engine improvements:
    - On each windows computer, we have a limited number of space (256GB)
    - But development server have much more space, often surpass 1.5TB
    - Therefore, it is advised that the engine shall run, scan logs on server, while app being a proxy and display data on client
    - But app still need to support having an engine at local computer, for local development and compatibility issue
    - Therefore, I suggest the app shall be split into 3 parts:
      - app/ : Where the UI, application is
      - bridge/ : The code provide interface for application to speak with engine. This is ideal for case when later we need to split the engine, then just purely re-write a new interface as RPC call
      - engine/: Handle the log as usual

3. Filter / search improvements:
    - The engine currently have 2 types of filters: Normal filter, quick filter. And search
    - Filter evaluation is somewhat plumbing. Each line must be checked against normal filter, quick filter, then search filter
    - I suggest split filter, search into 1 uniform interface:
      - Split the filters into layers, with numbering: Layer 1(normal filter), layer 2 (quick filter), layer 3 (search), layer 4 / 5 (planning for later extension). But core idea is to add a layer numbering
      - Keep the 3 filter types: COLOR, NEGATIVE, POSITIVE. But need to evaluate on effectiveness of COLOR filter (rare, engine can evaluate, but adding extra work for no real gain as COLOR do not change visibility of a line)
      - Per-panel, each line must pass the filters per-level:
        - The lower level (if present) must be passed.
            - If the panel have layer 1 and 3 (search over a no-quick filter), then engine need to search lines that pass the 1st filter.
            - If the panel have layer 1, 2, 3, then a log line must pass layer 1 -> layer 2 -> layer 3 can be appear. This would further reduce the number of check requires.

4. Reduce the API surface
    - Each module have a mountain of APIs, that there is no way to tell which API is for external modules to import and use, and which API is internal only
    - I suggest the include/iv/<module>/<headers.h> is **only for external app to include**
    - Other headers (internal impl) can be in src/<impl-header.h>.
    - This reduce the confusion and dependency chains between modules
    - And between public header and impl header, we should think about using private implementation method, to hide the impl detail.

5. A notice in search
    - If we decide to follow (1), keeping search over a whole line is quite difficule, I think, as after compressing we pretty much strip away the spacing info
    - But as a user, when I type search, or even copy, I don't expect to know a line within the log file, so it is ok to reconstruct a line while missing some detail
    - The purpose of search / copy is to extract the neccessary line, not a perfect match of the same line in log file.
    - But it shall be possible to get that line

6. For lines that are not logcat
    - The current design is to strip away any line that is not logcat format
    - This is problematic, as some lines are essential, such as ------- begining of crash
    - User do want to see these lines
    - I think it's fine to keep line that is not match with anything in the message field, while other lines got grey out

7. For logcat lines:
    - Timestamp: The current design accepting line with or without year in timestamp. Without year, it is virtually impossible to guess the years correctly. But let's assume that within a logcat file, a timestamp format is consistent. And within a group of log files, that is more difficult to guarantee. I have thought of 2 solutions in the case there're multiple formats within a group of log files:
      - Just use the format WITHOUT year, as rarely a log is stored in multiple years. But this is problematic with case that log lines can jump around due to clock synchronization event.
      - Just keep a year-resolution algorithm: Take the last valid year for that date:
        - If the current date is 1/1 (new year), but log line is 11/21, then we can infer that log line is from prev year.
        - But due to log being in Korea and the developers are in Vietnam, let's assume a 2 day-difference as no winding back to previous year (an exemption)
          - For example: If today is 5/12 in Vietnam time, and log is in 6/12, let's keep the 6/12 and 5/12 as same year. If today is 1/1 (2026) in Vietnam time, and the log is at
      - This rule does not need to be perfect, but a rough estimation, such that we can keep the caching detail

## Rough sketch

- This new design move the whole engine more into a database-style, with caching, planning for query, optimization

```
├── apps/
└── modules/
    ├── bridge/
    │   ├── preload/            # Loading over direct call
    │   │   ├── include/
    │   │   └── src/
    │   └── rpc/                # Bridge over RPC link
    │       ├── include/
    │       └── src/
    └── logcat/
        ├── engine/
        │   ├── include/
        │   │   ├── IEngine.h
        │   │   ├── Filter.h
        │   │   └── LogcatFiles.h
        │   └── src/
        │       ├── cache/
        │       │   ├── Cache.h
        │       │   └── Cache.cpp
        │       ├── filesource/
        │       │   ├── LocalFile.h
        │       │   ├── VirtiualNetworkFile.h
        │       │   ├── IFileSource.h
        │       │   ├── LocalFile.cpp
        │       │   └── VirtualNetworkFile.cpp
        │       ├── EngineImpl.h
        │       ├── EngineImpl.cpp
        │       └── filters/
        └── core/
            └── LogcatLine.h
```

- Cache file
  - For simplicity, we shall write the optimized logs into a file. The rules for where to write file is:
    - On desktop app, create a folder .iv_cache in the same folder as the device live
    - On Web app, create .iv_cache in the OPFS space
    - For each logcat file, create a folder: .iv_cache/log-file-name/
      - On web OPFS, to avoid name collision, use .iv_cache/log-file-name-<hash>/. The hash shall be created from file size, 1st 1000 bytes, last 1000 bytes of a file. This is to avoid file collision, not to detect tampering issue
    - Save all the 1MB blobs of that specific file in that folder: .iv_cache/log-file-name/blob-xxx.data
    - We can consider 2 approaches for saving the common data (dictionary for pid/tid/tag):
      - Save as a file in .iv_cache/log-file-name/index
      - Or each block must carry this information
    - To ensure data integrity, add a lock file: .iv_cache/log-file-name/done.lock, to signal that the file is done with parsing. The lock file shall contain the name of ALL blobs, in-order
    - When open a log file, it must check if a cache exist, and if the lock file exist. If neither is true, the engine must run the cache algorithm