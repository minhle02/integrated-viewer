#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "PollProcesses.h"
#include "iv/base/PathText.h"

namespace iv::platform {
namespace {

base::Error systemError(const std::string& i_what, const DWORD i_code) {
  return {base::ERROR_CODE_IO,
          i_what + ": " +
              std::system_category().message(static_cast<int32_t>(i_code))};
}

int64_t numberOf(const HANDLE i_handle) {
  return static_cast<int64_t>(reinterpret_cast<intptr_t>(i_handle));
}

HANDLE handleOf(const int64_t i_number) {
  return reinterpret_cast<HANDLE>(static_cast<intptr_t>(i_number));
}

bool isHandle(const int64_t i_number) {
  return i_number != -1 && i_number != 0;
}

void closeNumber(int64_t& o_number) {
  if (isHandle(o_number)) {
    ::CloseHandle(handleOf(o_number));
  }
  o_number = -1;
}

// One word of a command line, as CommandLineToArgvW reads it back: quoted,
// with the backslashes before a quote doubled. The same as in
// ProcessStarterWindows.cpp.
std::wstring quoted(const std::wstring& i_word) {
  std::wstring out = L"\"";
  size_t slashes = 0U;
  for (const wchar_t letter : i_word) {
    if (letter == L'\\') {
      ++slashes;
      continue;
    }
    if (letter == L'"') {
      out.append(slashes * 2U + 1U, L'\\');
    } else {
      out.append(slashes, L'\\');
    }
    slashes = 0U;
    out.push_back(letter);
  }
  out.append(slashes * 2U, L'\\');
  out.push_back(L'"');
  return out;
}

// The handles of one anonymous pipe, closed with this object unless taken.
class Pipe {
 public:
  Pipe() = default;
  Pipe(const Pipe&) = delete;
  Pipe& operator=(const Pipe&) = delete;
  ~Pipe() {
    closeNumber(m_reader);
    closeNumber(m_writer);
  }

  // Both ends can be inherited at first.
  bool make() {
    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE reader = nullptr;
    HANDLE writer = nullptr;
    if (::CreatePipe(&reader, &writer, &inheritable, 0U) == 0) {
      return false;
    }
    m_reader = numberOf(reader);
    m_writer = numberOf(writer);
    return true;
  }

  HANDLE reader() const { return handleOf(m_reader); }
  HANDLE writer() const { return handleOf(m_writer); }
  int64_t takeReader() { return std::exchange(m_reader, -1); }
  int64_t takeWriter() { return std::exchange(m_writer, -1); }

 private:
  int64_t m_reader = -1;
  int64_t m_writer = -1;
};

// The parent's end: not inherited, and it does not wait.
bool keepInParent(const HANDLE i_end) {
  DWORD mode = PIPE_NOWAIT;
  return ::SetHandleInformation(i_end, HANDLE_FLAG_INHERIT, 0U) != 0 &&
         ::SetNamedPipeHandleState(i_end, &mode, nullptr, nullptr) != 0;
}

// The handles that a child inherits: only these, not every inheritable handle
// of this program. Without the list, a child also took the handles that this
// program inherited (the pipes of a test runner, say) and the pipes of other
// children, and gave them to what it started: an adb server that outlives it
// held them open, so their readers never saw the end.
class InheritedHandles {
 public:
  InheritedHandles() = default;
  InheritedHandles(const InheritedHandles&) = delete;
  InheritedHandles& operator=(const InheritedHandles&) = delete;
  ~InheritedHandles() {
    if (m_made) {
      ::DeleteProcThreadAttributeList(list());
    }
  }

  // i_handles: each one once, and each one inheritable. They must outlive
  // the start of the child.
  bool make(const std::array<HANDLE, 2>& i_handles) {
    m_handles = i_handles;
    SIZE_T size = 0U;
    // Fails, and gives the size that the list needs.
    static_cast<void>(
        ::InitializeProcThreadAttributeList(nullptr, 1U, 0U, &size));
    m_buffer.resize(size);
    if (::InitializeProcThreadAttributeList(list(), 1U, 0U, &size) == 0) {
      return false;
    }
    m_made = true;
    return ::UpdateProcThreadAttribute(
               list(), 0U, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, m_handles.data(),
               sizeof(m_handles), nullptr, nullptr) != 0;
  }

  LPPROC_THREAD_ATTRIBUTE_LIST list() {
    return reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(m_buffer.data());
  }

 private:
  std::array<HANDLE, 2> m_handles{};
  std::vector<std::byte> m_buffer;
  bool m_made = false;
};

DWORD sizeOf(const size_t i_size) {
  return static_cast<DWORD>(
      std::min<size_t>(i_size, std::numeric_limits<DWORD>::max()));
}

}  // namespace

std::expected<ChildProcess, base::Error> PollProcesses::spawn(
    const ports::Process& i_process) {
  Pipe input;
  Pipe output;
  if (!input.make() || !output.make()) {
    return std::unexpected(systemError("cannot make a pipe", ::GetLastError()));
  }
  if (!keepInParent(input.writer()) || !keepInParent(output.reader())) {
    return std::unexpected(
        systemError("cannot set up a pipe", ::GetLastError()));
  }

  // CreateProcessW writes into this buffer, so it must not be const.
  std::wstring command = quoted(i_process.program.wstring());
  for (const std::string& word : i_process.words) {
    command += L' ';
    command += quoted(base::PathText::fromUtf8(word).wstring());
  }
  InheritedHandles inherited;
  if (!inherited.make({input.reader(), output.writer()})) {
    return std::unexpected(
        systemError("cannot list the handles of a child", ::GetLastError()));
  }
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = input.reader();
  startup.StartupInfo.hStdOutput = output.writer();
  startup.StartupInfo.hStdError = output.writer();
  startup.lpAttributeList = inherited.list();
  PROCESS_INFORMATION created{};
  // No window: a console program would otherwise flash one open.
  if (::CreateProcessW(i_process.program.c_str(), command.data(), nullptr,
                       nullptr, TRUE,
                       CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                       nullptr, &startup.StartupInfo, &created) == 0) {
    return std::unexpected(
        systemError(base::PathText::utf8(i_process.program), ::GetLastError()));
  }
  ::CloseHandle(created.hThread);

  ChildProcess out;
  out.process = numberOf(created.hProcess);
  out.input = input.takeWriter();
  out.output = output.takeReader();
  // The child's ends close with the pipes: the child has its own copies.
  return out;
}

IoResult PollProcesses::read(const ChildProcess& i_child,
                             const std::span<std::byte> o_bytes) {
  DWORD got = 0U;
  if (::ReadFile(handleOf(i_child.output), o_bytes.data(),
                 sizeOf(o_bytes.size()), &got, nullptr) != 0) {
    if (got == 0U) {
      return IoResult{IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
    }
    return IoResult{IO_STATUS_DONE, got, std::nullopt};
  }
  const DWORD code = ::GetLastError();
  if (code == ERROR_NO_DATA) {
    return IoResult{IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
  }
  if (code == ERROR_BROKEN_PIPE) {
    return IoResult{IO_STATUS_ENDED, 0U, std::nullopt};
  }
  return IoResult{IO_STATUS_FAILED, 0U,
                  systemError("cannot read from the process", code)};
}

IoResult PollProcesses::write(const ChildProcess& i_child,
                              const std::span<const std::byte> i_bytes) {
  DWORD put = 0U;
  if (::WriteFile(handleOf(i_child.input), i_bytes.data(),
                  sizeOf(i_bytes.size()), &put, nullptr) != 0) {
    if (put == 0U && !i_bytes.empty()) {
      return IoResult{IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
    }
    return IoResult{IO_STATUS_DONE, put, std::nullopt};
  }
  return IoResult{IO_STATUS_FAILED, 0U,
                  systemError("cannot write to the process", ::GetLastError())};
}

std::optional<ChildExit> PollProcesses::exited(const ChildProcess& i_child) {
  const HANDLE process = handleOf(i_child.process);
  const DWORD waited = ::WaitForSingleObject(process, 0U);
  if (waited == WAIT_TIMEOUT) {
    return std::nullopt;
  }
  DWORD code = 0U;
  if (waited != WAIT_OBJECT_0 || ::GetExitCodeProcess(process, &code) == 0) {
    return ChildExit{std::nullopt, systemError("cannot follow the process",
                                               ::GetLastError())};
  }
  return ChildExit{static_cast<int32_t>(code), std::nullopt};
}

void PollProcesses::stop(const ChildProcess& i_child) {
  ::TerminateProcess(handleOf(i_child.process), 1U);
}

void PollProcesses::reap(const ChildProcess& i_child) {
  const HANDLE process = handleOf(i_child.process);
  ::TerminateProcess(process, 1U);
  ::WaitForSingleObject(process, INFINITE);
}

void PollProcesses::closeIo(ChildProcess& o_child) {
  closeNumber(o_child.input);
  closeNumber(o_child.output);
}

void PollProcesses::release(ChildProcess& o_child) {
  closeNumber(o_child.process);
}

}  // namespace iv::platform
