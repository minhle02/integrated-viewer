// Windows only: what a child that PollProcesses starts gets of this program.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "PollProcesses.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {
namespace {

// A process of the program with the words, and the other fields as new.
ports::Process processOf(std::filesystem::path i_program,
                         std::vector<std::string> i_words) {
  ports::Process process;
  process.program = std::move(i_program);
  process.words = std::move(i_words);
  return process;
}

// A program of the system folder, which every Windows has.
std::filesystem::path systemProgram(const wchar_t* const i_name) {
  std::array<wchar_t, MAX_PATH> folder{};
  const UINT length = ::GetSystemDirectoryW(folder.data(), MAX_PATH);
  REQUIRE(length > 0U);
  return std::filesystem::path(folder.data()) / i_name;
}

// Ends the child and lets it go.
void endChild(ChildProcess& o_child) {
  PollProcesses::reap(o_child);
  PollProcesses::closeIo(o_child);
  PollProcesses::release(o_child);
}

}  // namespace

TEST_CASE("PollProcesses: a child gives its output, then the end of it") {
  auto child = PollProcesses::spawn(
      processOf(systemProgram(L"cmd.exe"), {"/c", "echo", "from the child"}));
  REQUIRE(child.has_value());

  std::string output;
  bool ended = false;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!ended && std::chrono::steady_clock::now() < deadline) {
    std::array<std::byte, 256> bytes{};
    const IoResult got = PollProcesses::read(*child, bytes);
    if (got.status == IO_STATUS_DONE) {
      output.append(reinterpret_cast<const char*>(bytes.data()), got.size);
    } else if (got.status == IO_STATUS_WOULD_BLOCK) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } else {
      ended = true;
    }
  }
  endChild(*child);
  CHECK(ended);
  CHECK(output.contains("from the child"));
}

// A child that took every inheritable handle gave them on to what it started:
// an adb server that outlives it then kept the pipes of a test runner open.
TEST_CASE(
    "PollProcesses: a child does not get the other handles of the program") {
  // A pipe whose write end can be inherited, as the pipes of a test runner.
  SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  HANDLE reader = nullptr;
  HANDLE writer = nullptr;
  REQUIRE(::CreatePipe(&reader, &writer, &inheritable, 0U) != 0);

  // One that runs for some seconds: the pipe is looked at while it lives.
  auto child = PollProcesses::spawn(
      processOf(systemProgram(L"PING.EXE"), {"-n", "6", "127.0.0.1"}));
  REQUIRE(child.has_value());
  ::CloseHandle(writer);

  // With no write end left, the pipe is broken at once. A child with a copy of
  // the write end would keep it open.
  DWORD available = 0U;
  const BOOL peeked =
      ::PeekNamedPipe(reader, nullptr, 0U, nullptr, &available, nullptr);
  const DWORD code = ::GetLastError();
  endChild(*child);
  ::CloseHandle(reader);
  CHECK(peeked == 0);
  CHECK(code == static_cast<DWORD>(ERROR_BROKEN_PIPE));
}

TEST_CASE(
    "PollProcesses: a child starts in its folder, with more variables, and "
    "its errors apart") {
  // A batch file, as the words of cmd /c are quoted one by one.
  const std::filesystem::path script =
      std::filesystem::temp_directory_path() / "iv-poll-fields.cmd";
  {
    std::ofstream out(script);
    out << "@echo off\r\ncd\r\necho %IV_ONE%\r\necho err 1>&2\r\n";
  }
  ports::Process process =
      processOf(systemProgram(L"cmd.exe"), {"/c", script.string()});
  process.folder = std::filesystem::temp_directory_path();
  process.environment = {{"IV_ONE", "one-value"}};
  process.separateErrors = true;
  process.ownGroup = true;
  auto child = PollProcesses::spawn(process);
  REQUIRE(child.has_value());

  std::string output;
  std::string errors;
  bool outputEnded = false;
  bool errorsEnded = false;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while ((!outputEnded || !errorsEnded) &&
         std::chrono::steady_clock::now() < deadline) {
    std::array<std::byte, 256> bytes{};
    bool idle = true;
    if (!outputEnded) {
      const IoResult got = PollProcesses::read(*child, bytes);
      if (got.status == IO_STATUS_DONE) {
        output.append(reinterpret_cast<const char*>(bytes.data()), got.size);
        idle = false;
      } else if (got.status != IO_STATUS_WOULD_BLOCK) {
        outputEnded = true;
      }
    }
    if (!errorsEnded) {
      const IoResult got = PollProcesses::readErrors(*child, bytes);
      if (got.status == IO_STATUS_DONE) {
        errors.append(reinterpret_cast<const char*>(bytes.data()), got.size);
        idle = false;
      } else if (got.status != IO_STATUS_WOULD_BLOCK) {
        errorsEnded = true;
      }
    }
    if (idle) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  endChild(*child);
  std::filesystem::remove(script);
  CHECK(outputEnded);
  CHECK(errorsEnded);
  // cd gives the folder with no slash at its end.
  std::string folder = std::filesystem::temp_directory_path().string();
  while (!folder.empty() && (folder.back() == '\\' || folder.back() == '/')) {
    folder.pop_back();
  }
  CHECK(output.contains(folder));
  CHECK(output.contains("one-value"));
  CHECK_FALSE(output.contains("err"));
  CHECK(errors.contains("err"));
}

}  // namespace iv::platform
