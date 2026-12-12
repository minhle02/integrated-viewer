// The built program, as a process, over its pipes.
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "iv/host/Frame.h"
#include "iv/host/FrameReader.h"
#include "iv/host/LogWire.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/wire/Wire.h"
#include "iv/ports/FileRefs.h"

namespace iv::host {
namespace {

using namespace std::chrono_literals;
using logcat::Event;

std::vector<std::byte> frameBytes(const uint8_t i_kind,
                                  const std::vector<std::byte>& i_payload) {
  std::vector<std::byte> bytes;
  const auto length = static_cast<uint32_t>(i_payload.size());
  for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
    bytes.push_back(static_cast<std::byte>((length >> shift) & 0xFFU));
  }
  bytes.push_back(static_cast<std::byte>(i_kind));
  bytes.insert(bytes.end(), i_payload.begin(), i_payload.end());
  return bytes;
}

// What a thread reads from a descriptor, until it ends.
class Collector {
 public:
  explicit Collector(const int i_fd)
      : m_thread([this, i_fd] {
          std::array<std::byte, 4096> buffer{};
          while (true) {
            const ssize_t got = ::read(i_fd, buffer.data(), buffer.size());
            if (got <= 0) {
              break;
            }
            const std::scoped_lock lock(m_mutex);
            m_bytes.insert(m_bytes.end(), buffer.begin(), buffer.begin() + got);
          }
          ::close(i_fd);
        }) {}
  Collector(const Collector&) = delete;
  Collector& operator=(const Collector&) = delete;
  ~Collector() { m_thread.join(); }

  std::vector<std::byte> bytes() {
    const std::scoped_lock lock(m_mutex);
    return m_bytes;
  }
  std::string text() {
    const auto bytes = this->bytes();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
  }

 private:
  std::mutex m_mutex;
  std::vector<std::byte> m_bytes;
  std::thread m_thread;  // last
};

// The program, started with arguments, its three descriptors ours.
class Program {
 public:
  explicit Program(const std::vector<std::string>& i_arguments) {
    std::array<int, 2> in{};
    std::array<int, 2> out{};
    std::array<int, 2> err{};
    REQUIRE(::pipe(in.data()) == 0);
    REQUIRE(::pipe(out.data()) == 0);
    REQUIRE(::pipe(err.data()) == 0);
    std::vector<std::string> words{IV_ENGINE_PROGRAM};
    words.insert(words.end(), i_arguments.begin(), i_arguments.end());
    std::vector<char*> argv;
    argv.reserve(words.size() + 1U);
    for (std::string& word : words) {
      argv.push_back(word.data());
    }
    argv.push_back(nullptr);

    m_pid = ::fork();
    REQUIRE(m_pid >= 0);
    if (m_pid == 0) {
      ::dup2(in[0], 0);
      ::dup2(out[1], 1);
      ::dup2(err[1], 2);
      for (const int fd : {in[0], in[1], out[0], out[1], err[0], err[1]}) {
        ::close(fd);
      }
      ::execv(argv[0], argv.data());
      ::_exit(127);
    }
    ::close(in[0]);
    ::close(out[1]);
    ::close(err[1]);
    m_in = in[1];
    m_stdout = std::make_unique<Collector>(out[0]);
    m_stderr = std::make_unique<Collector>(err[0]);
    ::signal(SIGPIPE, SIG_IGN);
  }
  Program(const Program&) = delete;
  Program& operator=(const Program&) = delete;
  ~Program() {
    closeInput();
    if (m_pid > 0) {
      ::kill(m_pid, SIGKILL);
      int status = 0;
      ::waitpid(m_pid, &status, 0);
    }
  }

  void send(const uint8_t i_kind, const std::vector<std::byte>& i_payload) {
    const auto bytes = frameBytes(i_kind, i_payload);
    REQUIRE(::write(m_in, bytes.data(), bytes.size()) ==
            static_cast<ssize_t>(bytes.size()));
  }
  void send(const logcat::Request& i_request) {
    send(FRAME_KIND_ENGINE_MESSAGE, logcat::Wire::encode(i_request));
  }
  void send(const VirtualFileMessage& i_message) {
    send(FRAME_KIND_VIRTUAL_FILE_MESSAGE, VirtualFileWire::encode(i_message));
  }

  void closeInput() {
    if (m_in >= 0) {
      ::close(m_in);
      m_in = -1;
    }
  }

  // Waits for the program to end, and gives its exit code (-1 if a signal).
  int exitCode() {
    int status = 0;
    REQUIRE(::waitpid(m_pid, &status, 0) == m_pid);
    m_pid = -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }

  // Reads stdout until i_done holds for what has come, or 10 s.
  bool waitFor(const std::function<bool()>& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (true) {
      collect();
      if (i_done()) {
        return true;
      }
      if (std::chrono::steady_clock::now() > deadline) {
        return false;
      }
      std::this_thread::sleep_for(2ms);
    }
  }
  bool waitForEvent(const std::function<bool(const Event&)>& i_is) {
    return waitFor([&] {
      for (const Event& event : m_events) {
        if (i_is(event)) {
          return true;
        }
      }
      return false;
    });
  }

  // All of stdout, once the program has ended, as frames: false if it holds
  // anything else.
  bool stdoutIsFramesOnly() {
    FrameReader reader;
    return reader.feed(m_stdout->bytes()).has_value() && !reader.midFrame();
  }

  std::string errorText() { return m_stderr->text(); }
  std::string outputText() { return m_stdout->text(); }
  const std::vector<Event>& events() const { return m_events; }
  const std::vector<LogRecord>& logs() const { return m_logs; }

 private:
  void collect() {
    const auto bytes = m_stdout->bytes();
    REQUIRE(m_reader.feed(std::span(bytes).subspan(m_seen)).has_value());
    m_seen = bytes.size();
    while (auto frame = m_reader.next()) {
      if (frame->kind == FRAME_KIND_ENGINE_MESSAGE) {
        if (auto events = logcat::Wire::decodeEvents(frame->payload)) {
          m_events.insert(m_events.end(), events->begin(), events->end());
        }
      } else if (frame->kind == FRAME_KIND_LOG_MESSAGE) {
        m_logs.push_back(LogWire::decode(frame->payload).value_or(LogRecord{}));
      }
    }
  }

  pid_t m_pid = -1;
  int m_in = -1;
  std::unique_ptr<Collector> m_stdout;
  std::unique_ptr<Collector> m_stderr;
  FrameReader m_reader;
  size_t m_seen = 0U;
  std::vector<Event> m_events;
  std::vector<LogRecord> m_logs;
};

bool isLoadFinished(const Event& i_event) {
  return std::holds_alternative<logcat::LoadFinished>(i_event);
}

}  // namespace

TEST_CASE("iv_engine: a file of the machine is opened with --open-paths",
          "[engine][process]") {
  Program program({"--open-paths", "--threads", "2"});
  program.send(logcat::OpenFiles{ports::FileRefs::of(
      ports::VOLUME_ID_FILES,
      {std::filesystem::path(IV_TEST_DATA) / "Sample.log"})});
  REQUIRE(program.waitForEvent(isLoadFinished));
  program.send(logcat::FetchRows{uint64_t{0}, 10U});
  REQUIRE(program.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::RowsReady>(i_event);
  }));

  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.stdoutIsFramesOnly());
  CHECK(program.errorText().empty());
}

TEST_CASE("iv_engine: without --open-paths a file of the machine is refused",
          "[engine][process]") {
  Program program({});
  program.send(logcat::OpenFiles{ports::FileRefs::of(
      ports::VOLUME_ID_FILES,
      {std::filesystem::path(IV_TEST_DATA) / "Sample.log"})});
  REQUIRE(program.waitForEvent([](const Event& i_event) {
    return std::holds_alternative<logcat::EngineError>(i_event);
  }));
  program.closeInput();
  CHECK(program.exitCode() == 0);
}

TEST_CASE("iv_engine: a file that the host serves is opened by its name",
          "[engine][process]") {
  Program program({});
  const auto path = std::filesystem::path(IV_TEST_DATA) / "Sample.log";
  program.send(FileAdded{"T1/sample.log", path.string(), "id"});
  program.send(FileCompleted{"T1/sample.log"});
  program.send(logcat::OpenFiles{
      ports::FileRefs::of(ports::VOLUME_ID_HOST, {"T1/sample.log"})});
  CHECK(program.waitForEvent(isLoadFinished));
  program.closeInput();
  CHECK(program.exitCode() == 0);
}

TEST_CASE("iv_engine: its logs are frames, by the level", "[engine][process]") {
  Program program({"--log-level", "warning"});
  program.send(9U, {std::byte{1}});  // a kind that is not known
  REQUIRE(program.waitFor([&] { return !program.logs().empty(); }));
  CHECK(program.logs().front().text.contains("kind 9 is not known"));
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.stdoutIsFramesOnly());
}

TEST_CASE("iv_engine: a wrong message about files ends it with 1",
          "[engine][process]") {
  Program program({});
  program.send(FRAME_KIND_VIRTUAL_FILE_MESSAGE, {std::byte{9}});
  CHECK(program.exitCode() == 1);
  CHECK(program.errorText().contains("wrong message about files"));
}

TEST_CASE("iv_engine: the end of the input ends it with 0",
          "[engine][process]") {
  Program program({});
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.outputText().empty());
}

TEST_CASE("iv_engine: a wrong option is told on stderr, with 2",
          "[engine][process]") {
  Program program({"--nothing"});
  program.closeInput();
  CHECK(program.exitCode() == 2);
  CHECK(program.errorText().contains("usage:"));
  CHECK(program.outputText().empty());
}

TEST_CASE("iv_engine: --help is told on stdout", "[engine][process]") {
  Program program({"--help"});
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.outputText().contains("usage:"));
}

}  // namespace iv::host
