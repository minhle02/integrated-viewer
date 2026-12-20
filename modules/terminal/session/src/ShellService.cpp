#include "iv/terminal/session/ShellService.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

#include "ShellSession.h"
#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"

namespace iv::terminal {
namespace {

constexpr size_t READ_SIZE = 16384U;
constexpr const char* TERM = "xterm-256color";
constexpr const char* FEATURE_SHELL_V2 = "shell_v2";
constexpr const char* NO_SHELL_V2 =
    "This device has no shell protocol 2 (Android 7 or later)";
constexpr const char* CONNECTION_ENDED = "The connection to the device ended";
constexpr const char* RESTARTING = "restarting";

}  // namespace

ShellService::ShellService(ports::ShellLink& i_link, Feed& i_feed,
                           std::function<void()> i_wake,
                           const ShellTimes& i_times)
    : m_link(i_link),
      m_feed(i_feed),
      m_wake(std::move(i_wake)),
      m_times(i_times) {}

ShellService::~ShellService() {
  std::shared_ptr<ShellSession> session;
  {
    const std::lock_guard lock(m_mutex);
    m_closing = true;
    session = m_session;
  }
  // The reader may wait for room in the feed: the feed ends that wait.
  m_feed.close();
  if (session) {
    session->cancel();
    session->join();
  }
  m_jobCv.notify_all();
  if (m_daemon.joinable()) {
    m_daemon.join();
  }
}

void ShellService::start(const ShellRequest& i_request) {
  IV_LOG_INFO("starting a shell on device {}", i_request.serial);
  const auto session = std::make_shared<ShellSession>(i_request);
  const std::lock_guard lock(m_mutex);
  const std::shared_ptr<ShellSession> before =
      std::exchange(m_session, session);
  if (before) {
    before->cancel();
  }
  // The new shell waits for the old one: this call does not.
  std::thread reader([this, session, before] {
    if (before) {
      before->join();
    }
    readerMain(session);
  });
  std::thread writer([this, session] { writerMain(session); });
  session->setThreads(std::move(reader), std::move(writer));
}

void ShellService::stop() {
  const std::lock_guard lock(m_mutex);
  if (m_session) {
    IV_LOG_INFO("stopping the shell");
    m_session->cancel();
  }
}

void ShellService::write(std::string i_bytes) {
  const std::lock_guard lock(m_mutex);
  if (m_session) {
    m_session->enqueue(i_bytes);
  }
}

void ShellService::resize(const uint16_t i_cols, const uint16_t i_rows) {
  const std::lock_guard lock(m_mutex);
  if (m_session) {
    m_session->enqueueSize(i_cols, i_rows);
  }
}

void ShellService::restartAdbd(const std::string& i_serial,
                               const ports::AdbdUser i_user,
                               const uint64_t i_ticket) {
  const std::lock_guard lock(m_mutex);
  if (m_closing) {
    return;
  }
  m_jobs.push_back({i_serial, i_user, i_ticket});
  if (!m_daemon.joinable()) {
    m_daemon = std::thread([this] { daemonMain(); });
  }
  m_jobCv.notify_all();
}

std::vector<ShellEvent> ShellService::drain() {
  const std::lock_guard lock(m_eventMutex);
  return std::exchange(m_events, {});
}

void ShellService::emit(ShellEvent i_event) {
  {
    const std::lock_guard lock(m_eventMutex);
    m_events.push_back(std::move(i_event));
  }
  m_wake();
}

bool ShellService::readUser(const std::string& i_serial, bool& o_isRoot) {
  auto source = m_link.run(i_serial, "id -u");
  if (!source) {
    return false;
  }
  const auto deadline = std::chrono::steady_clock::now() + m_times.user;
  std::vector<std::byte> buffer(64U);
  std::string text;
  while (true) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      return false;
    }
    const auto result = (*source)->read(buffer, left);
    if (!result) {
      return false;
    }
    if (result->state == base::READ_STATE_END) {
      break;
    }
    for (size_t index = 0U; index < result->size; ++index) {
      text.push_back(static_cast<char>(buffer[index]));
    }
  }
  const size_t digits = text.find_first_not_of("0123456789");
  if (digits == 0U || text.empty()) {
    return false;
  }
  o_isRoot = text.substr(0U, digits) == "0";
  return true;
}

void ShellService::readerMain(const std::shared_ptr<ShellSession>& i_session) {
  const ShellRequest& request = i_session->request();
  Ended end;
  end.ticket = request.ticket;
  const auto finish = [&] {
    i_session->setChannel(nullptr);
    i_session->finish();
    emit(end);
  };
  if (i_session->cancelled()) {
    finish();
    return;
  }

  const auto features = m_link.features(request.serial);
  if (!features) {
    end.error = features.error();
    finish();
    return;
  }
  if (!features->contains(FEATURE_SHELL_V2)) {
    end.error = base::Error{base::ERROR_CODE_NOT_FOUND, NO_SHELL_V2};
    finish();
    return;
  }
  if (i_session->cancelled()) {
    finish();
    return;
  }

  ports::ShellSpec spec;
  spec.term = TERM;
  spec.cols = request.cols;
  spec.rows = request.rows;
  auto opened = m_link.openShell(request.serial, spec);
  if (!opened) {
    end.error = opened.error();
    finish();
    return;
  }
  const std::shared_ptr<ports::ShellChannel> channel = std::move(*opened);
  i_session->setChannel(channel);
  emit(Started{request.ticket});

  bool isRoot = false;
  if (readUser(request.serial, isRoot)) {
    emit(UserKnown{request.ticket, isRoot});
  }

  std::vector<std::byte> buffer(READ_SIZE);
  while (true) {
    const ports::ShellRead read = channel->read(buffer, m_times.readPoll);
    if (read.size > 0U) {
      const PushResult pushed =
          m_feed.push(request.ticket, std::span(buffer).first(read.size));
      if (!pushed.accepted) {
        break;  // a newer shell cleared the feed, or the service ends
      }
      if (pushed.wasEmpty) {
        m_wake();
      }
      continue;
    }
    if (read.timedOut) {
      if (i_session->cancelled()) {
        break;
      }
      continue;
    }
    if (read.ended) {
      if (read.exitCode) {
        end.exitCode = read.exitCode;
      } else if (!i_session->cancelled()) {
        end.error = read.error
                        ? *read.error
                        : base::Error{base::ERROR_CODE_IO, CONNECTION_ENDED};
      }
      break;
    }
  }
  channel->cancel();
  finish();
}

void ShellService::writerMain(const std::shared_ptr<ShellSession>& i_session) {
  ShellSession::Work work;
  while (i_session->waitWork(m_times.resizeGap, work)) {
    if (!work.bytes.empty()) {
      const auto written = work.channel->write(
          std::as_bytes(std::span(work.bytes)), m_times.write);
      if (!written) {
        IV_LOG_WARNING("cannot write to the shell: {}",
                       written.error().message);
      }
    }
    if (work.size) {
      const auto sized =
          work.channel->resize(work.size->first, work.size->second);
      if (!sized) {
        IV_LOG_WARNING("cannot size the shell: {}", sized.error().message);
      }
    }
    work = {};
  }
}

void ShellService::daemonMain() {
  std::unique_lock lock(m_mutex);
  while (true) {
    m_jobCv.wait(lock, [this] { return m_closing || !m_jobs.empty(); });
    if (m_closing) {
      return;
    }
    const Job job = m_jobs.front();
    m_jobs.pop_front();
    lock.unlock();
    runJob(job);
    lock.lock();
  }
}

void ShellService::runJob(const Job& i_job) {
  const auto closing = [this] {
    const std::lock_guard lock(m_mutex);
    return m_closing;
  };
  const auto fail = [&](const base::Error& i_error) {
    emit(AdbdBack{i_job.ticket, i_error});
  };
  const auto answer = m_link.restartAdbd(i_job.serial, i_job.user);
  if (!answer) {
    fail(answer.error());
    return;
  }
  const bool restarting = answer->starts_with(RESTARTING);
  emit(AdbdAnswer{i_job.ticket, *answer, restarting});
  if (!restarting) {
    return;
  }
  // The device goes. If it does not, the daemon did not restart: go on.
  const auto gone = m_link.waitForDisconnect(i_job.serial, m_times.disconnect);
  if (!gone) {
    fail(gone.error());
    return;
  }
  // Then it comes back.
  const auto deadline = std::chrono::steady_clock::now() + m_times.back;
  while (!closing()) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      fail(base::Error{base::ERROR_CODE_IO,
                       "The device did not come back after the restart"});
      return;
    }
    const auto back =
        m_link.waitForDevice(i_job.serial, std::min(left, m_times.backSlice));
    if (!back) {
      fail(back.error());
      return;
    }
    if (*back) {
      emit(AdbdBack{i_job.ticket, std::nullopt});
      return;
    }
  }
}

}  // namespace iv::terminal
