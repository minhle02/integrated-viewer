#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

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
  return pipes;
}

StdioPipes::StdioPipes(const StdioHandles i_handles) : m_handles(i_handles) {}

StdioPipes::~StdioPipes() {
  if (m_owns) {
    ::close(m_handles.in);
    ::close(m_handles.out);
  }
}

std::expected<size_t, base::Error> StdioPipes::read(
    const std::span<std::byte> o_buffer) {
  while (true) {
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
