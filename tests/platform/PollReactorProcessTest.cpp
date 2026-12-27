#include <signal.h>
#include <unistd.h>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/base/Error.h"
#include "iv/platform/PollReactor.h"
#include "iv/ports/Reactor.h"

namespace iv::platform {
namespace {

using std::chrono::milliseconds;

constexpr ports::ChannelKey KEY{1U, 7U};
// No adb server is needed: only process channels open.
constexpr uint16_t NO_PORT = 1U;

class Recorder final : public ports::IoSink {
 public:
  void deliver(ports::IoEvent i_event) override {
    events.push_back(std::move(i_event));
  }

  template <class Event>
  const Event* first() const {
    for (const ports::IoEvent& event : events) {
      if (const auto* const found = std::get_if<Event>(&event)) {
        return found;
      }
    }
    return nullptr;
  }

  // The bytes of the output, or of the errors when they come apart.
  std::string received(const bool i_errors = false) const {
    std::string text;
    for (const ports::IoEvent& event : events) {
      if (const auto* const bytes = std::get_if<ports::Received>(&event);
          bytes != nullptr && bytes->errors == i_errors) {
        for (const std::byte byte : bytes->bytes) {
          text.push_back(static_cast<char>(byte));
        }
      }
    }
    return text;
  }

  std::vector<ports::IoEvent> events;
};

std::vector<std::byte> bytesOf(const std::string_view i_text) {
  std::vector<std::byte> bytes;
  for (const char letter : i_text) {
    bytes.push_back(static_cast<std::byte>(letter));
  }
  return bytes;
}

// A process of the program with the words, and the other fields as new.
ports::Process processOf(std::filesystem::path i_program,
                         std::vector<std::string> i_words) {
  ports::Process process;
  process.program = std::move(i_program);
  process.words = std::move(i_words);
  return process;
}

ports::Process shell(const std::string& i_script) {
  return processOf("/bin/sh", {"-c", i_script});
}

struct Rig {
  Rig() : reactor(PollReactor::make(NO_PORT).value()) {
    reactor->setSink(recorder);
  }

  // Waits on the reactor until the condition holds, for at most 10 s.
  void pumpUntil(const std::function<bool()>& i_done) {
    const base::Clock::time_point limit =
        base::Clock::now() + std::chrono::seconds(10);
    while (!i_done()) {
      REQUIRE(base::Clock::now() < limit);
      reactor->wait(base::Clock::now() + milliseconds(200));
    }
  }

  void pumpUntilClosed() {
    pumpUntil([this] { return recorder.first<ports::Closed>() != nullptr; });
  }

  Recorder recorder;
  std::unique_ptr<PollReactor> reactor;
};

// Whether a process of this pid still runs. A zombie ended: where its new
// parent does not reap, as ctest as PID 1 of a container, its pid stays.
bool runs(const pid_t i_pid) {
  if (::kill(i_pid, 0) != 0) {
    return false;
  }
#ifdef __linux__
  std::ifstream in("/proc/" + std::to_string(i_pid) + "/stat");
  std::string stat;
  std::getline(in, stat);
  // "pid (name) state ...": the name can hold spaces and brackets.
  const size_t name = stat.rfind(')');
  return name != std::string::npos && !stat.substr(name).starts_with(") Z");
#else
  return true;
#endif
}

pid_t readPid(const std::filesystem::path& i_file) {
  std::ifstream in(i_file);
  pid_t pid = 0;
  in >> pid;
  return pid;
}

TEST_CASE("PollReactor: a process gives its output, then its exit code") {
  Rig rig;
  rig.reactor->open(KEY, shell("echo hello; echo world >&2"));
  rig.pumpUntilClosed();

  REQUIRE(rig.recorder.first<ports::Opened>() != nullptr);
  CHECK(rig.recorder.received() == "hello\nworld\n");
  const auto* const closed = rig.recorder.first<ports::Closed>();
  REQUIRE(closed != nullptr);
  CHECK_FALSE(closed->error.has_value());
  CHECK(closed->exitCode == 0);
}

TEST_CASE("PollReactor: the exit code of a process that fails") {
  Rig rig;
  rig.reactor->open(KEY, shell("exit 3"));
  rig.pumpUntilClosed();
  CHECK(rig.recorder.first<ports::Closed>()->exitCode == 3);
}

TEST_CASE("PollReactor: a program that cannot start closes its channel") {
  Rig rig;
  rig.reactor->open(KEY, processOf("/no/such/program", {}));
  rig.pumpUntilClosed();
  CHECK(rig.recorder.first<ports::Opened>() == nullptr);
  const auto* const closed = rig.recorder.first<ports::Closed>();
  REQUIRE(closed->error.has_value());
  CHECK_FALSE(closed->exitCode.has_value());
}

TEST_CASE("PollReactor: what is sent goes to the process's input") {
  Rig rig;
  rig.reactor->open(KEY, shell("read line; echo \"got $line\""));
  rig.reactor->send(KEY, bytesOf("ping\n"));
  rig.pumpUntilClosed();
  CHECK(rig.recorder.first<ports::Sent>() != nullptr);
  CHECK(rig.recorder.received() == "got ping\n");
  CHECK(rig.recorder.first<ports::Closed>()->exitCode == 0);
}

TEST_CASE("PollReactor: a signal that ends a process is an error") {
  Rig rig;
  rig.reactor->open(KEY, shell("kill -9 $$"));
  rig.pumpUntilClosed();
  const auto* const closed = rig.recorder.first<ports::Closed>();
  REQUIRE(closed->error.has_value());
  CHECK(closed->error.value_or(base::Error{base::ERROR_CODE_IO, ""}).message ==
        "the process ended on signal 9");
  CHECK_FALSE(closed->exitCode.has_value());
}

TEST_CASE(
    "PollReactor: the end of a process closes its channel, while a process "
    "that it started holds the output open") {
  Rig rig;
  // As adb start-server leaves its server: the child lives on, with the
  // output.
  rig.reactor->open(KEY, shell("sleep 5 & echo started"));
  const auto start = base::Clock::now();
  rig.pumpUntilClosed();
  CHECK(base::Clock::now() - start < std::chrono::seconds(4));
  CHECK(rig.recorder.received() == "started\n");
  CHECK(rig.recorder.first<ports::Closed>()->exitCode == 0);
}

TEST_CASE("PollReactor: a process whose channel closes is ended") {
  const std::filesystem::path file =
      std::filesystem::temp_directory_path() /
      ("iv-poll-process-" + std::to_string(::getpid()));
  Rig rig;
  rig.reactor->open(KEY, shell("echo $$ > '" + file.string() +
                               "'; echo ready; exec sleep 30"));
  rig.pumpUntil([&rig] { return rig.recorder.received() == "ready\n"; });
  const pid_t pid = readPid(file);
  std::filesystem::remove(file);
  REQUIRE(pid > 0);
  REQUIRE(runs(pid));

  rig.reactor->close(KEY);
  // SIGTERM ends sleep at once; the reactor reaps it on a later wait.
  rig.pumpUntil([pid] { return !runs(pid); });
  CHECK(rig.recorder.first<ports::Closed>() == nullptr);
}

TEST_CASE("PollReactor: a process that does not end on request is killed") {
  const std::filesystem::path file =
      std::filesystem::temp_directory_path() /
      ("iv-poll-stubborn-" + std::to_string(::getpid()));
  Rig rig;
  rig.reactor->open(KEY, shell("trap '' TERM; echo $$ > '" + file.string() +
                               "'; echo ready; while :; do sleep 1; done"));
  rig.pumpUntil([&rig] { return rig.recorder.received() == "ready\n"; });
  const pid_t pid = readPid(file);
  std::filesystem::remove(file);
  REQUIRE(pid > 0);

  rig.reactor->close(KEY);
  rig.pumpUntil([pid] { return !runs(pid); });
}

TEST_CASE("PollReactor: the reactor's end kills the processes it runs") {
  const std::filesystem::path file =
      std::filesystem::temp_directory_path() /
      ("iv-poll-end-" + std::to_string(::getpid()));
  pid_t pid = 0;
  {
    Rig rig;
    rig.reactor->open(KEY, shell("echo $$ > '" + file.string() +
                                 "'; echo ready; exec sleep 30"));
    rig.pumpUntil([&rig] { return rig.recorder.received() == "ready\n"; });
    pid = readPid(file);
    std::filesystem::remove(file);
    REQUIRE(pid > 0);
  }
  CHECK_FALSE(runs(pid));
}

TEST_CASE("PollReactor: a process starts in its folder, with more variables") {
  const std::filesystem::path folder =
      std::filesystem::canonical(std::filesystem::temp_directory_path());
  ports::Process process = shell("pwd -P; echo \"$IV_ONE $IV_TWO\"");
  process.folder = folder;
  process.environment = {{"IV_ONE", "one"}, {"IV_TWO", "two"}};
  Rig rig;
  rig.reactor->open(KEY, process);
  rig.pumpUntilClosed();
  CHECK(rig.recorder.received() == folder.string() + "\none two\n");
  // The variables of this program are there too.
  ports::Process inherits = shell("echo \"$HOME\"");
  inherits.environment = {{"IV_ONE", "one"}};
  Rig other;
  other.reactor->open(KEY, inherits);
  other.pumpUntilClosed();
  CHECK(other.recorder.received() ==
        std::string(std::getenv("HOME") != nullptr ? std::getenv("HOME") : "") +
            "\n");
}

TEST_CASE("PollReactor: the end of the input comes after what was sent") {
  Rig rig;
  rig.reactor->open(KEY, shell("cat; echo end"));
  rig.reactor->send(KEY, bytesOf("abc"));
  rig.reactor->closeInput(KEY);
  rig.reactor->send(KEY, bytesOf("dropped"));
  rig.pumpUntilClosed();
  CHECK(rig.recorder.received() == "abcend\n");
  CHECK(rig.recorder.first<ports::Closed>()->exitCode == 0);
}

TEST_CASE("PollReactor: the errors of a process can come apart") {
  ports::Process process = shell("echo out; echo err >&2; echo more");
  process.separateErrors = true;
  Rig rig;
  rig.reactor->open(KEY, process);
  rig.pumpUntilClosed();
  CHECK(rig.recorder.received() == "out\nmore\n");
  CHECK(rig.recorder.received(true) == "err\n");
  CHECK(rig.recorder.first<ports::Closed>()->exitCode == 0);
}

TEST_CASE("PollReactor: the close of a process group ends its children too") {
  const std::filesystem::path file =
      std::filesystem::temp_directory_path() /
      ("iv-poll-group-" + std::to_string(::getpid()));
  ports::Process process =
      shell("sleep 30 & echo $! > '" + file.string() + "'; echo ready; wait");
  process.ownGroup = true;
  Rig rig;
  rig.reactor->open(KEY, process);
  rig.pumpUntil([&rig] { return rig.recorder.received() == "ready\n"; });
  const pid_t child = readPid(file);
  std::filesystem::remove(file);
  REQUIRE(child > 0);
  REQUIRE(runs(child));
  rig.reactor->close(KEY);
  rig.pumpUntil([child] { return !runs(child); });
}

}  // namespace
}  // namespace iv::platform
