#include "ShellRun.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <span>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"

namespace iv::scrcpy {
namespace {

constexpr size_t READ_SIZE = size_t{16} << 10U;
constexpr std::chrono::milliseconds READ_WAIT{200};
// The most of the output of a command that is kept for an answer.
constexpr size_t MOST_ANSWER = size_t{64} << 10U;

}  // namespace

ShellRun::ShellRun(const MirrorContext& i_context) : m_context(i_context) {
  m_thread = std::jthread([this](const std::stop_token i_stop) {
    try {
      loop(i_stop);
    } catch (const std::exception& failure) {
      IV_LOG_FATAL("unrecoverable failure in the shell thread: {}",
                   failure.what());
      std::terminate();
    }
  });
}

ShellRun::~ShellRun() {
  std::shared_ptr<ports::LiveSource> running;
  {
    const std::lock_guard lock(m_mutex);
    m_cancelled = true;
    m_queue.clear();
    running = m_running;
  }
  if (running) {
    running->cancel();
  }
  m_thread.request_stop();
  m_changed.notify_all();
  // The jthread waits for the thread when it is destroyed.
}

void ShellRun::enqueue(std::string i_serial, std::string i_command) {
  {
    const std::lock_guard lock(m_mutex);
    m_queue.push_back(
        {std::move(i_serial), std::move(i_command), false, 0U, {}});
  }
  m_changed.notify_all();
}

void ShellRun::enqueueExec(std::string i_serial, std::string i_command,
                           const uint64_t i_ticket,
                           const std::chrono::milliseconds i_time) {
  {
    const std::lock_guard lock(m_mutex);
    m_queue.push_back(
        {std::move(i_serial), std::move(i_command), true, i_ticket, i_time});
  }
  m_changed.notify_all();
}

bool ShellRun::isCancelled() {
  const std::lock_guard lock(m_mutex);
  return m_cancelled;
}

void ShellRun::loop(const std::stop_token& i_stop) {
  while (true) {
    Command command;
    {
      std::unique_lock lock(m_mutex);
      if (!m_changed.wait(lock, i_stop, [this] { return !m_queue.empty(); })) {
        return;
      }
      command = std::move(m_queue.front());
      m_queue.pop_front();
    }
    runOne(command);
  }
}

void ShellRun::runOne(const Command& i_command) {
  IV_LOG_INFO("shell on device {}: {}", i_command.serial, i_command.text);
  const auto begin = std::chrono::steady_clock::now();
  const auto limit =
      begin + (i_command.reads ? i_command.time : m_context.times.shellLimit);
  const auto answer = [this, &i_command](const ShellStatus i_status,
                                         std::string i_output) {
    if (i_command.reads && !isCancelled()) {
      m_context.emit(ShellDone{i_command.ticket, i_status, std::move(i_output)});
    }
  };
  auto started = m_context.link->run(i_command.serial, i_command.text);
  if (!started) {
    IV_LOG_ERROR("shell command failed to start: {}", started.error().message);
    answer(SHELL_STATUS_FAILED, {});
    return;
  }
  const std::shared_ptr<ports::LiveSource> source = std::move(*started);
  {
    const std::lock_guard lock(m_mutex);
    m_running = source;
    if (m_cancelled) {
      source->cancel();
    }
  }
  ShellStatus status = SHELL_STATUS_OK;
  std::string output;
  std::vector<std::byte> buffer(READ_SIZE);
  while (!isCancelled()) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        limit - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      IV_LOG_ERROR("shell command did not end in time: {}", i_command.text);
      status = SHELL_STATUS_TIMEOUT;
      break;
    }
    const auto result = source->read(buffer, std::min(READ_WAIT, left));
    if (!result) {
      status = SHELL_STATUS_FAILED;
      break;
    }
    if (result->state == base::READ_STATE_END) {
      break;
    }
    if (result->state == base::READ_STATE_DATA) {
      for (const std::byte byte :
           std::span<const std::byte>(buffer).first(result->size)) {
        output.push_back(static_cast<char>(byte));
      }
    }
    if (i_command.reads && output.size() >= MOST_ANSWER) {
      output.resize(MOST_ANSWER);  // the rest is not wanted
      break;
    }
  }
  {
    const std::lock_guard lock(m_mutex);
    m_running.reset();
  }
  source->cancel();
  if (i_command.reads) {
    answer(status, status == SHELL_STATUS_OK ? std::move(output)
                                             : std::string());
    return;
  }
  if (!output.empty()) {
    IV_LOG_INFO("shell output: {}", output);
  }
}

}  // namespace iv::scrcpy
