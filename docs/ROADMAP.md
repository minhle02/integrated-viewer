# Integrated Viewer: roadmap

What is delivered in which order, when it counts as done, and how it is tested. Requirements are in [INTENT.md](INTENT.md) and the design in [DESIGN.md](DESIGN.md).

Performance targets are the **proposed** ones from INTENT.md. There are no dates.

## Overview

| Milestone | Delivers | State |
|---|---|---|
| [M0](#m0-project-skeleton) | Project skeleton | done on macOS |
| [M1](#m1-loading-engine) | Loading engine, with a command-line tool and benchmark | done on macOS |
| [M2](#m2-filters-and-search) | Filters and search | done on macOS |
| [M3](#m3-desktop-viewer) | ImGui desktop viewer | |
| [M4](#m4-live-streaming) | Device selection and streaming | |
| [M5](#m5-bookmarks-and-saving) | Bookmarks and saving | |
| [M6](#m6-web-build) | Web build | |

M1 and M2 come before any UI, so the memory and speed assumptions are tested early.

## For every milestone

### Definition of done

On top of its own list, a milestone is done only when:

- All tests pass with the `macos-debug`, `macos-release`, `macos-asan` and `macos-tsan` presets.
- The build has no warnings, and `format-check` and `tidy` are clean.
- No lint rule or warning is suppressed without your approval.
- The code follows [STYLE.md](../STYLE.md).
- DESIGN.md matches what was built.
- Performance results, where the milestone has targets, are recorded in DESIGN.md section 9.
- You have reviewed and committed it.

### Test levels

| Level | What it covers | How it runs |
|---|---|---|
| Unit | one class, with fakes for the ports | `ctest`, Catch2, one executable per module |
| Integration | several layers together, on files or fake devices | `ctest` |
| Boundary | forbidden dependencies fail to compile | `ctest` |
| Memory and thread safety | the same tests under ASan/UBSan and TSan | the sanitizer presets |
| Performance | targets on large generated logs | `bench/`, release build, run by hand |
| Manual | what only a person can judge | a checklist per milestone |

### How performance is measured

- Release build, on the Apple M4 used for DESIGN.md section 9, with logs from the generator (from M1).
- Memory is the peak memory footprint reported by `/usr/bin/time -l`. It leaves out the system's file cache.
- Load time is reported twice: with the files already cached, and after dropping them from the cache with `scripts/evict_cache.py`. The target applies to the second.

## M0: Project skeleton

**Target:** a thin slice through all layers that builds and tests.

**Delivered:**

- CMake with presets, pinned dependencies, warnings, sanitizers, format and lint targets.
- `base`, `ports`, `platform`, `logcat/core`, `logcat/engine` and a command-line tool.
- Providers for dependency wiring.

**Done when:**

- [x] Builds and tests on macOS.
- [ ] Builds and tests on Windows (moved to M3).

**Tests:** unit tests per module, compile-failure tests for the boundaries, and one run of the command-line tool on a sample log.

**Last check (2026-11-29, `macos-debug`):** 21 of 21 tests pass, `format-check` and `tidy` are clean. The release and sanitizer presets have not been run since the parser was added.

## M1: Loading engine

**Target:** open 10 GB of logs, split into about 100 files, and fetch any line, without a UI.

| Target | Value |
|---|---|
| First rows available | under 1 s |
| All 10 GB loaded | at most 15 s |
| Peak memory | under 500 MB |

**Deliverables:**

| Task | Delivers | Main tests | State |
|---|---|---|---|
| 1.1 | `LogLineParser` | with and without year, every level, malformed lines | done |
| 1.2 | `LineIndex` | empty input, with and without a final newline, lines 0, 63, 64 and 128, chunks of 1, 7 and 1000 bytes, every line of a few hundred with different lengths | done |
| 1.3 | `BlockReader` | line across a block boundary, line longer than a block, no final newline, `\r\n`, empty file, short reads, read error | done |
| 1.4 | `BlockProcessor`, `FilteredBlock`, `LineBits`, `RowMap`, `LineId`, `Row` | several files in order, lines that do not parse are hidden but numbered, any row found across blocks and files | done |
| 1.5 | `InputManager`, `Session`, `Executor`, the requests `OpenFiles`, `FetchRows`, `CloseSession` and their events | replaced requests, run numbers, close and shutdown during a load, rows fetched during a load, missing file | done |
| 1.6 | Log generator in `scripts/`, command-line tool, benchmark in `bench/` | the generator's counts are correct, end-to-end run of the tool | done |

The skeleton `Engine` and `LineCounter` have been removed.

**Done when:**

- [x] The command-line tool opens 10 GB, and its line count matches the generator's.
- [x] Any requested line is returned with the right content.
- [x] The three targets above are measured and met, or a miss is explained and agreed.

Results are in DESIGN.md, section 9.4: first rows in under 10 ms, 10 GB loaded in 3.6 s from the SSD, 45 MB of memory.

**Test plan:**

- Unit tests as in the table, using an in-memory `FileSystem`.
- An `Executor` that runs on one thread, for repeatable `Session` tests. A second set runs with real threads under TSan.
- Results compared with a simple reference that reads the whole file at once, on small generated logs.
- Benchmark: load time, time to first rows, peak memory, and time to fetch scattered rows.

**Last check (2026-11-30, tasks 1.1 to 1.6):** 104 of 104 tests pass with all four presets, the 13 script tests pass, `format-check` and `tidy` are clean.

## M2: Filters and search

**Target:** the filter and search behaviour of INTENT.md, sections 5.2 and 5.3.

| Target | Value |
|---|---|
| 10 GB loaded and filtered | at most 15 s |
| Peak memory | under 500 MB |
| Search time | measured, no target yet |

**Deliverables:**

| Task | Delivers | Main tests | State |
|---|---|---|---|
| 2.1 | RE2, `TextMatch`, `TextMatcher`, and the speed of matching | syntax, case, invalid and unsupported patterns, several patterns at once, threads | done |
| 2.2 | `Filter`, `FilterSet`, `Predicate`, `FilterEvaluator` | every rule of INTENT.md 5.2 | done |
| 2.3 | `SetFilters`, and filter options in the command-line tool | new filter during a load, rows compared with a simple reference | done |
| 2.4 | The filters that match each row, and color filters in the command-line tool | every matching color and positive filter listed, color filters hide nothing | done |
| 2.5 | Search on the raw line, and its results view, in the five steps below | only visible lines, cancelled by a new filter | done |
| 2.6 | Benchmark with heavy filters, settings chosen again, in the four steps below | the targets | done |

**Steps of 2.5** (design agreed on 2026-12-01):

1. PID and TID become text, in parsing and filters.
2. `Row` carries the raw line, with where each field is in it.
3. The row map, row reader and waiting fetch move out of `Run` into `RowView`, with no change in behaviour.
4. `Search`, with the requests `StartSearch`, `ClearSearch` and `FetchResults`.
5. A search option in the command-line tool, results compared with a simple reference, timing.

**Steps of 2.6:**

1. `iv_bench` takes a fixed filter set, a search and the rows per screen.
2. Measure: workers, then buffers and block size, on the internal SSD; today's settings against the chosen ones on the external one. Scrolling and search with the chosen settings.
3. Choose the settings, apply them and record the figures. Done: at most 6 workers, workers + 1 buffers, 1 MB blocks (DESIGN.md, 9.8). Open there: a screen of 100 rows with sparse filters during a load on the external drive takes over 300 ms to appear.
4. Check that every rule in INTENT.md 5.2 and 5.3 has a test. Done on 2026-12-02, with the table below. Three tests were added: an empty PID or TID, a look-behind pattern, and a search started during a load with filters on.

**Rules of INTENT.md 5.2 and 5.3, and where each is tested:**

| Rule | Tests |
|---|---|
| Positive keeps, negative removes, color never changes what is shown; negative wins; no positive match hides | `FilterEvaluatorTest`: any matching negative, with positive filters, negative filters win, color filters do not change; CLI filter tests |
| The filters that match each line, in set order | `FilterEvaluatorTest` (every matching color and positive filter), `SessionFilterTest` (says which filters match), CLI color tests |
| Quick filters narrow the result | `FilterEvaluatorTest` (quick filter, and the random sets) |
| All conditions must match; level, none chosen means any | `FilterEvaluatorTest` (all conditions, pid or tid anywhere, random sets) |
| A condition on an empty field does not match | `FilterEvaluatorTest` (tag, message, PID and TID) |
| Regex found anywhere, case chosen for each field, accents | `TextMatcherTest`, `FilterEvaluatorTest`, `cli_filters_by_pid_pattern`, `cli_heeds_case` |
| No look-aheads, look-behinds or back-references | `TextMatcherTest` (says which pattern is wrong) |
| Repeated ID, invalid pattern, blank filter reject the whole set; disabled filters are not checked | `FilterEvaluatorTest`, `InputManagerTest`, `SessionFilterTest` (cannot be compiled), `cli_rejects_*` |
| A changed filter reads the files again, at any moment | `SessionFilterTest` (reads again when the filters change) |
| One regex on the line as written, case or not | `SessionSearchTest` (finds the rows), `BlockProcessorTest` (lines ending in `\r\n`), `cli_search_*` |
| Only shown lines are searched | `SessionSearchTest` (searches only the rows shown), `cli_search_agrees_with_a_plain_reading` |
| Covers what is filtered at Enter, also during a load; says how much | `SessionSearchTest` (covers the rows there are, with and without filters) |
| A new search, a new filter or a clear cancels the search | `SessionSearchTest` (drops a search that is replaced) |
| Empty or invalid pattern rejected | `InputManagerTest`, `SessionSearchTest` (cannot be compiled), `cli_rejects_a_bad_search` |
| Apply and Enter, color and order changes, highlighting, the jump to a result | the UI, M3 |

**Done when:**

- [x] Every rule in INTENT.md 5.2 and 5.3 has a test, apart from those of the UI (table above).
- [x] A new filter during a load cancels it and starts again.
- [x] Rows say which filters match them, so a color change or reorder needs no request.
- [x] The targets are measured with heavy text filters (DESIGN.md, 9.8).

**Test plan:**

- Table-driven tests: evaluation order, the matching filters of a row, disabled filters, quick filters, empty fields.
- `TextMatcher`: regex, case option, invalid and unsupported regex rejected, a pattern that makes backtracking engines hang stays quick.
- Search: only visible lines, coverage fixed at Enter, a new search cancels the previous one, a new filter clears results.
- Filtered rows and search hits compared with a simple reference on generated logs.
- Repeated filter changes during a load, under TSan.

**Last check (2026-12-02, tasks 2.1 to 2.6):** 187 of 187 tests pass with all four presets, `format-check` and `tidy` are clean, with no suppressions.

**Decided:** all conditions of a filter must match, PID, TID, tag and message are regular expressions, search matches the raw line, and the library is RE2 (chosen after measuring it against PCRE2, DESIGN.md 9.5).

## M3: Desktop viewer

**Target:** view, filter and search 10 GB in a window, on macOS and Windows.

| Target | Value |
|---|---|
| First rows on screen after opening | under 1 s |
| Scrolled rows on screen | within one or two frames |
| Peak memory | under 500 MB |

**Deliverables:** the UI kit comes first (DESIGN.md, 5.4), so that every view is built from it.

| Task | Delivers | Main tests | State |
|---|---|---|---|
| 3.1 | SDL3 with its renderer and Dear ImGui, a window, and `apps/ui-gallery`, still empty | builds and runs on macOS; Korean typed into a text field | built on 2026-12-02; typing Korean not checked, and not required |
| 3.2 | Design tokens, dark and light themes, fonts, icons | every semantic token set in both themes, text readable on its background, Korean shown | built on 2026-12-03, awaiting review |
| 3.3 | `VirtualTable`, tried in the gallery with 75 million made-up rows | scrollbar arithmetic, text with Korean cut between characters | done on 2026-12-03 |
| 3.4 | The other components, each in the gallery | by eye in the gallery, in both themes | built on 2026-12-03, awaiting your check |
| 3.5 | The app layer, in the seven steps below ([design](features/app-layer/DESIGN.md)) | update tests, listed below | all seven steps built |
| 3.6 | `logcat/ui` (log view, level buttons and quick filters, filter panel, selected-line panel, search panel, file list with ordering) and `apps/desktop` with its providers | manual checklist | built, awaiting your check |
| 3.7 | Measurements, and the open scrolling case of DESIGN.md 9.8 | the targets | |
| 3.8 | Windows: build, run and adapt, after the viewer works on macOS | all tests with MSVC; files with Korean names; typing Korean; display scaling; `MappedFile` for Windows | |

**Steps of 3.5** (design approved on 2026-12-03):

1. `mvu`, the Elm runtime. Done on 2026-12-03.
2. `ui-table` taken out of the UI kit, and a click stops following. Done on 2026-12-03.
3. Files and loading, with the check for events of an older run. Done on 2026-12-03.
4. The shared rows list: scrolling, selection and fetching, with a ticket on each fetch. Done on 2026-12-03.
5. Filters, keeping the place after a reload. Done on 2026-12-03.
6. Search, and jumping to a result. Done on 2026-12-03.
7. Copying, with its new engine request. Done on 2026-12-03.

**Steps of 3.6** (main window as in the [mock](https://claude.ai/artifact/DRfuzRFkAy6XycWeJwDzZf)):

1. App layer: the quick filter applies on its own, leaving the filter list's changes waiting. Built.
2. `apps/desktop` with its providers, file chooser and clipboard: open files, and see and scroll the log. Built.
3. The top bar: the two tabs, quick filter fields and level buttons, applying when typing pauses, and highlights. Core says where a pattern matched. Built.
4. The filter panel and its dialog. A list row in the UI kit shows a filter's kind and has an edit button. Built.
5. The search tab and results, and jumping to a result, with highlights. Built.
6. The files list and ordering dialog, the selected line, the status bar and copying. Built.
7. The [manual checklist](features/desktop/CHECKLIST.md), on real logs. Yours to run.

Steps 1 to 6 were built on 2026-12-03 and await your review.

**Not built:** going to a line by its number (INTENT 5.4). Scrolling, the scrollbar and search jumps reach any line. By number needs an engine request, and was in neither the mock nor these steps.

**Done when:**

- [ ] Every component is in the gallery, in both themes.
- [ ] Views take their colors, sizes, fonts and widgets from the kit (checked in review).
- [ ] Dark and light modes can be switched while running.
- [ ] Korean log text is readable. Typing Korean is good to have, and does not hold up the milestone.
- [ ] Files can be opened, ordered, filtered, searched and scrolled, and a search result jumps to its line.
- [ ] The scrollbar reaches the first and last of 75 million rows.
- [ ] The targets are measured and met.
- [ ] Builds, passes tests and runs on Windows.

**Test plan:**

- `Update` tests without a window: one per user action in DESIGN.md section 3, including events from an old run.
- A row's color: the first matching color filter, or else the first matching positive one (INTENT.md 5.2).
- Scrollbar arithmetic: very large totals, fewer rows than the screen, first and last row.
- File sorting.
- Manual checklist: open, reorder, apply filters during a load, fling, drag, go to line, search, jump, resize.
- Frame time recorded while scrolling during a load.
- Windows is checked on a real Windows machine. I can't run it from your Mac, so you or a CI service would.

**Last check (2026-12-03, tasks 3.1 to 3.6):** 378 of 378 tests pass with all four presets. `format-check` is clean, and `tidy` is clean on every source file, with no suppressions. The manual checklist has not been run.

**Decided (2026-12-02):** SDL3 and Dear ImGui, drawn with SDL's renderer (OpenGL 3 was tried first and needed more memory); dark and light modes; the kit rule is checked in review, not by the build.

**Decided (2026-12-03):** from the web app, a panel for the selected line and one checkbox for all filters (INTENT.md 5.2, 5.4); no ready-made level filters, but level buttons among the quick filters, which the engine already accepts. A status bar showing the ADB and device state comes with M4.

## M4: Live streaming

Designed in [features/adb-streaming/DESIGN.md](features/adb-streaming/DESIGN.md), which also adds streaming to the web build. Its steps:

| Step | Delivers | State |
|---|---|---|
| 1 | `iv_adb`, the protocol | built, awaiting review |
| 2 | socket transport, server launcher, device service, `iv_cli devices` and `logcat` | built, awaiting review |
| 3 | temporary files, the capture, a run that grows | built, awaiting review |
| 4 | the stream controls in the desktop viewer | built, awaiting your check |
| 5 | the web host's tunnel | built, awaiting your check |
| 6 | the viewer on the web | built, awaiting your [check in a browser](features/web/CHECKLIST.md) |

**Last check (2026-12-04, steps 1 to 6):** 464 of 464 tests pass with all four presets, 417 in the web build under Node, and 114 specs of the host site. Neither manual checklist has been run (the desktop's items 24 to 34, and the web's). `format-check` is clean, and `tidy` is clean in the macOS and web builds, with no suppressions. The ingest rate target has not been measured.

**Target:** capture from a device without losing anything the tool receives.

| Target | Value |
|---|---|
| Sustained ingest | 100,000 lines/s for 10 minutes without dropping |
| Peak memory | under 500 MB |

**Deliverables:**

- `adb` client, `SocketTransport`, `AdbDeviceService`.
- `TempFile`, `TempFileStore`, `DiskTempFileStore`.
- Ingest, writing only whole lines to temporary storage, the requests `StartStream` and `StopStream`, device selection, pause and resume.

**Done when:**

- [ ] A device can be selected, and its log started, paused, resumed and stopped.
- [ ] A filter change during a stream reloads what was captured, then continues.
- [ ] A disconnect or a full disk stops the stream, shows why and keeps the capture.
- [ ] Ingest is measured on a fake device and on a real one.

**Test plan:**

- ADB protocol tests over a fake transport, including cut-off and invalid replies.
- A fake device that replays generated logs at a set rate. Captured bytes must equal sent bytes.
- A fake device that sends lines in pieces. No half line is ever shown.
- A fake sink that reports a full disk.
- Filter change, search and stop during a stream, under TSan.
- Manual, with your device: unplug it, restart the ADB server, run a long capture.

Android itself can discard lines before ADB delivers them. That loss is outside the tool and not counted.

**Decide before starting:**

- Speaking the ADB server protocol is proposed.
- Whether to warn before an unsaved capture is discarded.

## M5: Bookmarks and saving

**Target:** parity with the web log viewer.

**Deliverables:**

- Bookmarks panel, and jumping to a bookmark. **Built early, on 2026-12-03**: from a right-click menu, up to 20, the hidden ones greyed out by the app itself, so no engine request is needed. Not yet tried by hand: items 20 to 23 of the [checklist](features/desktop/CHECKLIST.md).
- `SaveStream`: write all streamed logs to a file.
- Whatever storing of filters and bookmarks is decided.

**Done when:**

- [ ] A saved file is byte for byte what was received, up to the moment Save was pressed.
- [ ] A save does not stop the stream.
- [ ] A bookmark jumps to its line. One whose line the filters hide cannot be clicked.
- [ ] You have compared the tool with the web app and found nothing missing.

**Test plan:**

- Saved bytes compared with the bytes sent by the fake device, with and without a running stream.
- Save failures: full disk, destination that cannot be written, close during a save.
- Update tests for adding, removing and jumping to bookmarks, and for a hidden one.
- Manual: the web app's functions, one by one.

**Last check (2026-12-03, bookmarks):** 396 of 396 tests pass with all four presets. `format-check` is clean, and `tidy` is clean on every source file, with no suppressions.

**Decide before starting:** are filters and bookmarks kept after a restart, and where? For now bookmarks are not.

## M6: Web build

**Target:** open local log files in a browser.

**Deliverables:**

- `apps/web` and its providers.
- Browser implementations of the file and executor ports.

**Done when:**

- [ ] The viewer opens, filters and searches local files in a current browser.
- [ ] The `core` and `engine` tests pass when built with Emscripten.

**Test plan:**

- The same unit tests, compiled to WASM.
- Manual checklist from M3 in the browser.
- Load time and memory measured and recorded. No targets are set yet.

**Decide before starting:**

- **Reading files.** `ByteSource` returns bytes at once, which a browser's main thread cannot do. Without threads, either reads become asynchronous or the engine runs in a Web Worker.
- Threads in a browser need the page to be served with cross-origin isolation headers. Where will it be hosted?
- Whether the web build also needs streaming, which no milestone covers.

## Later

Integrated shell and scrcpy viewer: plan only, with no milestone yet.
