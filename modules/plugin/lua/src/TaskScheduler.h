#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>

#include "PluginContext.h"
#include "iv/plugin/core/Asset.h"
#include "iv/plugin/core/ConfigAccess.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/core/DeviceStream.h"
#include "iv/plugin/core/LogAccess.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/core/TempFiles.h"

struct lua_State;

namespace iv::plugin {

using TaskClock = std::chrono::steady_clock;

// What a task waits for.
struct SleepWait {
  TaskClock::time_point until;
};
struct ExecWait {
  uint64_t ticket = 0U;
};
// The answer of a scan of the log.
struct ScanWait {
  uint64_t ticket = 0U;
};
struct JoinWait {
  uint64_t task = 0U;
};
// The next event of a capture, or the end of a selection.
struct CaptureWait {
  uint64_t capture = 0U;
  CaptureKind kind = CAPTURE_KIND_EVENTS;
  // The mirror whose overlay has the capture.
  MirrorSlot slot = MIRROR_SLOT_FIRST;
};
// What a task waits for on a stream of the device.
enum StreamWaitKind : uint8_t {
  STREAM_WAIT_OPEN = 0,  // the stream opened, or ended
  STREAM_WAIT_READ,      // a byte, or the end of the channel
  STREAM_WAIT_LINE,      // a line, or the end of the channel
  STREAM_WAIT_WRITE,     // room to write, or the end
  STREAM_WAIT_END,       // the end of the stream
  STREAM_WAIT_EXACT,     // count bytes, or the end of the stream
  STREAM_WAIT_MAX,
};
// The call that waits runs again once the wait is over, and gives the answer
// itself: the scheduler only looks whether the wait is over.
struct StreamWait {
  std::shared_ptr<DeviceStream> stream;
  StreamWaitKind kind = STREAM_WAIT_OPEN;
  StreamChannel channel = STREAM_CHANNEL_STDOUT;
  size_t count = 0U;  // of STREAM_WAIT_EXACT
};
// A declared file of the plugin that loads. On the web, a fetch: the
// scheduler asks for a frame every ASSET_POLL until it ends.
struct AssetWait {
  std::shared_ptr<AssetJob> asset;
};
// A job of the device, such as a copy.
struct JobWait {
  std::shared_ptr<DeviceJob> job;
};
// The file that the user picks. The call runs again once it is picked.
struct PickWait {
  std::shared_ptr<PickJob> pick;
};
// The work on a temporary file, or a dialog. The call runs again once it is
// done.
struct FileWait {
  std::shared_ptr<FileJob> job;
};
// The answer of a change of the configuration.
struct ApplyWait {
  uint64_t ticket = 0U;
};
// Nothing: the task is ready, or it yielded at the end of the budget.
using TaskWait = std::variant<std::monostate, SleepWait, ExecWait, JoinWait,
                              CaptureWait, StreamWait, AssetWait, JobWait,
                              ScanWait, PickWait, ApplyWait, FileWait>;

enum TaskState : uint8_t {
  TASK_STATE_READY = 0,  // runs at the next tick
  TASK_STATE_RUNNING,
  TASK_STATE_WAITING,
  TASK_STATE_ENDED,
  TASK_STATE_MAX,
};

// Who a task belongs to: the plugin, or the card of one mirror. The tasks of a
// card end when its mirror stops.
constexpr uint8_t TASK_OWNER_PLUGIN = 0U;
constexpr uint8_t ownerOfCard(const MirrorSlot i_slot) {
  return static_cast<uint8_t>(i_slot + 1U);
}

// One task: a Lua thread that runs a function of the plugin.
struct Task {
  uint64_t id = 0U;
  uint8_t owner = TASK_OWNER_PLUGIN;
  lua_State* thread = nullptr;
  int32_t threadRef = -2;  // LUA_NOREF
  TaskState state = TASK_STATE_READY;
  TaskWait wait;
  // The values of the first resume, on the thread's stack. 0 after it.
  int32_t startValues = 0;
  // The answer of an ExecWait, once it came.
  std::optional<ExecDone> execAnswer;
  // The answer of a ScanWait, once it came.
  std::optional<LogScanDone> scanAnswer;
  // The answer of an ApplyWait, once it came.
  std::optional<ApplyDone> applyAnswer;
  // The task has waited since it started. The end of the budget is no wait.
  bool hasWaited = false;
  // The Lua time since the task's last wait of its own.
  std::chrono::nanoseconds ownTime{0};
  bool cancelled = false;
  // A table of what the function returned, kept for t:await().
  int32_t resultsRef = -2;  // LUA_NOREF
  // A Lua handle holds the task: it stays in the list after its end.
  bool handled = false;
};

// The tasks of one plugin. Used on the UI thread, with the plugin's state.
//
// Each task is a Lua thread whose function is a C body: the body calls the
// plugin's function and keeps its results. A call that waits sets the task's
// wait and yields with a continuation. The continuation pushes what the wait
// gave once the task runs again. So everything that takes memory runs inside
// the task, where Lua catches its errors: nothing is pushed from outside.
class TaskScheduler {
 public:
  // How often a task that waits for an asset that loads looks again.
  static constexpr std::chrono::milliseconds ASSET_POLL{50};

  // i_most: the tasks that may live at once.
  TaskScheduler(lua_State* o_main, PluginContext& o_context, size_t i_most);
  TaskScheduler(const TaskScheduler&) = delete;
  TaskScheduler& operator=(const TaskScheduler&) = delete;
  ~TaskScheduler() = default;

  // Makes a task of the function under i_args arguments at the top of o_from's
  // stack, and takes them off. Must run in protected mode, as it takes memory.
  // None, and nothing taken, if too many tasks live.
  std::optional<uint64_t> create(lua_State* o_from, int32_t i_args,
                                 uint8_t i_owner);

  // Runs a task that is ready, until it waits, yields or ends. Gives an error
  // of the task, with its traceback.
  std::optional<std::string> run(uint64_t i_id);

  // Wakes the tasks whose wait is over. Then runs the ready ones, in turns,
  // until the clock passes i_budgetEnd. A task made in this tick runs in the
  // next one.
  std::optional<std::string> tick(TaskClock::time_point i_budgetEnd);

  // An answer of exec for the task that waits for it. False if none does.
  bool deliverExec(const ExecDone& i_done);

  // The same for the answer of a scan, which it takes if a task waits for it.
  bool deliverScan(LogScanDone& o_done);

  // The same for the answer of a change of the configuration.
  bool deliverApply(const ApplyDone& i_done);

  // Ends a task that does not run now. Its <close> variables run, called from
  // o_from. Gives the error of a <close>, if any.
  std::optional<std::string> cancel(uint64_t i_id, lua_State* o_from);
  // Ends all the tasks, before the plugin goes. Their errors are logged only.
  void cancelAll();
  // Ends the tasks of i_owner, as cancelAll does.
  void cancelOwned(uint8_t i_owner);

  // The task that runs now, if its thread is i_lua.
  Task* running(const lua_State* i_lua) const;
  Task* find(uint64_t i_id);

  // Pushes what a wait gave to the task that runs again, and clears the wait.
  // Gives the count of values.
  int32_t pushWake(lua_State* o_lua, Task& o_task);
  // Pushes the results of an ended task, or nil and "cancelled". Gives their
  // count.
  int32_t pushResults(lua_State* o_to, const Task& i_task) const;
  // Pushes the next event of a capture, the selection that ended it, or nil
  // and the reason of its end.
  int32_t pushCapture(lua_State* o_lua, const CaptureWait& i_wait);
  // Keeps the i_count values at the top of o_lua, what the function of the
  // running task returned, if a handle holds the task.
  void keepResults(lua_State* o_lua, int32_t i_count);

  // A handle in Lua holds the task, or no longer does.
  void markHandled(uint64_t i_id);
  void dropHandle(uint64_t i_id);

  // The tasks that did not end.
  size_t liveCount() const;
  // The task has not ended.
  bool lives(uint64_t i_id) const;
  // The tasks that wait for an answer of exec.
  size_t execWaits() const;
  // The tasks that wait for the answer of a scan.
  size_t scanWaits() const;
  // Now if a task is ready, the end of the nearest sleep, or none.
  std::optional<TaskClock::time_point> nextWake() const;

  // The state is about to close: what its finalizers do is no longer kept.
  void close();

 private:
  // The task has ended: its thread goes, and the task too if no handle holds
  // it. o_task is not valid after.
  void end(Task& o_task);
  bool isOver(const Task& i_task, TaskClock::time_point i_now) const;
  static bool isOver(const StreamWait& i_wait);
  std::string errorOf(lua_State* i_thread, int32_t i_status) const;

  lua_State* m_main;
  PluginContext& m_context;
  size_t m_most;
  // In the order that the tasks were made.
  std::map<uint64_t, Task> m_tasks;
  uint64_t m_lastId = 0U;
  // The task that ran last in a tick: the next tick starts after it.
  uint64_t m_lastRun = 0U;
  bool m_closing = false;
};

}  // namespace iv::plugin
