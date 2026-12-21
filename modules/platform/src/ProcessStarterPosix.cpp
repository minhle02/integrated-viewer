#include <fcntl.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif

#include <algorithm>
#include <format>
#include <system_error>

#include "iv/base/Log.h"
#include "iv/platform/ProcessStarter.h"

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

// Whether the child has ended, and is reaped now.
bool ended(const int64_t i_child) {
  int32_t status = 0;
  const pid_t found = ::waitpid(static_cast<pid_t>(i_child), &status, WNOHANG);
  return found != 0;  // its own pid, or an error: it is gone either way
}

}  // namespace

ProcessStarter::~ProcessStarter() {
  // The children run on. Those that ended are reaped; the others are left to
  // the system, which reaps them once this program ends.
  std::erase_if(m_children, ended);
}

std::expected<void, base::Error> ProcessStarter::start(
    const std::filesystem::path& i_program,
    const std::vector<std::string>& i_arguments) {
  std::erase_if(m_children, ended);
  std::string program = i_program.string();
  std::vector<std::string> words{program};
  words.insert(words.end(), i_arguments.begin(), i_arguments.end());
  std::vector<char*> arguments;
  arguments.reserve(words.size() + 1U);
  for (std::string& word : words) {
    arguments.push_back(word.data());
  }
  arguments.push_back(nullptr);

  posix_spawn_file_actions_t actions{};
  ::posix_spawn_file_actions_init(&actions);
  ::posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null",
                                     O_RDONLY, 0);
  posix_spawnattr_t attributes{};
  ::posix_spawnattr_init(&attributes);
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
  // Only the standard files go to the child. Elsewhere the files of this
  // program are opened with O_CLOEXEC.
  ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif
  pid_t child = 0;
  IV_LOG_INFO("starting process: {}", program);
  const int32_t failure =
      ::posix_spawn(&child, program.c_str(), &actions, &attributes,
                    arguments.data(), environment());
  ::posix_spawnattr_destroy(&attributes);
  ::posix_spawn_file_actions_destroy(&actions);
  if (failure != 0) {
    const std::string why =
        std::format("cannot start {}: {}", program,
                    std::generic_category().message(failure));
    IV_LOG_ERROR("{}", why);
    return std::unexpected(base::Error{base::ERROR_CODE_IO, why});
  }
  m_children.push_back(child);
  return {};
}

}  // namespace iv::platform
