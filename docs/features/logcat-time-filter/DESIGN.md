# Time filter: design

This document describes how the design meets [INTENT.md](INTENT.md). The words time filter and limit have the meanings that INTENT.md gives.

## 1. Summary

The engine gets one more layer, below the filter list: the time layer. It keeps the days and the times of each block in memory. So it can skip most blocks of a log with no read.

| As is | To be |
|---|---|
| The engine has three layers. No layer knows the time. | A time layer comes first. The other layers look only at the lines that pass it. |
| The cache keeps the time of the first and the last line of a block. Nothing uses them. | The cache keeps the earliest and the latest time of a block. The time layer skips blocks with them. |

### 1.1 Philosophy

- Time is text from the log. Nothing guesses a year.
- A faster way gives the same lines as the plain way.
- What is not used costs nothing: no memory, and no question to the engine.
- An old peer refuses what it does not know. It never misreads it.

### 1.2 Decisions

| Question | Decision | Why |
|---|---|---|
| Where is the time filter in the engine? | In a layer of its own, `LAYER_TIME`, below the filter list | After a time filter of 5 minutes, a change of any other filter looks only at those 5 minutes. In the filter list, each change would check the time again |
| How does a layer hold limits? | As one positive filter, with a new condition `Predicate::time` | The code that compiles, checks and sends layers stays the same |
| Can the times of the first and the last line of a block decide a skip? | No. The cache keeps the earliest and the latest time instead | The clock can jump inside a block. Lines between the two ends would be lost |
| What happens to the caches that exist? | The cache format gets a new number. Each old cache is built again when its log opens | The caches hold no work of the user. The cost is one slower open for each log |
| How does the app learn the days? | It asks, with `ListDays`, while the panel of the time filter is open | An old viewer of a new engine program gets no event that it does not know |

## 2. High-level design

```mermaid
sequenceDiagram
    actor User
    participant V as TimeButton
    participant T as TimeUpdate
    participant E as engine
    participant B as blocks in memory
    User->>V: opens the panel
    V->>T: TimePanelOpened
    T->>E: ListDays
    E->>B: days of each block
    E-->>T: DaysListed
    User->>V: types 14.05, presses Enter
    V->>T: TimeCommitted
    Note over T: TimeText makes the limits,<br/>or an error that the panel shows
    T->>E: SetLayer(LAYER_TIME, one filter with the limits)
    loop each block
        E->>B: day, earliest and latest time
        alt all outside the limits
            Note over E: no line passes, no read
        else all inside, and every line is logcat
            Note over E: every line passes, no read for this layer
        else
            Note over E: reads the times of the block
        end
    end
    E-->>T: a new view of the log
```

## 3. Low-level design

### 3.1 The time layer

```mermaid
classDiagram
    class Layer {
        LAYER_TIME
        LAYER_FILTERS
        LAYER_QUICK
        LAYER_SEARCH
    }
    class TimePoint {
        uint32 year, 0 if none
        uint32 monthDay
        int32 ms
    }
    class TimeLimits {
        optional~TimePoint~ from
        optional~TimePoint~ to
        contains(TimePoint) bool
    }
    class Predicate {
        optional~TimeLimits~ time
    }
    class DayTimes {
        string day
        int32 earliestMs
        int32 latestMs
    }
    class BlockTimes {
        vector~DayTimes~ days
        bool known
        bool hasOther
        reach(TimeLimits) TimeReach
    }
    class TimeReach {
        TIME_REACH_NONE
        TIME_REACH_SOME
        TIME_REACH_ALL
    }
    class LayeredBlock {
        shared_ptr~BlockTimes~ times
    }
    class BlockRecord {
        int32 earliestMs
        int32 latestMs
        string date
    }
    Predicate --> TimeLimits
    TimeLimits --> TimePoint
    BlockTimes --> DayTimes
    BlockTimes ..> TimeReach
    LayeredBlock --> BlockTimes
    BlockRecord ..> BlockTimes : gives
```

- `TimePoint`, `TimeLimits`, `DayTimes` and `BlockTimes` are in `logcat/core`. They read no file and have no state.
- `TimeLimits::contains` compares the month, the day and the time. It compares the year only when both sides have one. For a line without a year, it takes the year from both limits first. When **From** is later than **To**, a line passes if it is after **From** or before **To**. Only a range over the end of a year gives such limits, because `TimeUpdate` refuses the others.
- A block from the cache takes its `BlockTimes` from the `BlockRecord`. A block from text gets them when a worker parses it. Such a block can have more than one day.
- `known` is `false` if a time in a block of the cache is not `HH:MM:SS.mmm`. The engine then reads the block and checks each line. In such a line, the engine reads the hours, the minutes, the seconds and the first three digits after the point. A line whose time cannot be read does not pass.
- `hasOther` is `true` if a line of the block has no time that can be read. `reach` then never gives `TIME_REACH_ALL`. In a block of the cache, the bit of `LOG_LEVEL_UNKNOWN` in the `BlockSummary` tells this.
- `LayerRule` gets the `TimeReach` of the block. `BlockProcessor::needsBytes` reads a block for the time layer only when the reach is `TIME_REACH_SOME`.

**An empty time layer costs no memory:**

- The bits of an empty time layer are null, which means that every line passes. `BlockProcessor` already reads null bits in this way.
- `LAYER_FILTERS` still always has bits. So the panels always find some.
- With no time filter, a block holds the same bits as before this feature.

**A new load has no time filter.** `LayerSets::forNewLoad` empties the time layer, as it empties the search. A time belongs to one log.

**The cache format** goes from 1 to 2, because two fields of `BlockRecord` change their meaning. An engine does not use a cache of another format. It builds the cache again.

### 3.2 The new request

| Request | Answer | What the engine does |
|---|---|---|
| `ListDays{ticket}` | `DaysListed{run, ticket, days}` | Gives the days of the blocks in memory, each one time, in the order of the log. It reads nothing |
The panel of the time filter asks again while a load adds lines and the panel is open. It asks at most one time in 200 ms.

**On the wire:**

- The wire enum gets `Time` at its end, with the value 3. `Wire.cpp` maps the wire values to the C++ values, because the C++ enum is in the order of the layers.
- `Predicate` gets `time` at its end. The unions get the new request and event at their ends.
- An engine program from before this feature refuses `ListDays` and `SetLayer` with the layer 3. It cannot misread them. But its answer is a general `EngineError` with no request in it, and for the app that error normally means that the load stopped.
- So the app always sends `ListDays` before it sends limits. If such an error comes while the app waits for the days, the engine is too old. The app then says so, does not ask again, and does not touch the load.
- The app sends these requests only after the user uses the time filter. So a new app still works with an old engine program.

### 3.3 The app: the time filter

```mermaid
classDiagram
    class TimeState {
        TimeEntry from
        TimeEntry to
        TimeChoice applied
        vector~string~ days
        optional~TimeEntries~ pending
        optional~TimeChoice~ sent
        optional~CarriedTime~ carried
        optional~TimeProblem~ problem
        bool isTooOld
    }
    class TimeUpdate {
        apply(TimeState, TimeMsg)
    }
    class TimeText {
        read(entries, days) expected~TimeChoice~
        label(TimeLimits) string
    }
    class TimeButton {
        draw(TimeButtonInput, Look, Memory, Dispatch)
    }
    class TopBar
    TimeUpdate --> TimeState
    TimeUpdate ..> TimeText
    TimeButton ..> TimeText
    TopBar --> TimeButton
```

- `TimeUpdate` is a new feature in `logcat/app/time`, beside the filters and the search. `AppState` gets `TimeState time`.
- `TimeText` has the pure rules: short times, the order of the days, the errors and the label of the button. Tests cover it with no window.
- To apply limits, `TimeUpdate` keeps the entries in `pending` and asks for the days. With the answer, it reads the entries, and sends the limits if they are right. So the order of the limits is always judged with all the days that the log has now.
- A new load resets `TimeState`, as it resets the search.
- A fork starts with a load, so its limits wait in `carried` until the app asks the engine for the log of the other window. If the user opens another log first, the app drops them.
- `ForkTicket` gets the two limits, each only if it is set. The text form adds `from` and `to`, and a ticket without them has no time filter. The new window applies them with its quick filter.
- `LogcatWidgetView` draws a chip with `TimeText::label`, when a limit is applied.

**The first row of the top bar:**

- `TopBar` draws `TimeButton`, and then `QuickFilterBar` in the room that is left. The button is `ui::FieldButton`, a new component of the UI kit. It has the colors of `ui::TextField`, and the focus color only while its panel is open.
- The level buttons become `ui::ButtonStrip`, a new component of the UI kit: buttons of 20 px that share their borders. The strip has the six levels from Verbose to Fatal.
- In a row that is too narrow, the fields become narrower as before: the message first, then the tag, then PID and TID. When they are all at their smallest width, `TimeButton` shows only its icon, with the limits in the tooltip.

## 4. Pseudocode

This section shows the main interface only.

```cpp
// logcat/core: what a block can say of the time filter without a read.
TimeReach BlockTimes::reach(limits) {
  if (!known) return TIME_REACH_SOME;
  bool some = false, all = !hasOther;
  for (const DayTimes& day : days) {
    // Limits over the end of a year are two parts: each is tried.
    some = some || overlaps(limits, day);
    all = all && covers(limits, day);
  }
  return !some ? TIME_REACH_NONE : all ? TIME_REACH_ALL : TIME_REACH_SOME;
}
```

## 5. Errors

| What goes wrong | What the user sees |
|---|---|
| A limit is not a time, or **From** is later than **To** | The panel marks the field and says why. The button is marked too, and the status line says why, because the right-click menu opens no panel. The log does not change |
| No line is between the limits | The log is empty, and the panel says so. |
| The engine of the site is from before this feature | The panel says that the engine is too old for the time filter |

## 6. Tests

| Part | How it is tested |
|---|---|
| `TimeLimits`, `TimeText` | Tables of cases: short times, a day alone, over midnight, over the end of a year, with and without a year, errors, labels |
| `BlockTimes::reach` | For random blocks with clock jumps and lines that are not logcat, a skip gives the same lines as a check of each line |
| The time layer | The layer tests of the engine, with the time layer on and off, during a load, on a stream and on a cached log. One test counts the reads of blocks |
| Memory of an empty time layer | A block has the same number of bitsets as before |
| `ForkTicket` | The limits there and back, and a ticket without them |
| The wire | Each new message there and back. An old schema refuses the new layer |
| The targets of INTENT.md | `iv_bench` gets an option for a time filter |

## 7. Known limits

- **The first open of each log is slower one time**, because the cache format changes.
- **A log that is read as text** has no cache. A time filter then reads the blocks that the times in memory cannot decide, from the source file.
