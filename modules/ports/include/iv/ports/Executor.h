#pragma once

#include <cstdint>
#include <memory>

namespace iv::ports {

// Which waiting task an Executor starts first: the lowest value.
enum TaskPriority : uint8_t {
  TASK_PRIORITY_VIDEO = 0,  // a picture that the screen waits for
  TASK_PRIORITY_HIGH,
  TASK_PRIORITY_NORMAL,
  TASK_PRIORITY_LOW,
  TASK_PRIORITY_MAX,
};

// One piece of work for an Executor.
class Task {
 public:
  virtual ~Task() = default;

  virtual TaskPriority priority() const = 0;

  // A task reports its own errors: one that escapes ends the program.
  virtual void run() noexcept = 0;
};

// Runs tasks, possibly on other threads.
class Executor {
 public:
  virtual ~Executor() = default;

  // Any thread may post, including a running task.
  virtual void post(std::unique_ptr<Task> i_task) = 0;
};

}  // namespace iv::ports
