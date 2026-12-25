// The built program, as a process, over its pipes.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

#include "iv/host/Frame.h"
#include "iv/host/FrameReader.h"
#include "iv/host/LogWire.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/wire/StreamWire.h"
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
          {
            const std::scoped_lock lock(m_mutex);
            m_ended = true;
          }
          m_endedChanged.notify_all();
        }) {}
  Collector(const Collector&) = delete;
  Collector& operator=(const Collector&) = delete;
  ~Collector() { m_thread.join(); }

  // What has come so far.
  std::vector<std::byte> bytes() {
    const std::scoped_lock lock(m_mutex);
    return m_bytes;
  }
  // All that comes until the pipe closes, or 10 s. The program can end
  // before this thread has read its last bytes.
  std::vector<std::byte> allBytes() {
    std::unique_lock lock(m_mutex);
    m_endedChanged.wait_for(lock, 10s, [this] { return m_ended; });
    return m_bytes;
  }
  std::string allText() {
    const auto bytes = allBytes();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_endedChanged;
  bool m_ended = false;
  std::vector<std::byte> m_bytes;
  std::thread m_thread;  // last
};

// The whole environment of a program, "NAME=value" each. None is not empty: it
// is that of the test.
struct Environment {
  std::vector<std::string> variables;
};

// The program, started with arguments, its three descriptors ours.
class Program {
 public:
  // i_environment, if there is any, is the whole environment: "NAME=value".
  explicit Program(const std::vector<std::string>& i_arguments,
                   const Environment& i_environment = {}) {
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

    // Made before the fork: a child of a program with threads may not
    // allocate. With none given, the child has the environment of this
    // process; else only these.
    std::vector<std::string> variables = i_environment.variables;
    std::vector<char*> envp;
    envp.reserve(variables.size() + 1U);
    for (std::string& variable : variables) {
      envp.push_back(variable.data());
    }
    envp.push_back(nullptr);
    const bool ownEnvironment = !i_environment.variables.empty();

    m_pid = ::fork();
    REQUIRE(m_pid >= 0);
    if (m_pid == 0) {
      ::dup2(in[0], 0);
      ::dup2(out[1], 1);
      ::dup2(err[1], 2);
      for (const int fd : {in[0], in[1], out[0], out[1], err[0], err[1]}) {
        ::close(fd);
      }
      if (ownEnvironment) {
        ::execve(argv[0], argv.data(), envp.data());
      } else {
        ::execv(argv[0], argv.data());
      }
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
  void send(const logcat::StreamRequest& i_request) {
    send(FRAME_KIND_STREAM_MESSAGE, logcat::StreamWire::encode(i_request));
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
    return reader.feed(m_stdout->allBytes()).has_value() && !reader.midFrame();
  }

  std::string errorText() { return m_stderr->allText(); }
  std::string outputText() { return m_stdout->allText(); }
  bool waitForStream(
      const std::function<bool(const logcat::StreamEvent&)>& i_is) {
    return waitFor([&] { return std::ranges::any_of(m_streamEvents, i_is); });
  }
  const std::vector<Event>& events() const { return m_events; }
  const std::vector<logcat::StreamEvent>& streamEvents() const {
    return m_streamEvents;
  }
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
      } else if (frame->kind == FRAME_KIND_STREAM_MESSAGE) {
        const auto message = logcat::StreamWire::decode(frame->payload);
        REQUIRE(message.has_value());
        if (const auto* const event =
                std::get_if<logcat::StreamEvent>(&*message)) {
          m_streamEvents.push_back(*event);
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
  std::vector<logcat::StreamEvent> m_streamEvents;
  std::vector<LogRecord> m_logs;
};

// An adb server of the test's own, on a port that the OS chose: it answers one
// request for the devices, and keeps the connection.
class FakeAdbServer {
 public:
  explicit FakeAdbServer(std::string i_devices)
      : m_devices(std::move(i_devices)) {
    m_listen = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(m_listen >= 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::bind(m_listen, reinterpret_cast<sockaddr*>(&address),
                   sizeof address) == 0);
    REQUIRE(::listen(m_listen, 1) == 0);
    socklen_t size = sizeof address;
    REQUIRE(::getsockname(m_listen, reinterpret_cast<sockaddr*>(&address),
                          &size) == 0);
    m_port = ntohs(address.sin_port);
    m_thread = std::thread([this] { serve(); });
  }
  FakeAdbServer(const FakeAdbServer&) = delete;
  FakeAdbServer& operator=(const FakeAdbServer&) = delete;
  ~FakeAdbServer() {
    m_stop = true;
    m_thread.join();
    ::close(m_listen);
  }

  uint16_t port() const { return m_port; }

 private:
  void serve() {
    pollfd waiting{m_listen, POLLIN, 0};
    while (!m_stop) {
      if (::poll(&waiting, 1, 20) <= 0) {
        continue;
      }
      const int client = ::accept(m_listen, nullptr, nullptr);
      if (client < 0) {
        continue;
      }
      // "LLLLhost:track-devices": the length in four hex digits, then it.
      std::array<char, 4> length{};
      if (::read(client, length.data(), length.size()) == 4) {
        std::string request(
            std::stoul(std::string(length.data(), length.size()), nullptr, 16),
            ' ');
        // GCC does not take a cast to void as using the result. The fake
        // server answers as well as it can; the test checks what arrives.
        [[maybe_unused]] const ssize_t asked =
            ::read(client, request.data(), request.size());
        const std::string reply =
            std::format("OKAY{:04x}{}", m_devices.size(), m_devices);
        [[maybe_unused]] const ssize_t answered =
            ::write(client, reply.data(), reply.size());
        // Held until the program goes: its end closes the connection.
        std::array<char, 64> sink{};
        while (!m_stop && ::read(client, sink.data(), sink.size()) > 0) {
        }
      }
      ::close(client);
    }
  }

  std::string m_devices;
  int m_listen = -1;
  uint16_t m_port = 0U;
  std::atomic<bool> m_stop = false;
  std::thread m_thread;  // last
};

bool isLoadFinished(const Event& i_event) {
  return std::holds_alternative<logcat::LoadFinished>(i_event);
}

}  // namespace

TEST_CASE("iv_logcat_host: a file of the machine is opened with --open-paths",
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

TEST_CASE(
    "iv_logcat_host: without --open-paths a file of the machine is refused",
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

TEST_CASE("iv_logcat_host: a file that the host serves is opened by its name",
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

TEST_CASE("iv_logcat_host: its logs are frames, by the level",
          "[engine][process]") {
  Program program({"--log-level", "warning"});
  program.send(9U, {std::byte{1}});  // a kind that is not known
  REQUIRE(program.waitFor([&] { return !program.logs().empty(); }));
  CHECK(program.logs().front().text.contains("kind 9 is not known"));
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.stdoutIsFramesOnly());
}

TEST_CASE("iv_logcat_host: a wrong message about files ends it with 1",
          "[engine][process]") {
  Program program({});
  program.send(FRAME_KIND_VIRTUAL_FILE_MESSAGE, {std::byte{9}});
  CHECK(program.exitCode() == 1);
  CHECK(program.errorText().contains("wrong message about files"));
}

TEST_CASE("iv_logcat_host: the end of the input ends it with 0",
          "[engine][process]") {
  Program program({});
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.outputText().empty());
}

TEST_CASE("iv_logcat_host: a wrong option is told on stderr, with 2",
          "[engine][process]") {
  Program program({"--nothing"});
  program.closeInput();
  CHECK(program.exitCode() == 2);
  CHECK(program.errorText().contains("usage:"));
  CHECK(program.outputText().empty());
}

TEST_CASE("iv_logcat_host: --help is told on stdout", "[engine][process]") {
  Program program({"--help"});
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.outputText().contains("usage:"));
}

TEST_CASE(
    "iv_logcat_host: with --streams the devices of an adb server are told",
    "[engine][process][stream]") {
  const FakeAdbServer adb("emulator-5554\tdevice\nR5CT1234\tunauthorized\n");
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() /
      std::format("iv-engine-streams-{}", ::getpid());
  Program program(
      {"--streams", "--capture-folder", folder.string()},
      Environment{{std::format("ANDROID_ADB_SERVER_PORT={}", adb.port())}});
  REQUIRE(program.waitForStream([](const logcat::StreamEvent& i_event) {
    const auto* const list = std::get_if<logcat::DeviceList>(&i_event);
    return list != nullptr && list->devices.size() == 2U &&
           list->devices[0].serial == "emulator-5554" &&
           list->devices[0].status == ports::DEVICE_STATUS_READY &&
           list->devices[1].status == ports::DEVICE_STATUS_UNAUTHORIZED;
  }));
  program.closeInput();
  CHECK(program.exitCode() == 0);
  CHECK(program.stdoutIsFramesOnly());
  std::error_code ignored;
  std::filesystem::remove_all(folder, ignored);
}

TEST_CASE(
    "iv_logcat_host: with --streams and no adb the error is told, with no hang",
    "[engine][process][stream]") {
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() /
      std::format("iv-engine-noadb-{}", ::getpid());
  // Nowhere to look for adb, so that none is started on this machine; and a
  // port that nothing listens on.
  Program program({"--streams", "--capture-folder", folder.string()},
                  Environment{{"PATH=", "HOME=", "ANDROID_HOME=",
                               "ANDROID_ADB_SERVER_PORT=1"}});
  REQUIRE(program.waitForStream([](const logcat::StreamEvent& i_event) {
    const auto* const list = std::get_if<logcat::DeviceList>(&i_event);
    return list != nullptr && list->error.has_value();
  }));
  program.send(logcat::RetryDevices{});  // and it still takes requests
  program.closeInput();
  CHECK(program.exitCode() == 0);
  std::error_code ignored;
  std::filesystem::remove_all(folder, ignored);
}

TEST_CASE(
    "iv_logcat_host: without --streams a request to stream is refused in words",
    "[engine][process][stream]") {
  Program program({});
  program.send(logcat::StartStream{"abc", 4U, {}});
  REQUIRE(program.waitForStream([](const logcat::StreamEvent& i_event) {
    const auto* const changed = std::get_if<logcat::StreamChanged>(&i_event);
    return changed != nullptr && changed->ticket == 4U &&
           changed->status == logcat::STREAM_STATUS_STOPPED &&
           changed->error.has_value();
  }));
  program.closeInput();
  CHECK(program.exitCode() == 0);
}

}  // namespace iv::host
