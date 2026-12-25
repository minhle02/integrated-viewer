#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif

#include <array>
#include <cerrno>
#include <format>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "PollProcesses.h"
#include "iv/base/PathText.h"

#ifndef __APPLE__
extern "C" char** environ;
#endif

namespace iv::platform {
namespace {

char** environment() {
#ifdef __APPLE__
  return *_NSGetEnviron();
#else
  return environ;
#endif
}

base::Error systemError(const std::string& i_what, const int32_t i_code) {
  return {base::ERROR_CODE_IO,
          i_what + ": " + std::generic_category().message(i_code)};
}

// Flags of the system are signed ints: they are joined as unsigned.
int32_t joined(const int32_t i_flags, const int32_t i_more) {
  return static_cast<int32_t>(static_cast<uint32_t>(i_flags) |
                              static_cast<uint32_t>(i_more));
}

pid_t pidOf(const ChildProcess& i_child) {
  return static_cast<pid_t>(i_child.process);
}

// A socket pair whose ends close in a new program, unless they are given to
// it. Both ends close with this object, unless they are taken.
class SocketPair {
 public:
  std::expected<void, base::Error> make() {
#ifdef SOCK_CLOEXEC
    const int32_t type = SOCK_STREAM | SOCK_CLOEXEC;
#else
    const int32_t type = SOCK_STREAM;
#endif
    if (::socketpair(AF_UNIX, type, 0, m_ends.data()) != 0) {
      return std::unexpected(systemError("cannot make a socket pair", errno));
    }
#ifndef SOCK_CLOEXEC
    for (const int32_t end : m_ends) {
      ::fcntl(end, F_SETFD, FD_CLOEXEC);
    }
#endif
    return {};
  }
  SocketPair() = default;
  SocketPair(const SocketPair&) = delete;
  SocketPair& operator=(const SocketPair&) = delete;
  ~SocketPair() {
    for (const int32_t end : m_ends) {
      if (end >= 0) {
        ::close(end);
      }
    }
  }

  int32_t parent() const { return m_ends[0]; }
  int32_t child() const { return m_ends[1]; }
  int32_t takeParent() { return std::exchange(m_ends[0], -1); }

 private:
  std::array<int32_t, 2U> m_ends{-1, -1};
};

// What posix_spawn does for the child: the child's end as its input, output
// and errors, no other file of this program, and the signals as new.
class SpawnSettings {
 public:
  explicit SpawnSettings(const int32_t i_childEnd) {
    ::posix_spawn_file_actions_init(&m_actions);
    ::posix_spawn_file_actions_adddup2(&m_actions, i_childEnd, STDIN_FILENO);
    ::posix_spawn_file_actions_adddup2(&m_actions, i_childEnd, STDOUT_FILENO);
    ::posix_spawn_file_actions_adddup2(&m_actions, i_childEnd, STDERR_FILENO);
    ::posix_spawnattr_init(&m_attributes);
    sigset_t none;
    sigemptyset(&none);
    ::posix_spawnattr_setsigmask(&m_attributes, &none);
    // This program may ignore SIGPIPE; the child must not inherit that.
    sigset_t defaults;
    sigemptyset(&defaults);
    sigaddset(&defaults, SIGPIPE);
    ::posix_spawnattr_setsigdefault(&m_attributes, &defaults);
    int32_t flags = joined(POSIX_SPAWN_SETSIGMASK, POSIX_SPAWN_SETSIGDEF);
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    flags = joined(flags, POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif
    ::posix_spawnattr_setflags(&m_attributes, static_cast<int16_t>(flags));
  }
  SpawnSettings(const SpawnSettings&) = delete;
  SpawnSettings& operator=(const SpawnSettings&) = delete;
  ~SpawnSettings() {
    ::posix_spawnattr_destroy(&m_attributes);
    ::posix_spawn_file_actions_destroy(&m_actions);
  }

  const posix_spawn_file_actions_t* actions() const { return &m_actions; }
  const posix_spawnattr_t* attributes() const { return &m_attributes; }

 private:
  posix_spawn_file_actions_t m_actions{};
  posix_spawnattr_t m_attributes{};
};

}  // namespace

std::expected<ChildProcess, base::Error> PollProcesses::spawn(
    const ports::Process& i_process) {
  SocketPair pair;
  if (auto made = pair.make(); !made) {
    return std::unexpected(made.error());
  }
  const std::string program = base::PathText::utf8(i_process.program);
  std::vector<std::string> words;
  words.reserve(i_process.words.size() + 1U);
  words.push_back(program);
  words.insert(words.end(), i_process.words.begin(), i_process.words.end());
  std::vector<char*> arguments;
  arguments.reserve(words.size() + 1U);
  for (std::string& word : words) {
    arguments.push_back(word.data());
  }
  arguments.push_back(nullptr);

  const SpawnSettings settings(pair.child());
  pid_t child = 0;
  const int32_t failure =
      ::posix_spawn(&child, program.c_str(), settings.actions(),
                    settings.attributes(), arguments.data(), environment());
  if (failure != 0) {
    return std::unexpected(systemError(program, failure));
  }

  const int32_t parent = pair.parent();
  ::fcntl(parent, F_SETFL, joined(::fcntl(parent, F_GETFL, 0), O_NONBLOCK));
#ifdef SO_NOSIGPIPE
  // A write after the child ended gives an error instead of ending this app.
  const int32_t on = 1;
  ::setsockopt(parent, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
  ChildProcess out;
  out.process = child;
  out.socket = pair.takeParent();
  return out;
}

IoResult PollProcesses::read(const ChildProcess& i_child,
                             const std::span<std::byte> o_bytes) {
  return PollSockets::receive(i_child.socket, o_bytes);
}

IoResult PollProcesses::write(const ChildProcess& i_child,
                              const std::span<const std::byte> i_bytes) {
  return PollSockets::transmit(i_child.socket, i_bytes);
}

std::optional<ChildExit> PollProcesses::exited(const ChildProcess& i_child) {
  int32_t status = 0;
  const pid_t ended = ::waitpid(pidOf(i_child), &status, WNOHANG);
  if (ended == 0 || (ended < 0 && errno == EINTR)) {
    return std::nullopt;
  }
  if (ended < 0) {
    return ChildExit{std::nullopt,
                     systemError("cannot follow the process", errno)};
  }
  if (WIFEXITED(status)) {
    return ChildExit{WEXITSTATUS(status), std::nullopt};
  }
  if (WIFSIGNALED(status)) {
    return ChildExit{std::nullopt,
                     base::Error{base::ERROR_CODE_IO,
                                 std::format("the process ended on signal {}",
                                             WTERMSIG(status))}};
  }
  return std::nullopt;  // stopped or continued: it still runs
}

void PollProcesses::stop(const ChildProcess& i_child) {
  ::kill(pidOf(i_child), SIGTERM);
}

void PollProcesses::reap(const ChildProcess& i_child) {
  ::kill(pidOf(i_child), SIGKILL);
  int32_t status = 0;
  while (::waitpid(pidOf(i_child), &status, 0) < 0 && errno == EINTR) {
  }
}

void PollProcesses::closeIo(ChildProcess& o_child) {
  if (o_child.socket != NO_SOCKET) {
    PollSockets::close(o_child.socket);
    o_child.socket = NO_SOCKET;
  }
}

void PollProcesses::release(ChildProcess& o_child) { o_child.process = -1; }

}  // namespace iv::platform
