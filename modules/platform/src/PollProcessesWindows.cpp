#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "PollProcesses.h"
#include "iv/base/PathText.h"

namespace iv::platform {
namespace {

// The buffer of each pipe, and the most that one write gives it.
constexpr DWORD PIPE_BUFFER = 256U * 1024U;
constexpr DWORD PIPE_PIECE = 64U * 1024U;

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
    if (::CreatePipe(&reader, &writer, &inheritable, PIPE_BUFFER) == 0) {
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
  bool make(std::vector<HANDLE> i_handles) {
    m_handles = std::move(i_handles);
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
               m_handles.size() * sizeof(HANDLE), nullptr, nullptr) != 0;
  }

  LPPROC_THREAD_ATTRIBUTE_LIST list() {
    return reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(m_buffer.data());
  }

 private:
  std::vector<HANDLE> m_handles;
  std::vector<std::byte> m_buffer;
  bool m_made = false;
};

DWORD sizeOf(const size_t i_size) {
  return static_cast<DWORD>(
      std::min<size_t>(i_size, std::numeric_limits<DWORD>::max()));
}

// The environment block of this program, with i_more on top: a pair replaces
// a value of the same name, in any case. Each entry ends with a null, and the
// block with one more.
std::wstring environmentWith(
    const std::vector<std::pair<std::string, std::string>>& i_more) {
  std::vector<std::wstring> names;
  for (const auto& [name, value] : i_more) {
    names.push_back(base::PathText::fromUtf8(name).wstring());
  }
  const auto replaced = [&names](const std::wstring_view i_name) {
    return std::ranges::any_of(names, [i_name](const std::wstring& i_one) {
      return i_one.size() == i_name.size() &&
             ::CompareStringOrdinal(
                 i_one.data(), static_cast<int>(i_one.size()), i_name.data(),
                 static_cast<int>(i_name.size()), TRUE) == CSTR_EQUAL;
    });
  };
  std::wstring block;
  wchar_t* const strings = ::GetEnvironmentStringsW();
  if (strings != nullptr) {
    for (const wchar_t* entry = strings; *entry != L'\0';) {
      const std::wstring_view text(entry);
      // A name may start with "=", as the hidden "=C:" entries do.
      const size_t equals = text.find(L'=', 1U);
      if (!replaced(text.substr(0U, equals))) {
        block.append(text);
        block.push_back(L'\0');
      }
      entry += text.size() + 1U;
    }
    ::FreeEnvironmentStringsW(strings);
  }
  for (size_t index = 0U; index < i_more.size(); ++index) {
    block += names[index];
    block += L'=';
    block += base::PathText::fromUtf8(i_more[index].second).wstring();
    block.push_back(L'\0');
  }
  block.push_back(L'\0');
  return block;
}

// A job whose programs end when its handle closes.
HANDLE makeJob() {
  const HANDLE job = ::CreateJobObjectW(nullptr, nullptr);
  if (job == nullptr) {
    return nullptr;
  }
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (::SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits,
                                sizeof(limits)) == 0) {
    ::CloseHandle(job);
    return nullptr;
  }
  return job;
}

}  // namespace

std::expected<ChildProcess, base::Error> PollProcesses::spawn(
    const ports::Process& i_process) {
  Pipe input;
  Pipe output;
  Pipe errors;
  const bool separate = i_process.separateErrors;
  if (!input.make() || !output.make() || (separate && !errors.make())) {
    return std::unexpected(systemError("cannot make a pipe", ::GetLastError()));
  }
  if (!keepInParent(input.writer()) || !keepInParent(output.reader()) ||
      (separate && !keepInParent(errors.reader()))) {
    return std::unexpected(
        systemError("cannot set up a pipe", ::GetLastError()));
  }

  // CreateProcessW writes into this buffer, so it must not be const.
  std::wstring command = quoted(i_process.program.wstring());
  for (const std::string& word : i_process.words) {
    command += L' ';
    command += quoted(base::PathText::fromUtf8(word).wstring());
  }
  std::vector<HANDLE> handles{input.reader(), output.writer()};
  if (separate) {
    handles.push_back(errors.writer());
  }
  InheritedHandles inherited;
  if (!inherited.make(std::move(handles))) {
    return std::unexpected(
        systemError("cannot list the handles of a child", ::GetLastError()));
  }
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = input.reader();
  startup.StartupInfo.hStdOutput = output.writer();
  startup.StartupInfo.hStdError = separate ? errors.writer() : output.writer();
  startup.lpAttributeList = inherited.list();
  std::wstring variables;
  if (!i_process.environment.empty()) {
    variables = environmentWith(i_process.environment);
  }
  HANDLE job = nullptr;
  if (i_process.ownGroup) {
    job = makeJob();
    if (job == nullptr) {
      return std::unexpected(
          systemError("cannot make a job", ::GetLastError()));
    }
  }
  // No window: a console program would otherwise flash one open. In a job,
  // it starts held, so that it is in the job before it starts others.
  DWORD flags = CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT |
                CREATE_UNICODE_ENVIRONMENT;
  if (job != nullptr) {
    flags |= CREATE_SUSPENDED;
  }
  PROCESS_INFORMATION created{};
  if (::CreateProcessW(
          i_process.program.c_str(), command.data(), nullptr, nullptr, TRUE,
          flags, variables.empty() ? nullptr : variables.data(),
          i_process.folder.empty() ? nullptr : i_process.folder.c_str(),
          &startup.StartupInfo, &created) == 0) {
    const DWORD code = ::GetLastError();
    if (job != nullptr) {
      ::CloseHandle(job);
    }
    return std::unexpected(
        systemError(base::PathText::utf8(i_process.program), code));
  }
  if (job != nullptr) {
    if (::AssignProcessToJobObject(job, created.hProcess) == 0) {
      const DWORD code = ::GetLastError();
      ::TerminateProcess(created.hProcess, 1U);
      ::CloseHandle(created.hThread);
      ::CloseHandle(created.hProcess);
      ::CloseHandle(job);
      return std::unexpected(systemError("cannot put it in a job", code));
    }
    ::ResumeThread(created.hThread);
  }
  ::CloseHandle(created.hThread);

  ChildProcess out;
  out.process = numberOf(created.hProcess);
  out.input = input.takeWriter();
  out.output = output.takeReader();
  if (separate) {
    out.errorOutput = errors.takeReader();
  }
  if (job != nullptr) {
    out.group = true;
    out.job = numberOf(job);
  }
  // The child's ends close with the pipes: the child has its own copies.
  return out;
}

namespace {

// Reads a pipe that does not wait.
IoResult readPipe(const int64_t i_pipe, const std::span<std::byte> o_bytes) {
  DWORD got = 0U;
  if (::ReadFile(handleOf(i_pipe), o_bytes.data(), sizeOf(o_bytes.size()), &got,
                 nullptr) != 0) {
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

}  // namespace

IoResult PollProcesses::read(const ChildProcess& i_child,
                             const std::span<std::byte> o_bytes) {
  return readPipe(i_child.output, o_bytes);
}

IoResult PollProcesses::readErrors(const ChildProcess& i_child,
                                   const std::span<std::byte> o_bytes) {
  return readPipe(i_child.errorOutput, o_bytes);
}

IoResult PollProcesses::write(const ChildProcess& i_child,
                              const std::span<const std::byte> i_bytes) {
  // A pipe that does not wait can take nothing of a write that is larger than
  // its free space: then a smaller one is tried.
  DWORD size = std::min(sizeOf(i_bytes.size()), PIPE_PIECE);
  while (true) {
    DWORD put = 0U;
    if (::WriteFile(handleOf(i_child.input), i_bytes.data(), size, &put,
                    nullptr) == 0) {
      return IoResult{
          IO_STATUS_FAILED, 0U,
          systemError("cannot write to the process", ::GetLastError())};
    }
    if (put > 0U || size == 0U) {
      return IoResult{IO_STATUS_DONE, put, std::nullopt};
    }
    if (size == 1U) {
      return IoResult{IO_STATUS_WOULD_BLOCK, 0U, std::nullopt};
    }
    size /= 2U;
  }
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
  if (isHandle(i_child.job)) {
    ::TerminateJobObject(handleOf(i_child.job), 1U);
    return;
  }
  ::TerminateProcess(handleOf(i_child.process), 1U);
}

void PollProcesses::reap(const ChildProcess& i_child) {
  const HANDLE process = handleOf(i_child.process);
  if (isHandle(i_child.job)) {
    ::TerminateJobObject(handleOf(i_child.job), 1U);
  }
  ::TerminateProcess(process, 1U);
  ::WaitForSingleObject(process, INFINITE);
}

void PollProcesses::closeInput(ChildProcess& o_child) {
  closeNumber(o_child.input);
}

void PollProcesses::closeIo(ChildProcess& o_child) {
  closeNumber(o_child.input);
  closeNumber(o_child.output);
  closeNumber(o_child.errorOutput);
}

void PollProcesses::release(ChildProcess& o_child) {
  closeNumber(o_child.process);
  // The programs that are still in the job end with it.
  closeNumber(o_child.job);
}

}  // namespace iv::platform
