#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/device/AdbDeviceLink.h"

namespace iv::device {
namespace {

constexpr AdbTimes TIMES{std::chrono::milliseconds(1),
                         std::chrono::milliseconds(4),
                         std::chrono::milliseconds(2000)};

// One connection: what the server says, one chunk for each read, and what was
// written to it.
class Script {
 public:
  // With i_hold, a read that finds no chunk waits and times out, as a
  // connection that stays open does: otherwise the connection has ended.
  explicit Script(std::vector<std::string> i_chunks, const bool i_hold = false)
      : m_chunks(i_chunks.begin(), i_chunks.end()), m_hold(i_hold) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer) {
    const std::lock_guard lock(m_mutex);
    if (m_chunks.empty()) {
      if (m_hold) {
        return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
      }
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    std::string& chunk = m_chunks.front();
    const size_t count = std::min(chunk.size(), o_buffer.size());
    std::ranges::copy(std::as_bytes(std::span(chunk)).first(count),
                      o_buffer.begin());
    chunk.erase(0U, count);
    if (chunk.empty()) {
      m_chunks.pop_front();
    }
    return base::ReadResult{base::READ_STATE_DATA, count};
  }

  void write(const std::span<const std::byte> i_bytes) {
    const std::lock_guard lock(m_mutex);
    std::string text;
    for (const std::byte byte : i_bytes) {
      text.push_back(static_cast<char>(byte));
    }
    m_writes.push_back(std::move(text));
  }

  std::vector<std::string> writes() {
    const std::lock_guard lock(m_mutex);
    return m_writes;
  }

 private:
  std::mutex m_mutex;
  std::deque<std::string> m_chunks;
  std::vector<std::string> m_writes;
  bool m_hold;
};

class FakeStream final : public adb::Stream {
 public:
  explicit FakeStream(std::shared_ptr<Script> i_script)
      : m_script(std::move(i_script)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds /*i_timeout*/) override {
    return m_script->read(o_buffer);
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) override {
    m_script->write(i_bytes);
    return {};
  }

  void cancel() override {}

 private:
  std::shared_ptr<Script> m_script;
};

class FakeServer final : public adb::Transport, public ports::ServerLauncher {
 public:
  explicit FakeServer(const bool i_running) : m_running(i_running) {}

  void accept(std::shared_ptr<Script> i_script) {
    m_scripts.push_back(std::move(i_script));
  }

  uint32_t startCount() const { return m_startCount; }

  std::expected<std::unique_ptr<adb::Stream>, base::Error> open() override {
    if (!m_running || m_scripts.empty()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "connection refused"});
    }
    auto stream = std::make_unique<FakeStream>(std::move(m_scripts.front()));
    m_scripts.pop_front();
    return stream;
  }

  std::expected<void, base::Error> startServer() override {
    ++m_startCount;
    m_running = true;
    return {};
  }

 private:
  std::deque<std::shared_ptr<Script>> m_scripts;
  bool m_running;
  uint32_t m_startCount = 0U;
};

std::vector<std::byte> bytes(const std::string& i_text) {
  const auto view = std::as_bytes(std::span(i_text));
  return {view.begin(), view.end()};
}

std::string packet(const adb::ShellPacketId i_id, const std::string& i_text) {
  const auto bytes =
      adb::ShellPacket::encode(i_id, ::iv::device::bytes(i_text));
  std::string text;
  for (const std::byte byte : bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

}  // namespace

TEST_CASE("AdbDeviceLink: push asks for sync and writes the file") {
  const auto script = std::make_shared<Script>(
      std::vector<std::string>{"OKAYOKAY", std::string("OKAY\0\0\0\0", 8U)});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto pushed = link.push("R1", bytes("jar"), "/data/local/tmp/x.jar");
  CHECK(pushed.has_value());
  const auto writes = script->writes();
  REQUIRE(writes.size() == 3U);
  CHECK(writes[0] == "0011host:transport:R1");
  CHECK(writes[1] == "0005sync:");
  CHECK(writes[2].starts_with("SEND"));
  CHECK(writes[2].find("/data/local/tmp/x.jar,420") != std::string::npos);
  CHECK(writes[2].find("DATAjar") == std::string::npos);  // after its length
  CHECK(writes[2].find("jar") != std::string::npos);
  CHECK(writes[2].find("DONE") != std::string::npos);
}

TEST_CASE("AdbDeviceLink: push reports why the device refused") {
  std::string fail = "FAIL";
  fail.append("\x06\0\0\0", 4U);
  fail += "no way";
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAYOKAY", fail});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto pushed = link.push("R1", bytes("jar"), "/x");
  REQUIRE_FALSE(pushed.has_value());
  CHECK(pushed.error().message == "the device refused the file: no way");
}

TEST_CASE(
    "AdbDeviceLink: run gives what the command writes, from the first byte") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAYOKAYhel", "lo"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  auto source = link.run("R1", "echo hello");
  REQUIRE(source.has_value());
  CHECK(script->writes()[1] == "0010shell:echo hello");
  std::vector<std::byte> buffer(16U);
  std::string text;
  while (true) {
    const auto result = (*source)->read(buffer, std::chrono::milliseconds(10));
    REQUIRE(result.has_value());
    if (result->state != base::READ_STATE_DATA) {
      break;
    }
    for (size_t index = 0U; index < result->size; ++index) {
      text.push_back(static_cast<char>(buffer[index]));
    }
  }
  CHECK(text == "hello");
}

TEST_CASE("AdbDeviceLink: connect to a socket that nothing listens on fails") {
  const auto script = std::make_shared<Script>(std::vector<std::string>{
      "OKAY",
      "FAIL0018closed",
  });
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto channel = link.connect("R1", "scrcpy_1");
  REQUIRE_FALSE(channel.has_value());
  CHECK(script->writes()[1] == "0016localabstract:scrcpy_1");
}

TEST_CASE("AdbDeviceLink: connect gives a channel that reads and writes") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAYOKAY", "\x01"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  auto channel = link.connect("R1", "scrcpy_1");
  REQUIRE(channel.has_value());
  std::vector<std::byte> buffer(4U);
  const auto read = (*channel)->read(buffer, std::chrono::milliseconds(10));
  REQUIRE(read.has_value());
  CHECK(read->size == 1U);
  CHECK((*channel)
            ->write(bytes("ab"), std::chrono::milliseconds(10))
            .has_value());
  CHECK(script->writes().back() == "ab");
}

TEST_CASE("AdbDeviceLink: starts the server when it does not run") {
  const auto script = std::make_shared<Script>(
      std::vector<std::string>{"OKAYOKAY", std::string("OKAY\0\0\0\0", 8U)});
  FakeServer server(false);
  server.accept(script);
  AdbDeviceLink link(server, server, TIMES);

  CHECK(link.push("R1", bytes("x"), "/x").has_value());
  CHECK(server.startCount() == 1U);
}

TEST_CASE(
    "AdbDeviceLink: without a launcher the server's reason is passed on") {
  FakeServer server(false);
  AdbDeviceLink link(server, TIMES);
  const auto pushed = link.push("R1", bytes("x"), "/x");
  REQUIRE_FALSE(pushed.has_value());
  CHECK(pushed.error().message == "connection refused");
  CHECK(server.startCount() == 0U);
}

TEST_CASE("AdbDeviceLink: openShell asks for a shell on a pty, then sizes it") {
  const auto script = std::make_shared<Script>(std::vector<std::string>{
      "OKAYOKAY",
      packet(adb::SHELL_PACKET_ID_STDOUT, "hi"),
      packet(adb::SHELL_PACKET_ID_EXIT, std::string(1U, '\x03')),
  });
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  auto shell =
      link.openShell("R1", ports::ShellSpec{"xterm-256color", 120U, 30U});
  REQUIRE(shell.has_value());
  const auto writes = script->writes();
  REQUIRE(writes.size() == 3U);
  CHECK(writes[1] == "0021shell,v2,TERM=xterm-256color,pty:");
  CHECK(writes[2] == packet(adb::SHELL_PACKET_ID_WINDOW_SIZE, "30x120,0x0"));

  std::vector<std::byte> buffer(64U);
  const auto first = (*shell)->read(buffer, std::chrono::milliseconds(10));
  CHECK(first.size == 2U);
  CHECK_FALSE(first.ended);
  const auto last = (*shell)->read(buffer, std::chrono::milliseconds(10));
  CHECK(last.size == 0U);
  CHECK(last.ended);
  REQUIRE(last.exitCode.has_value());
  CHECK(last.exitCode.value_or(0U) == 3U);
}

TEST_CASE(
    "AdbDeviceLink: a shell reads output that is cut and stderr as stdout") {
  const std::string out = packet(adb::SHELL_PACKET_ID_STDERR, "abcdef");
  const auto script = std::make_shared<Script>(
      std::vector<std::string>{"OKAYOKAY", out.substr(0U, 7U), out.substr(7U)});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  auto shell = link.openShell("R1", {});
  REQUIRE(shell.has_value());
  std::vector<std::byte> buffer(4U);  // smaller than the packet
  std::string text;
  while (true) {
    const auto read = (*shell)->read(buffer, std::chrono::milliseconds(10));
    for (size_t index = 0U; index < read.size; ++index) {
      text.push_back(static_cast<char>(buffer[index]));
    }
    if (read.ended) {
      CHECK_FALSE(read.exitCode.has_value());  // the connection ended
      break;
    }
  }
  CHECK(text == "abcdef");
}

TEST_CASE("AdbDeviceLink: a shell wraps input and sizes in packets") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAYOKAY"}, true);
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  auto shell = link.openShell("R1", {});
  REQUIRE(shell.has_value());
  CHECK((*shell)
            ->write(bytes("ls\r"), std::chrono::milliseconds(10))
            .has_value());
  CHECK((*shell)->resize(100U, 50U).has_value());
  const auto writes = script->writes();
  REQUIRE(writes.size() == 5U);
  CHECK(writes[3] == packet(adb::SHELL_PACKET_ID_STDIN, "ls\r"));
  CHECK(writes[4] == packet(adb::SHELL_PACKET_ID_WINDOW_SIZE, "50x100,0x0"));
  std::vector<std::byte> buffer(8U);
  CHECK((*shell)->read(buffer, std::chrono::milliseconds(5)).timedOut);
}

TEST_CASE("AdbDeviceLink: features lists what the device can do") {
  const auto script = std::make_shared<Script>(
      std::vector<std::string>{"OKAY", "000cshell_v2,cmd"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto features = link.features("R1");
  REQUIRE(features.has_value());
  CHECK(script->writes()[0] == "0017host-serial:R1:features");
  CHECK(features->contains("shell_v2"));
  CHECK(features->contains("cmd"));
  CHECK(features->size() == 2U);
}

TEST_CASE("AdbDeviceLink: features reports a list that is cut") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAY", "000cshell"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  CHECK_FALSE(link.features("R1").has_value());
}

TEST_CASE("AdbDeviceLink: restartAdbd gives the answer of the daemon") {
  const auto script = std::make_shared<Script>(
      std::vector<std::string>{"OKAYOKAY", "restarting adbd as root\n"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto answer = link.restartAdbd("R1", ports::ADBD_USER_ROOT);
  REQUIRE(answer.has_value());
  CHECK(*answer == "restarting adbd as root");
  CHECK(script->writes()[1] == "0005root:");
}

TEST_CASE("AdbDeviceLink: unroot asks for unroot and passes a refusal on") {
  const auto script = std::make_shared<Script>(std::vector<std::string>{
      "OKAYOKAY", "adbd cannot run as root in production builds\n"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto answer = link.restartAdbd("R1", ports::ADBD_USER_SHELL);
  REQUIRE(answer.has_value());
  CHECK(*answer == "adbd cannot run as root in production builds");
  CHECK(script->writes()[1] == "0007unroot:");
}

TEST_CASE(
    "AdbDeviceLink: waitForDevice answers at once for a device that is there") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAYOKAY"});
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto there = link.waitForDevice("R1", std::chrono::milliseconds(50));
  REQUIRE(there.has_value());
  CHECK(*there);
  CHECK(script->writes()[0] == "0022host-serial:R1:wait-for-any-device");
}

TEST_CASE("AdbDeviceLink: waitForDisconnect waits for the second OKAY") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAY", "OKAY"}, true);
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto gone = link.waitForDisconnect("R1", std::chrono::milliseconds(50));
  REQUIRE(gone.has_value());
  CHECK(*gone);
  CHECK(script->writes()[0] == "0026host-serial:R1:wait-for-any-disconnect");
}

TEST_CASE("AdbDeviceLink: a wait that times out gives false") {
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAY"}, true);
  FakeServer server(true);
  server.accept(script);
  AdbDeviceLink link(server, TIMES);

  const auto gone = link.waitForDisconnect("R1", std::chrono::milliseconds(20));
  REQUIRE(gone.has_value());
  CHECK_FALSE(*gone);
}

}  // namespace iv::device
