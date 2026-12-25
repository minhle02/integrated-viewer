#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"
#include "iv/platform/ProcessServerLauncher.h"

namespace iv::platform {
namespace {

base::Error startError(const std::string& i_why) {
  IV_LOG_ERROR("cannot start the adb server: {}", i_why);
  return {base::ERROR_CODE_IO, "cannot start the adb server: " + i_why};
}

base::Error systemError(const std::string& i_what, const DWORD i_code) {
  return startError(
      i_what + ": " +
      std::system_category().message(static_cast<int32_t>(i_code)));
}

// A handle that closes with its owner. Null and invalid both mean none.
class Handle {
 public:
  explicit Handle(const HANDLE i_value) : m_value(i_value) {}
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  Handle(Handle&&) = delete;
  Handle& operator=(Handle&&) = delete;
  ~Handle() {
    if (valid()) {
      ::CloseHandle(m_value);
    }
  }

  HANDLE value() const { return m_value; }
  bool valid() const {
    return m_value != nullptr && m_value != INVALID_HANDLE_VALUE;
  }

 private:
  HANDLE m_value;
};

// Opens NUL for one of the child's standard handles, inheritable, as
// /dev/null is on POSIX.
Handle openNul(const DWORD i_access) {
  SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  return Handle(::CreateFileW(L"NUL", i_access,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable,
                              OPEN_EXISTING, 0U, nullptr));
}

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
  // Quoted, since the install path may hold spaces. CreateProcessW writes into
  // this buffer, so it must not be shared or const.
  std::wstring command = L"\"" + m_adb->wstring() + L"\" start-server";

  const Handle nulIn = openNul(GENERIC_READ);
  const Handle nulOut = openNul(GENERIC_WRITE);
  if (!nulIn.valid() || !nulOut.valid()) {
    return std::unexpected(systemError("cannot open NUL", ::GetLastError()));
  }

  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = nulIn.value();
  startup.hStdOutput = nulOut.value();
  startup.hStdError = nulOut.value();

  PROCESS_INFORMATION created{};
  IV_LOG_DEBUG("starting process: {}", m_adb->string());
  // No window: adb would otherwise flash a console open for its server.
  const BOOL started =
      ::CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &startup, &created);
  if (!started) {
    return std::unexpected(systemError(m_adb->string(), ::GetLastError()));
  }
  const Handle process(created.hProcess);
  const Handle thread(created.hThread);

  const auto patience = static_cast<DWORD>(std::clamp<int64_t>(
      m_patience.count(), 0, std::numeric_limits<int32_t>::max()));
  const DWORD waited = ::WaitForSingleObject(process.value(), patience);
  if (waited == WAIT_TIMEOUT) {
    ::TerminateProcess(process.value(), 1U);
    ::WaitForSingleObject(process.value(), INFINITE);
    return std::unexpected(startError("adb start-server did not finish"));
  }
  if (waited != WAIT_OBJECT_0) {
    return std::unexpected(systemError("cannot wait for it", ::GetLastError()));
  }
  DWORD exitCode = 0U;
  if (::GetExitCodeProcess(process.value(), &exitCode) == 0 || exitCode != 0U) {
    return std::unexpected(startError("adb start-server failed"));
  }
  IV_LOG_DEBUG("adb start-server finished");
  return {};
}

}  // namespace iv::platform
