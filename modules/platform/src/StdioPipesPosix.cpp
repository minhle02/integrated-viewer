#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <string>

#include "iv/platform/StdioPipes.h"

namespace iv::platform {
namespace {

base::Error failure(const std::string& i_what) {
  return {base::ERROR_CODE_IO, i_what + ": " + std::strerror(errno)};
}

// A copy of a descriptor that no program started from here inherits.
std::expected<int, base::Error> privateCopy(const int i_fd) {
  const int copy = ::fcntl(i_fd, F_DUPFD_CLOEXEC, 3);
  if (copy < 0) {
    return std::unexpected(failure("cannot keep a pipe"));
  }
  return copy;
}

}  // namespace

std::expected<std::unique_ptr<StdioPipes>, base::Error> StdioPipes::takeOver() {
  // A write to a closed pipe is then an error of the write.
  ::signal(SIGPIPE, SIG_IGN);

  const auto in = privateCopy(STDIN_FILENO);
  if (!in) {
    return std::unexpected(in.error());
  }
  const auto out = privateCopy(STDOUT_FILENO);
  if (!out) {
    ::close(*in);
    return std::unexpected(out.error());
  }
  const int none = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
  if (none < 0 || ::dup2(none, STDIN_FILENO) < 0 ||
      ::dup2(STDERR_FILENO, STDOUT_FILENO) < 0) {
    auto error = failure("cannot move stdin and stdout");
    ::close(*in);
    ::close(*out);
    if (none >= 0) {
      ::close(none);
    }
    return std::unexpected(std::move(error));
  }
  ::close(none);
  auto pipes = std::make_unique<StdioPipes>(StdioHandles{*in, *out});
  pipes->m_owns = true;
  if (!pipes->canCancel()) {
    return std::unexpected(failure("cannot make a pipe to wake a read"));
  }
  return pipes;
}

StdioPipes::StdioPipes(const StdioHandles i_handles) : m_handles(i_handles) {
  std::array<int, 2> wake{-1, -1};
  if (::pipe(wake.data()) == 0) {
    for (const int end : wake) {
      ::fcntl(end, F_SETFD, FD_CLOEXEC);
    }
    m_wakeRead = wake[0];
    m_wakeWrite = wake[1];
  }
}

StdioPipes::~StdioPipes() {
  if (m_wakeRead >= 0) {
    ::close(m_wakeRead);
    ::close(m_wakeWrite);
  }
  if (m_owns) {
    ::close(m_handles.in);
    ::close(m_handles.out);
  }
}

bool StdioPipes::canCancel() const { return m_wakeRead >= 0; }

void StdioPipes::cancel() {
  // One byte, once: the pipe stays readable, so every read after it wakes.
  if (m_wakeWrite >= 0 && !m_cancelled.exchange(true)) {
    const char byte = 0;
    // A full pipe is already readable, so a write that fails changes nothing.
    [[maybe_unused]] const ssize_t written = ::write(m_wakeWrite, &byte, 1);
  }
}

std::expected<size_t, base::Error> StdioPipes::read(
    const std::span<std::byte> o_buffer) {
  while (true) {
    if (m_wakeRead >= 0) {
      std::array<pollfd, 2> waiting{
          {{m_handles.in, POLLIN, 0}, {m_wakeRead, POLLIN, 0}}};
      if (::poll(waiting.data(), waiting.size(), -1) < 0) {
        if (errno == EINTR) {
          continue;
        }
        return std::unexpected(failure("cannot wait for the pipe"));
      }
      if ((static_cast<unsigned>(waiting[1].revents) &
           static_cast<unsigned>(POLLIN)) != 0U) {
        return size_t{0};  // cancelled
      }
    }
    const ssize_t got = ::read(m_handles.in, o_buffer.data(), o_buffer.size());
    if (got >= 0) {
      return static_cast<size_t>(got);
    }
    if (errno != EINTR) {
      return std::unexpected(failure("cannot read the pipe"));
    }
  }
}

std::expected<void, base::Error> StdioPipes::write(
    std::span<const std::byte> i_bytes) {
  while (!i_bytes.empty()) {
    const ssize_t put = ::write(m_handles.out, i_bytes.data(), i_bytes.size());
    if (put >= 0) {
      i_bytes = i_bytes.subspan(static_cast<size_t>(put));
    } else if (errno != EINTR) {
      return std::unexpected(failure("cannot write the pipe"));
    }
  }
  return {};
}

}  // namespace iv::platform
