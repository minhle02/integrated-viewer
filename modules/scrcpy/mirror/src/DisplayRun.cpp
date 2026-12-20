#include "DisplayRun.h"

#include <chrono>
#include <exception>
#include <random>
#include <utility>
#include <vector>

#include "ServerLog.h"
#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/core/ServerArgs.h"

namespace iv::scrcpy {
namespace {

// A failure that nothing can report: the thread is the last place to say it.
[[noreturn]] void dieOf(const char* const i_thread,
                        const std::exception& i_failure) {
  IV_LOG_FATAL("unrecoverable failure in the {} thread: {}", i_thread,
               i_failure.what());
  std::terminate();
}

constexpr size_t READ_SIZE = size_t{16} << 10U;
constexpr std::chrono::milliseconds READ_WAIT{200};

}  // namespace

DisplayRun::DisplayRun(const MirrorContext& i_context, std::string i_serial,
                       const uint64_t i_ticket,
                       std::unique_ptr<DisplayRun> i_before)
    : m_context(i_context),
      m_serial(std::move(i_serial)),
      m_ticket(i_ticket),
      m_before(std::move(i_before)) {
  if (m_before) {
    m_before->cancel();
  }
  m_thread = std::jthread([this] {
    try {
      DisplaysListed listed;
      listed.ticket = m_ticket;
      listed.error = work(listed.displays);
      m_context.emit(std::move(listed));
    } catch (const std::exception& failure) {
      dieOf("display", failure);
    }
  });
}

DisplayRun::~DisplayRun() { cancel(); }

void DisplayRun::cancel() {
  std::shared_ptr<ports::LiveSource> shell;
  {
    const std::lock_guard lock(m_mutex);
    m_cancelled = true;
    shell = m_shell;
  }
  if (shell) {
    shell->cancel();
  }
}

bool DisplayRun::isCancelled() {
  const std::lock_guard lock(m_mutex);
  return m_cancelled;
}

std::optional<base::Error> DisplayRun::work(std::vector<Display>& o_displays) {
  m_before.reset();
  if (isCancelled()) {
    return base::Error{base::ERROR_CODE_IO, "the listing was cancelled"};
  }
  if (!m_context.isPushed(m_serial)) {
    const auto pushed = m_context.link->push(
        m_serial, *m_context.server, std::string(ServerArgs::REMOTE_PATH));
    if (!pushed) {
      return pushed.error();
    }
    m_context.setPushed(m_serial);
  }
  std::random_device random;
  auto shell = m_context.link->run(
      m_serial, ServerArgs::listDisplays(random() & 0x7FFFFFFFU));
  if (!shell) {
    return shell.error();
  }
  const std::shared_ptr<ports::LiveSource> shared = std::move(*shell);
  {
    const std::lock_guard lock(m_mutex);
    m_shell = shared;
    if (m_cancelled) {
      shared->cancel();
    }
  }
  ServerLog log;
  std::vector<std::byte> buffer(READ_SIZE);
  const auto limit =
      std::chrono::steady_clock::now() + m_context.times.listLimit;
  while (!isCancelled()) {
    const auto result = shared->read(buffer, READ_WAIT);
    if (!result || result->state == base::READ_STATE_END) {
      break;
    }
    if (result->state == base::READ_STATE_DATA) {
      log.add(std::span<const std::byte>(buffer).first(result->size));
    }
    if (std::chrono::steady_clock::now() >= limit) {
      return base::Error{base::ERROR_CODE_IO,
                         "the device did not list its displays in time"};
    }
  }
  log.finish();
  if (isCancelled()) {
    return base::Error{base::ERROR_CODE_IO, "the listing was cancelled"};
  }
  o_displays = log.displays();
  if (o_displays.empty()) {
    return base::Error{base::ERROR_CODE_IO,
                       log.reason().value_or("the device lists no displays")};
  }
  return std::nullopt;
}

}  // namespace iv::scrcpy
