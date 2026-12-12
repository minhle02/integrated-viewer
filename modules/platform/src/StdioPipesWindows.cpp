// Written to the shape of StdioPipesPosix.cpp. Not built or run: no Windows
// build is set up here.
#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <cstdio>
#include <string>

#include "iv/platform/StdioPipes.h"

namespace iv::platform {
namespace {

base::Error failure(const std::string& i_what) {
  return {base::ERROR_CODE_IO,
          i_what + ": error " + std::to_string(::GetLastError())};
}

// A copy of a handle that no program started from here inherits.
std::expected<HANDLE, base::Error> privateCopy(const DWORD i_standard) {
  const HANDLE original = ::GetStdHandle(i_standard);
  HANDLE copy = nullptr;
  if (original == nullptr || original == INVALID_HANDLE_VALUE ||
      !::DuplicateHandle(::GetCurrentProcess(), original, ::GetCurrentProcess(),
                         &copy, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
    return std::unexpected(failure("cannot keep a pipe"));
  }
  return copy;
}

}  // namespace

std::expected<std::unique_ptr<StdioPipes>, base::Error> StdioPipes::takeOver() {
  const auto in = privateCopy(STD_INPUT_HANDLE);
  if (!in) {
    return std::unexpected(in.error());
  }
  const auto out = privateCopy(STD_OUTPUT_HANDLE);
  if (!out) {
    ::CloseHandle(*in);
    return std::unexpected(out.error());
  }
  const HANDLE none = ::CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
  // The handles for programs started from here, and the C library's own
  // descriptors for printf.
  if (none == INVALID_HANDLE_VALUE || !::SetStdHandle(STD_INPUT_HANDLE, none) ||
      !::SetStdHandle(STD_OUTPUT_HANDLE, ::GetStdHandle(STD_ERROR_HANDLE)) ||
      ::_dup2(::_fileno(stderr), 1) != 0) {
    auto error = failure("cannot move stdin and stdout");
    ::CloseHandle(*in);
    ::CloseHandle(*out);
    return std::unexpected(std::move(error));
  }
  auto pipes = std::make_unique<StdioPipes>(StdioHandles{*in, *out});
  pipes->m_owns = true;
  return pipes;
}

StdioPipes::StdioPipes(const StdioHandles i_handles) : m_handles(i_handles) {}

StdioPipes::~StdioPipes() {
  if (m_owns) {
    ::CloseHandle(m_handles.in);
    ::CloseHandle(m_handles.out);
  }
}

bool StdioPipes::canCancel() const { return true; }

// A read that has not started yet is not woken by this: it checks the flag
// first, and a cancel that comes between the two is the one case that waits.
void StdioPipes::cancel() {
  m_cancelled = true;
  ::CancelIoEx(m_handles.in, nullptr);
}

std::expected<size_t, base::Error> StdioPipes::read(
    const std::span<std::byte> o_buffer) {
  if (m_cancelled) {
    return size_t{0};
  }
  DWORD got = 0;
  if (!::ReadFile(m_handles.in, o_buffer.data(),
                  static_cast<DWORD>(o_buffer.size()), &got, nullptr)) {
    const DWORD why = ::GetLastError();
    if (why == ERROR_BROKEN_PIPE || why == ERROR_OPERATION_ABORTED) {
      return size_t{0};  // the other side closed, or cancelled
    }
    return std::unexpected(failure("cannot read the pipe"));
  }
  return static_cast<size_t>(got);
}

std::expected<void, base::Error> StdioPipes::write(
    std::span<const std::byte> i_bytes) {
  while (!i_bytes.empty()) {
    DWORD put = 0;
    if (!::WriteFile(m_handles.out, i_bytes.data(),
                     static_cast<DWORD>(i_bytes.size()), &put, nullptr)) {
      return std::unexpected(failure("cannot write the pipe"));
    }
    i_bytes = i_bytes.subspan(put);
  }
  return {};
}

}  // namespace iv::platform
