#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif

#include <array>
#include <cerrno>
#include <cstdint>
#include <format>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "iv/base/Log.h"
#include "iv/platform/ProcessServerLauncher.h"

#ifndef __APPLE__
extern "C" char** environ;
#endif

namespace iv::platform {
namespace {

constexpr std::chrono::milliseconds CHECK_EVERY{20};

char** environment() {
#ifdef __APPLE__
  return *_NSGetEnviron();
#else
  return environ;
#endif
}

base::Error startError(const std::string& i_why) {
  IV_LOG_ERROR("cannot start the adb server: {}", i_why);
  return {base::ERROR_CODE_IO, "cannot start the adb server: " + i_why};
}

// What posix_spawn should do with the new process's files: send them all to
// nowhere, and keep none of this program's others open. The server that adb
// leaves behind would otherwise hold them for as long as it runs.
class SpawnSettings {
 public:
  SpawnSettings() {
    ::posix_spawn_file_actions_init(&m_actions);
    ::posix_spawn_file_actions_addopen(&m_actions, STDIN_FILENO, "/dev/null",
                                       O_RDONLY, 0);
    ::posix_spawn_file_actions_addopen(&m_actions, STDOUT_FILENO, "/dev/null",
                                       O_WRONLY, 0);
    ::posix_spawn_file_actions_addopen(&m_actions, STDERR_FILENO, "/dev/null",
                                       O_WRONLY, 0);
    ::posix_spawnattr_init(&m_attributes);
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    ::posix_spawnattr_setflags(&m_attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif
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

ProcessServerLauncher::ProcessServerLauncher(
    std::optional<std::filesystem::path> i_adb,
    const std::chrono::milliseconds i_patience)
    : m_adb(std::move(i_adb)), m_patience(i_patience) {}

std::optional<ports::Process> ProcessServerLauncher::startCommand() const {
  if (!m_adb) {
    return std::nullopt;
  }
  return ports::Process{*m_adb, {"start-server"}};
}

std::expected<void, base::Error> ProcessServerLauncher::startServer() {
  if (!m_adb) {
    return std::unexpected(startError("the adb program was not found"));
  }
  std::string program = m_adb->string();
  std::string command = "start-server";
  const std::array<char*, 3U> arguments{program.data(), command.data(),
                                        nullptr};
  const SpawnSettings settings;
  pid_t child = 0;
  IV_LOG_DEBUG("starting process: {}", program);
  const int32_t failure =
      ::posix_spawn(&child, program.c_str(), settings.actions(),
                    settings.attributes(), arguments.data(), environment());
  if (failure != 0) {
    return std::unexpected(startError(std::format(
        "{}: {}", program, std::generic_category().message(failure))));
  }

  const auto deadline = std::chrono::steady_clock::now() + m_patience;
  int32_t status = 0;
  while (true) {
    const pid_t ended = ::waitpid(child, &status, WNOHANG);
    if (ended == child) {
      break;
    }
    if (ended < 0 && errno != EINTR) {
      return std::unexpected(
          startError(std::generic_category().message(errno)));
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      ::kill(child, SIGKILL);
      ::waitpid(child, &status, 0);
      return std::unexpected(startError("adb start-server did not finish"));
    }
    std::this_thread::sleep_for(CHECK_EVERY);
  }
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    return std::unexpected(startError("adb start-server failed"));
  }
  IV_LOG_DEBUG("adb start-server finished");
  return {};
}

}  // namespace iv::platform
