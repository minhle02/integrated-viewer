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

#include <algorithm>
#include <array>
#include <cerrno>
#include <format>
#include <string>
#include <string_view>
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

// The folder where the child starts. macOS 26 gave the call a new name.
void addFolder(posix_spawn_file_actions_t* const o_actions,
               const char* const i_folder) {
#if defined(__MAC_OS_X_VERSION_MIN_REQUIRED) && \
    __MAC_OS_X_VERSION_MIN_REQUIRED >= 260000
  ::posix_spawn_file_actions_addchdir(o_actions, i_folder);
#else
  ::posix_spawn_file_actions_addchdir_np(o_actions, i_folder);
#endif
}

// What posix_spawn does for the child: the child's end as its input, output
// and errors (or i_errorEnd as its errors), no other file of this program, and
// the signals as new. With a folder, it starts there. With i_group, it is the
// first of a new process group.
class SpawnSettings {
 public:
  SpawnSettings(const int32_t i_childEnd, const int32_t i_errorEnd,
                const std::string& i_folder, const bool i_group) {
    ::posix_spawn_file_actions_init(&m_actions);
    ::posix_spawn_file_actions_adddup2(&m_actions, i_childEnd, STDIN_FILENO);
    ::posix_spawn_file_actions_adddup2(&m_actions, i_childEnd, STDOUT_FILENO);
    ::posix_spawn_file_actions_adddup2(
        &m_actions, i_errorEnd >= 0 ? i_errorEnd : i_childEnd, STDERR_FILENO);
    if (!i_folder.empty()) {
      addFolder(&m_actions, i_folder.c_str());
    }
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
    if (i_group) {
      ::posix_spawnattr_setpgroup(&m_attributes, 0);
      flags = joined(flags, POSIX_SPAWN_SETPGROUP);
    }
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

// The environment of this program, with i_more on top: a pair replaces a
// value of the same name.
std::vector<std::string> environmentWith(
    const std::vector<std::pair<std::string, std::string>>& i_more) {
  std::vector<std::string> out;
  for (const char* const* entry = environment(); *entry != nullptr; ++entry) {
    const std::string_view text(*entry);
    const std::string_view name = text.substr(0U, text.find('='));
    const bool replaced = std::ranges::any_of(
        i_more, [name](const auto& i_pair) { return i_pair.first == name; });
    if (!replaced) {
      out.emplace_back(text);
    }
  }
  for (const auto& [name, value] : i_more) {
    std::string entry = name;
    entry += '=';
    entry += value;
    out.push_back(std::move(entry));
  }
  return out;
}

// Pointers to each text, and a null at the end, as exec takes them.
std::vector<char*> pointersOf(std::vector<std::string>& o_texts) {
  std::vector<char*> out;
  out.reserve(o_texts.size() + 1U);
  for (std::string& text : o_texts) {
    out.push_back(text.data());
  }
  out.push_back(nullptr);
  return out;
}

// The parent's end of a socket: it does not wait, and a write after the child
// ended gives an error instead of ending this app.
void keepInParent(const int32_t i_end) {
  ::fcntl(i_end, F_SETFL, joined(::fcntl(i_end, F_GETFL, 0), O_NONBLOCK));
#ifdef SO_NOSIGPIPE
  const int32_t on = 1;
  ::setsockopt(i_end, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
}

// Sends a signal to the child, or to its group.
void sendSignal(const ChildProcess& i_child, const int32_t i_signal) {
  if (i_child.group) {
    ::killpg(pidOf(i_child), i_signal);
  } else {
    ::kill(pidOf(i_child), i_signal);
  }
}

}  // namespace

std::expected<ChildProcess, base::Error> PollProcesses::spawn(
    const ports::Process& i_process) {
  SocketPair pair;
  if (auto made = pair.make(); !made) {
    return std::unexpected(made.error());
  }
  SocketPair errors;
  if (i_process.separateErrors) {
    if (auto made = errors.make(); !made) {
      return std::unexpected(made.error());
    }
  }
  const std::string program = base::PathText::utf8(i_process.program);
  std::vector<std::string> words;
  words.reserve(i_process.words.size() + 1U);
  words.push_back(program);
  words.insert(words.end(), i_process.words.begin(), i_process.words.end());
  std::vector<char*> arguments = pointersOf(words);
  std::vector<std::string> variables;
  std::vector<char*> variablePointers;
  if (!i_process.environment.empty()) {
    variables = environmentWith(i_process.environment);
    variablePointers = pointersOf(variables);
  }

  const SpawnSettings settings(
      pair.child(), i_process.separateErrors ? errors.child() : -1,
      base::PathText::utf8(i_process.folder), i_process.ownGroup);
  pid_t child = 0;
  const int32_t failure = ::posix_spawn(
      &child, program.c_str(), settings.actions(), settings.attributes(),
      arguments.data(),
      variablePointers.empty() ? environment() : variablePointers.data());
  if (failure != 0) {
    return std::unexpected(systemError(program, failure));
  }

  keepInParent(pair.parent());
  ChildProcess out;
  out.process = child;
  out.socket = pair.takeParent();
  out.group = i_process.ownGroup;
  if (i_process.separateErrors) {
    keepInParent(errors.parent());
    out.errors = errors.takeParent();
  }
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

IoResult PollProcesses::readErrors(const ChildProcess& i_child,
                                   const std::span<std::byte> o_bytes) {
  return PollSockets::receive(i_child.errors, o_bytes);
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
  sendSignal(i_child, SIGTERM);
}

void PollProcesses::reap(const ChildProcess& i_child) {
  sendSignal(i_child, SIGKILL);
  int32_t status = 0;
  while (::waitpid(pidOf(i_child), &status, 0) < 0 && errno == EINTR) {
  }
}

void PollProcesses::closeInput(ChildProcess& o_child) {
  if (o_child.socket != NO_SOCKET) {
    ::shutdown(static_cast<int32_t>(o_child.socket), SHUT_WR);
  }
}

void PollProcesses::closeIo(ChildProcess& o_child) {
  for (SocketHandle* const end : {&o_child.socket, &o_child.errors}) {
    if (*end != NO_SOCKET) {
      PollSockets::close(*end);
      *end = NO_SOCKET;
    }
  }
}

void PollProcesses::release(ChildProcess& o_child) { o_child.process = -1; }

}  // namespace iv::platform
