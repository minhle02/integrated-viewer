#include "TaskScheduler.h"

#include <format>
#include <utility>
#include <vector>

#include "Bindings.h"
#include "ConfigBindings.h"
#include "LogcatBindings.h"
#include "LuaApi.h"
#include "Sandbox.h"
#include "iv/base/Log.h"

namespace iv::plugin {
namespace {

// The most levels of a traceback.
constexpr int32_t TRACE_LEVELS = 12;

// After the function of the plugin returned: its results are the whole stack.
int bodyDone(lua_State* const o_lua, const int /*i_status*/,
             const lua_KContext /*i_context*/) {
  const PluginContext& context = Sandbox::contextOf(o_lua);
  context.scheduler->keepResults(o_lua, lua_gettop(o_lua));
  return 0;
}

// The function of each task: it calls the plugin's function, which is under its
// arguments on the stack. The call can yield: bodyDone continues it.
int body(lua_State* const o_lua) {
  lua_callk(o_lua, lua_gettop(o_lua) - 1, LUA_MULTRET, 0, bodyDone);
  return bodyDone(o_lua, LUA_OK, 0);
}

}  // namespace

TaskScheduler::TaskScheduler(lua_State* const o_main, PluginContext& o_context,
                             const size_t i_most)
    : m_main(o_main), m_context(o_context), m_most(i_most) {}

std::optional<uint64_t> TaskScheduler::create(lua_State* const o_from,
                                              const int32_t i_args,
                                              const uint8_t i_owner) {
  if (liveCount() >= m_most) {
    return std::nullopt;
  }
  lua_State* const thread = lua_newthread(o_from);
  const int32_t threadRef = luaL_ref(o_from, LUA_REGISTRYINDEX);
  if (lua_checkstack(thread, i_args + 2) == 0) {
    luaL_unref(o_from, LUA_REGISTRYINDEX, threadRef);
    luaL_error(o_from, "not enough memory");
  }
  lua_pushcfunction(thread, body);
  lua_xmove(o_from, thread, i_args + 1);
  Task task;
  task.id = ++m_lastId;
  task.owner = i_owner;
  task.thread = thread;
  task.threadRef = threadRef;
  task.startValues = i_args + 1;
  m_tasks.emplace(task.id, std::move(task));
  return m_lastId;
}

std::optional<std::string> TaskScheduler::run(const uint64_t i_id) {
  Task* const task = find(i_id);
  if (task == nullptr || task->state != TASK_STATE_READY) {
    return std::nullopt;
  }
  const int32_t values = std::exchange(task->startValues, 0);
  task->state = TASK_STATE_RUNNING;
  m_context.currentTask = task;
  m_context.budgetYield = false;
  m_context.sliceStart = m_context.clock();
  int results = 0;
  const int32_t status = lua_resume(task->thread, m_main, values, &results);
  // The task is still in the list: a running task is not ended, so nothing
  // took it out.
  task->ownTime += m_context.clock() - m_context.sliceStart;
  m_context.currentTask = nullptr;
  m_lastRun = i_id;
  if (status == LUA_YIELD) {
    lua_pop(task->thread, results);
    if (m_context.budgetYield ||
        std::holds_alternative<std::monostate>(task->wait)) {
      task->state = TASK_STATE_READY;
    } else {
      task->state = TASK_STATE_WAITING;
      task->hasWaited = true;
      task->ownTime = std::chrono::nanoseconds{0};
    }
    return std::nullopt;
  }
  if (status == LUA_OK) {
    end(*task);
    return std::nullopt;
  }
  return errorOf(task->thread, status);
}

std::optional<std::string> TaskScheduler::tick(
    const TaskClock::time_point i_budgetEnd) {
  m_context.budgetEnd = i_budgetEnd;
  const TaskClock::time_point now = m_context.clock();
  std::vector<uint64_t> first;
  std::vector<uint64_t> later;
  for (auto& [id, task] : m_tasks) {
    if (task.state == TASK_STATE_WAITING && isOver(task, now)) {
      task.state = TASK_STATE_READY;
    }
    if (task.state == TASK_STATE_READY) {
      // In turns: those after the one that ran last go first.
      (id > m_lastRun ? first : later).push_back(id);
    }
  }
  first.insert(first.end(), later.begin(), later.end());
  for (const uint64_t id : first) {
    if (m_context.clock() >= i_budgetEnd) {
      break;
    }
    if (auto error = run(id)) {
      return error;
    }
  }
  return std::nullopt;
}

bool TaskScheduler::deliverExec(const ExecDone& i_done) {
  for (auto& [id, task] : m_tasks) {
    const auto* const wait = std::get_if<ExecWait>(&task.wait);
    if (task.state == TASK_STATE_WAITING && wait != nullptr &&
        wait->ticket == i_done.ticket && !task.execAnswer) {
      task.execAnswer = i_done;
      return true;
    }
  }
  return false;
}

bool TaskScheduler::deliverScan(LogScanDone& o_done) {
  for (auto& [id, task] : m_tasks) {
    const auto* const wait = std::get_if<ScanWait>(&task.wait);
    if (task.state == TASK_STATE_WAITING && wait != nullptr &&
        wait->ticket == o_done.ticket && !task.scanAnswer) {
      task.scanAnswer = std::move(o_done);
      return true;
    }
  }
  return false;
}

bool TaskScheduler::deliverApply(const ApplyDone& i_done) {
  for (auto& [id, task] : m_tasks) {
    const auto* const wait = std::get_if<ApplyWait>(&task.wait);
    if (task.state == TASK_STATE_WAITING && wait != nullptr &&
        wait->ticket == i_done.ticket && !task.applyAnswer) {
      task.applyAnswer = i_done;
      return true;
    }
  }
  return false;
}

std::optional<std::string> TaskScheduler::cancel(const uint64_t i_id,
                                                 lua_State* const o_from) {
  Task* const task = find(i_id);
  if (task == nullptr || task->state == TASK_STATE_ENDED ||
      task->state == TASK_STATE_RUNNING) {
    return std::nullopt;
  }
  task->cancelled = true;
  // The <close> variables run as a call that is not a task.
  m_context.hooksLeft = m_context.hooksPerCall;
  std::optional<std::string> error;
  if (lua_closethread(task->thread, o_from) != LUA_OK) {
    size_t size = 0U;
    const char* const text = lua_type(task->thread, -1) == LUA_TSTRING
                                 ? lua_tolstring(task->thread, -1, &size)
                                 : nullptr;
    error = text != nullptr ? std::string(text, size)
                            : std::string("an error in a <close> variable");
  }
  end(*task);
  return error;
}

void TaskScheduler::cancelAll() {
  std::vector<uint64_t> ids;
  for (const auto& [id, task] : m_tasks) {
    if (task.state != TASK_STATE_ENDED && task.state != TASK_STATE_RUNNING) {
      ids.push_back(id);
    }
  }
  for (const uint64_t id : ids) {
    if (const auto error = cancel(id, m_main)) {
      IV_LOG_WARNING("plugin {}: a task that ended: {}", m_context.name,
                     *error);
      m_context.log.add(PLUGIN_LOG_LEVEL_WARNING,
                        std::format("a task that ended: {}", *error));
    }
  }
}

void TaskScheduler::cancelOwned(const uint8_t i_owner) {
  std::vector<uint64_t> ids;
  for (const auto& [id, task] : m_tasks) {
    if (task.owner == i_owner && task.state != TASK_STATE_ENDED &&
        task.state != TASK_STATE_RUNNING) {
      ids.push_back(id);
    }
  }
  for (const uint64_t id : ids) {
    if (const auto error = cancel(id, m_main)) {
      IV_LOG_WARNING("plugin {}: a task that ended: {}", m_context.name,
                     *error);
      m_context.log.add(PLUGIN_LOG_LEVEL_WARNING,
                        std::format("a task that ended: {}", *error));
    }
  }
}

Task* TaskScheduler::running(const lua_State* const i_lua) const {
  Task* const task = m_context.currentTask;
  return task != nullptr && task->thread == i_lua ? task : nullptr;
}

Task* TaskScheduler::find(const uint64_t i_id) {
  const auto found = m_tasks.find(i_id);
  return found != m_tasks.end() ? &found->second : nullptr;
}

bool TaskScheduler::lives(const uint64_t i_id) const {
  const auto found = m_tasks.find(i_id);
  return found != m_tasks.end() && found->second.state != TASK_STATE_ENDED;
}

int32_t TaskScheduler::pushWake(lua_State* const o_lua, Task& o_task) {
  // No C++ object that owns memory is made here: a push can raise an error of
  // Lua, which jumps over destructors. The answer stays in the task until it
  // is on the stack.
  const TaskWait wait = std::exchange(o_task.wait, std::monostate{});
  if (std::holds_alternative<ExecWait>(wait)) {
    const ExecStatus status =
        o_task.execAnswer ? o_task.execAnswer->status : EXEC_STATUS_FAILED;
    if (o_task.execAnswer && status == EXEC_STATUS_OK) {
      const std::string& output = o_task.execAnswer->output;
      lua_pushlstring(o_lua, output.data(), output.size());
      o_task.execAnswer.reset();
      return 1;
    }
    o_task.execAnswer.reset();
    const char* reason = "failed";
    if (status == EXEC_STATUS_TIMEOUT) {
      reason = "timeout";
    } else if (status == EXEC_STATUS_NO_DEVICE) {
      reason = "no device";
    }
    lua_pushnil(o_lua);
    lua_pushstring(o_lua, reason);
    return 2;
  }
  if (std::holds_alternative<ScanWait>(wait)) {
    const int32_t count = LogcatBindings::pushScan(o_lua, o_task.scanAnswer);
    o_task.scanAnswer.reset();
    return count;
  }
  if (std::holds_alternative<ApplyWait>(wait)) {
    const int32_t count = ConfigBindings::pushApply(o_lua, o_task.applyAnswer);
    o_task.applyAnswer.reset();
    return count;
  }
  if (const auto* const capture = std::get_if<CaptureWait>(&wait)) {
    return pushCapture(o_lua, *capture);
  }
  if (const auto* const join = std::get_if<JoinWait>(&wait)) {
    const Task* const target = find(join->task);
    if (target == nullptr) {
      lua_pushnil(o_lua);
      lua_pushliteral(o_lua, "cancelled");
      return 2;
    }
    return pushResults(o_lua, *target);
  }
  return 0;
}

int32_t TaskScheduler::pushCapture(lua_State* const o_lua,
                                   const CaptureWait& i_wait) {
  OverlayScene* const scene = i_wait.slot < MIRROR_SLOT_MAX
                                  ? m_context.scenes.at(i_wait.slot)
                                  : nullptr;
  if (scene == nullptr) {
    lua_pushnil(o_lua);
    lua_pushliteral(o_lua, "cancelled");
    return 2;
  }
  if (i_wait.kind == CAPTURE_KIND_EVENTS) {
    if (const auto event = scene->takeEvent(i_wait.capture)) {
      Bindings::pushEvent(o_lua, *event);
      return 1;
    }
  }
  const std::optional<CaptureResult> result = scene->result(i_wait.capture);
  if (i_wait.kind != CAPTURE_KIND_EVENTS) {
    // A selection has no handle that reads its end later.
    scene->forget(i_wait.capture);
  }
  if (result && result->end == CAPTURE_END_SELECTED) {
    const SelectionBox& box = result->box;
    if (i_wait.kind == CAPTURE_KIND_POINT) {
      lua_pushnumber(o_lua, box.x);
      lua_pushnumber(o_lua, box.y);
      return 2;
    }
    lua_createtable(o_lua, 0, 4);
    lua_pushnumber(o_lua, box.x);
    lua_setfield(o_lua, -2, "x");
    lua_pushnumber(o_lua, box.y);
    lua_setfield(o_lua, -2, "y");
    lua_pushnumber(o_lua, box.width);
    lua_setfield(o_lua, -2, "w");
    lua_pushnumber(o_lua, box.height);
    lua_setfield(o_lua, -2, "h");
    return 1;
  }
  lua_pushnil(o_lua);
  lua_pushstring(
      o_lua, Bindings::reasonOf(result ? result->end : CAPTURE_END_CANCELLED));
  return 2;
}

int32_t TaskScheduler::pushResults(lua_State* const o_to,
                                   const Task& i_task) const {
  if (i_task.cancelled) {
    lua_pushnil(o_to);
    lua_pushliteral(o_to, "cancelled");
    return 2;
  }
  if (i_task.resultsRef == LUA_NOREF) {
    return 0;
  }
  lua_rawgeti(o_to, LUA_REGISTRYINDEX, i_task.resultsRef);
  const int32_t table = lua_gettop(o_to);
  lua_getfield(o_to, table, "n");
  const auto count = static_cast<int32_t>(lua_tointeger(o_to, -1));
  lua_pop(o_to, 1);
  luaL_checkstack(o_to, count, "too many results");
  for (int32_t index = 1; index <= count; ++index) {
    lua_rawgeti(o_to, table, index);
  }
  lua_remove(o_to, table);
  return count;
}

void TaskScheduler::keepResults(lua_State* const o_lua, const int32_t i_count) {
  Task* const task = running(o_lua);
  if (task == nullptr || !task->handled) {
    return;
  }
  lua_createtable(o_lua, i_count, 1);
  for (int32_t index = 1; index <= i_count; ++index) {
    // The table is at the top, and the results are under it.
    lua_pushvalue(o_lua, -(i_count + 1) + (index - 1));
    lua_rawseti(o_lua, -2, index);
  }
  lua_pushinteger(o_lua, i_count);
  lua_setfield(o_lua, -2, "n");
  task->resultsRef = luaL_ref(o_lua, LUA_REGISTRYINDEX);
}

void TaskScheduler::markHandled(const uint64_t i_id) {
  if (Task* const task = find(i_id)) {
    task->handled = true;
  }
}

void TaskScheduler::dropHandle(const uint64_t i_id) {
  if (m_closing) {
    return;
  }
  Task* const task = find(i_id);
  if (task == nullptr) {
    return;
  }
  task->handled = false;
  if (task->state == TASK_STATE_ENDED) {
    luaL_unref(m_main, LUA_REGISTRYINDEX, task->resultsRef);
    m_tasks.erase(i_id);
  }
}

size_t TaskScheduler::liveCount() const {
  size_t count = 0U;
  for (const auto& [id, task] : m_tasks) {
    count += task.state != TASK_STATE_ENDED ? 1U : 0U;
  }
  return count;
}

size_t TaskScheduler::execWaits() const {
  size_t count = 0U;
  for (const auto& [id, task] : m_tasks) {
    count += std::holds_alternative<ExecWait>(task.wait) ? 1U : 0U;
  }
  return count;
}

size_t TaskScheduler::scanWaits() const {
  size_t count = 0U;
  for (const auto& [id, task] : m_tasks) {
    count += std::holds_alternative<ScanWait>(task.wait) ? 1U : 0U;
  }
  return count;
}

std::optional<TaskClock::time_point> TaskScheduler::nextWake() const {
  std::optional<TaskClock::time_point> wake;
  const TaskClock::time_point now = m_context.clock();
  for (const auto& [id, task] : m_tasks) {
    // A wait that is over: an answer came, or the task to await ended.
    if (task.state == TASK_STATE_READY ||
        (task.state == TASK_STATE_WAITING && isOver(task, now))) {
      return now;
    }
    if (task.state != TASK_STATE_WAITING) {
      continue;
    }
    std::optional<TaskClock::time_point> until;
    if (const auto* const sleep = std::get_if<SleepWait>(&task.wait)) {
      until = sleep->until;
    } else if (std::holds_alternative<AssetWait>(task.wait)) {
      until = now + ASSET_POLL;
    }
    if (until && (!wake || *until < *wake)) {
      wake = until;
    }
  }
  return wake;
}

void TaskScheduler::close() { m_closing = true; }

void TaskScheduler::end(Task& o_task) {
  o_task.state = TASK_STATE_ENDED;
  if (const auto* const scan = std::get_if<ScanWait>(&o_task.wait);
      scan != nullptr && !o_task.scanAnswer && m_context.channels != nullptr &&
      m_context.channels->log != nullptr) {
    m_context.channels->log->forget(scan->ticket);
  }
  o_task.scanAnswer.reset();
  o_task.wait = std::monostate{};
  // A capture ends with the task that made it.
  for (OverlayScene* const scene : m_context.scenes) {
    if (scene != nullptr) {
      scene->endCaptureOfTask(m_context.index, o_task.id);
    }
  }
  luaL_unref(m_main, LUA_REGISTRYINDEX, o_task.threadRef);
  o_task.threadRef = LUA_NOREF;
  o_task.thread = nullptr;
  if (!o_task.handled) {
    luaL_unref(m_main, LUA_REGISTRYINDEX, o_task.resultsRef);
    const uint64_t id = o_task.id;
    m_tasks.erase(id);
  }
}

bool TaskScheduler::isOver(const Task& i_task,
                           const TaskClock::time_point i_now) const {
  if (const auto* const sleep = std::get_if<SleepWait>(&i_task.wait)) {
    return i_now >= sleep->until;
  }
  if (std::holds_alternative<ExecWait>(i_task.wait)) {
    return i_task.execAnswer.has_value();
  }
  if (std::holds_alternative<ScanWait>(i_task.wait)) {
    return i_task.scanAnswer.has_value();
  }
  if (std::holds_alternative<ApplyWait>(i_task.wait)) {
    return i_task.applyAnswer.has_value();
  }
  if (const auto* const pick = std::get_if<PickWait>(&i_task.wait)) {
    return pick->pick->done;
  }
  if (const auto* const file = std::get_if<FileWait>(&i_task.wait)) {
    return file->job->done;
  }
  if (const auto* const join = std::get_if<JoinWait>(&i_task.wait)) {
    const auto found = m_tasks.find(join->task);
    return found == m_tasks.end() || found->second.state == TASK_STATE_ENDED;
  }
  if (const auto* const stream = std::get_if<StreamWait>(&i_task.wait)) {
    return isOver(*stream);
  }
  if (const auto* const asset = std::get_if<AssetWait>(&i_task.wait)) {
    return asset->asset->status() != ASSET_STATUS_LOADING;
  }
  if (const auto* const job = std::get_if<JobWait>(&i_task.wait)) {
    return job->job->status() != JOB_STATUS_RUNNING;
  }
  if (const auto* const capture = std::get_if<CaptureWait>(&i_task.wait)) {
    const OverlayScene* const scene = capture->slot < MIRROR_SLOT_MAX
                                          ? m_context.scenes.at(capture->slot)
                                          : nullptr;
    // A capture that is not the one that has the input has ended.
    return scene == nullptr || scene->hasEvent(capture->capture) ||
           !scene->capture() || scene->capture()->id != capture->capture;
  }
  return true;
}

bool TaskScheduler::isOver(const StreamWait& i_wait) {
  const DeviceStream& stream = *i_wait.stream;
  switch (i_wait.kind) {
    case STREAM_WAIT_OPEN:
      return stream.phase() != STREAM_PHASE_OPENING;
    case STREAM_WAIT_READ:
      return stream.waiting(i_wait.channel) > 0U ||
             stream.drained(i_wait.channel);
    case STREAM_WAIT_LINE:
      return stream.hasLine(i_wait.channel) || stream.drained(i_wait.channel);
    case STREAM_WAIT_WRITE:
      return stream.canWrite() || stream.phase() == STREAM_PHASE_ENDED;
    case STREAM_WAIT_EXACT:
      return stream.waiting(i_wait.channel) >= i_wait.count ||
             stream.phase() == STREAM_PHASE_ENDED;
    case STREAM_WAIT_END:
    case STREAM_WAIT_MAX:
      break;
  }
  return stream.phase() == STREAM_PHASE_ENDED;
}

std::string TaskScheduler::errorOf(lua_State* const i_thread,
                                   const int32_t i_status) const {
  // Nothing here takes memory of the state: the plugin stops after it.
  std::string message;
  if (i_status == LUA_ERRMEM) {
    message = std::format("the plugin used more than {} bytes of memory",
                          m_context.memoryLimit);
  } else if (lua_type(i_thread, -1) == LUA_TSTRING) {
    size_t size = 0U;
    const char* const text = lua_tolstring(i_thread, -1, &size);
    message.assign(text, size);
  } else {
    message = std::format("(error object is a {} value)",
                          luaL_typename(i_thread, -1));
  }
  message += "\nstack traceback:";
  lua_Debug debug{};
  for (int32_t level = 0;
       level < TRACE_LEVELS && lua_getstack(i_thread, level, &debug) != 0;
       ++level) {
    if (lua_getinfo(i_thread, "Sl", &debug) == 0) {
      break;
    }
    // short_src is an array: as a pointer, it ends at its first null.
    const char* const source = debug.short_src;
    if (debug.currentline > 0) {
      message += std::format("\n\t{}:{}:", source, debug.currentline);
    } else {
      message += std::format("\n\t{}:", source);
    }
  }
  return message;
}

}  // namespace iv::plugin
