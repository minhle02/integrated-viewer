#include "CrashReport.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <crtdbg.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <format>
#include <string>

namespace iv::integrated {
namespace {

// The program, as install() had it.
std::wstring& programName() {
  static std::wstring value;
  return value;
}

std::filesystem::path crashLogPath() {
  wchar_t exePath[MAX_PATH]{};
  ::GetModuleFileNameW(nullptr, exePath, MAX_PATH);
  return std::filesystem::path(exePath).parent_path() /
         (programName() + L"_crash.log");
}

// Whether quiet() was called.
std::atomic<bool>& isQuiet() {
  static std::atomic<bool> value{false};
  return value;
}

void writeAndShow(const std::wstring& i_text) {
  if (FILE* const file = _wfopen(crashLogPath().c_str(), L"w");
      file != nullptr) {
    std::fputws(i_text.c_str(), file);
    std::fclose(file);
  }
  if (isQuiet()) {
    return;
  }
  ::MessageBoxW(nullptr, i_text.c_str(), (programName() + L" crashed").c_str(),
                MB_OK | MB_ICONERROR);
}

// A crash (an access violation, for instance) is not a C++ exception: the
// try/catch in main() never sees it, so it would otherwise leave no
// trace at all. This writes what Windows knows about it next to the exe
// before the process dies, so a report of "it crashed" can become an exact
// line in the source once the address is looked up against the matching .pdb.
LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* const i_info) {
  const auto address =
      reinterpret_cast<uintptr_t>(i_info->ExceptionRecord->ExceptionAddress);
  HMODULE module = nullptr;
  ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(address), &module);
  wchar_t modulePath[MAX_PATH]{};
  if (module != nullptr) {
    ::GetModuleFileNameW(module, modulePath, MAX_PATH);
  }
  const auto base = reinterpret_cast<uintptr_t>(module);

  const std::wstring text = std::format(
      L"exception code=0x{:08X}\nfaulting address=0x{:016X}\nmodule={}\n"
      L"module base=0x{:016X}\noffset into module=0x{:X}\n",
      static_cast<uint32_t>(i_info->ExceptionRecord->ExceptionCode), address,
      module != nullptr ? modulePath : L"(unknown)", base,
      module != nullptr ? address - base : address);
  writeAndShow(text);
  // Quiet: Windows goes on with it, and can keep a dump.
  return isQuiet() ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER;
}

// std::terminate() (an exception that escaped a noexcept function, or one of
// the places in this codebase that calls it directly because a failure truly
// cannot be reported any other way) is not reported by the handler above: the
// UCRT's abort(), which the default terminate handler calls, kills the
// process through __fastfail, which deliberately bypasses
// SetUnhandledExceptionFilter and every other exception handler. This is
// installed instead, ahead of that default handler, to get a message out
// first. [[noreturn]] is not written on it: std::terminate_handler must still
// be a plain function pointer compatible with void(), and it must never
// return either way, by calling abort() itself at the end.
void onTerminate() {
  std::wstring why = L"(no exception was active)";
  if (std::current_exception()) {
    try {
      std::rethrow_exception(std::current_exception());
    } catch (const std::exception& error) {
      int32_t length =
          ::MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, nullptr, 0);
      std::wstring wide(static_cast<size_t>(length > 0 ? length - 1 : 0),
                        L'\0');
      if (length > 0) {
        ::MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, wide.data(),
                              length);
      }
      why = L"std::exception::what(): " + wide;
    } catch (...) {
      why = L"an exception not derived from std::exception";
    }
  }
  writeAndShow(L"std::terminate() was called.\n" + why + L"\n");
  std::abort();
}

}  // namespace

void CrashReport::install(const char* const i_program) {
  // The name of a program is ASCII.
  for (const char* at = i_program; *at != '\0'; ++at) {
    programName().push_back(static_cast<wchar_t>(*at));
  }
  ::SetUnhandledExceptionFilter(&onUnhandledException);
  std::set_terminate(&onTerminate);
}

void CrashReport::quiet() {
  isQuiet() = true;
  static_cast<void>(_set_abort_behavior(0U, _WRITE_ABORT_MSG));
  // In a release build these are nothing: only the debug C runtime has them.
  static_cast<void>(
      _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG));
  static_cast<void>(_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR));
  static_cast<void>(
      _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG));
  static_cast<void>(_CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR));
}

}  // namespace iv::integrated

#else

namespace iv::integrated {

void CrashReport::install(const char* /*i_program*/) {}

void CrashReport::quiet() {}

}  // namespace iv::integrated

#endif
