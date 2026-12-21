#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>
#include <system_error>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/platform/ProcessStarter.h"

namespace iv::platform {
namespace {

// One word of a command line, as CommandLineToArgvW reads it back: quoted,
// with the backslashes before a quote doubled.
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

}  // namespace

ProcessStarter::~ProcessStarter() = default;

std::expected<void, base::Error> ProcessStarter::start(
    const std::filesystem::path& i_program,
    const std::vector<std::string>& i_arguments) {
  // CreateProcessW writes into this buffer, so it must not be const.
  std::wstring command = quoted(i_program.wstring());
  for (const std::string& argument : i_arguments) {
    command += L' ';
    command += quoted(base::PathText::fromUtf8(argument).wstring());
  }
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION created{};
  IV_LOG_INFO("starting process: {}", base::PathText::utf8(i_program));
  // No handles are inherited: the child holds no lock of this program.
  if (::CreateProcessW(i_program.c_str(), command.data(), nullptr, nullptr,
                       FALSE, 0U, nullptr, nullptr, &startup, &created) == 0) {
    const DWORD code = ::GetLastError();
    const std::string why =
        "cannot start " + base::PathText::utf8(i_program) + ": " +
        std::system_category().message(static_cast<int>(code));
    IV_LOG_ERROR("{}", why);
    return std::unexpected(base::Error{base::ERROR_CODE_IO, why});
  }
  // It runs on by itself.
  ::CloseHandle(created.hThread);
  ::CloseHandle(created.hProcess);
  return {};
}

}  // namespace iv::platform
