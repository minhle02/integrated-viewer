// Windows only: what a child that PollProcesses starts gets of this program.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string>
#include <thread>

#include "PollProcesses.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {
namespace {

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
  auto child = PollProcesses::spawn(ports::Process{
      systemProgram(L"cmd.exe"), {"/c", "echo", "from the child"}});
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
      ports::Process{systemProgram(L"PING.EXE"), {"-n", "6", "127.0.0.1"}});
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

}  // namespace iv::platform
