#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "iv/platform/StdioPipes.h"

namespace iv::platform {
namespace {

struct Pipe {
  int readEnd = -1;
  int writeEnd = -1;

  Pipe() {
    std::array<int, 2> ends{};
    REQUIRE(::pipe(ends.data()) == 0);
    readEnd = ends[0];
    writeEnd = ends[1];
  }
  Pipe(const Pipe&) = delete;
  Pipe& operator=(const Pipe&) = delete;
  ~Pipe() {
    if (readEnd >= 0) {
      ::close(readEnd);
    }
    if (writeEnd >= 0) {
      ::close(writeEnd);
    }
  }
  void closeRead() {
    ::close(readEnd);
    readEnd = -1;
  }
  void closeWrite() {
    ::close(writeEnd);
    writeEnd = -1;
  }
};

std::string readAll(const int i_fd) {
  std::string text;
  std::array<char, 256> buffer{};
  while (true) {
    const ssize_t got = ::read(i_fd, buffer.data(), buffer.size());
    if (got <= 0) {
      return text;
    }
    text.append(buffer.data(), static_cast<size_t>(got));
  }
}

}  // namespace

TEST_CASE("StdioPipes: what is written is read, whatever the size",
          "[platform][pipes]") {
  Pipe pipe;
  StdioPipes pipes({pipe.readEnd, pipe.writeEnd});

  // Far more than a pipe holds, so a write must go on after a short one.
  std::vector<std::byte> sent(4'194'304U);
  for (size_t index = 0U; index < sent.size(); ++index) {
    sent[index] = static_cast<std::byte>(index * 31U);
  }
  // Catch's assertions belong to one thread: this one only takes the answer.
  bool written = false;
  std::thread writer([&] {
    written = pipes.write(sent).has_value();
    pipe.closeWrite();
  });
  std::vector<std::byte> got;
  std::vector<std::byte> buffer(10'000U);
  while (true) {
    const auto read = pipes.read(buffer);
    REQUIRE(read.has_value());
    if (*read == 0U) {
      break;
    }
    const auto part = std::span(buffer).first(*read);
    got.insert(got.end(), part.begin(), part.end());
  }
  writer.join();
  CHECK(written);
  CHECK(got == sent);
}

TEST_CASE("StdioPipes: the end of the pipe is a read of nothing",
          "[platform][pipes]") {
  Pipe pipe;
  StdioPipes pipes({pipe.readEnd, pipe.writeEnd});
  const std::array<std::byte, 3> bytes{std::byte{1}, std::byte{2},
                                       std::byte{3}};
  REQUIRE(pipes.write(bytes).has_value());
  pipe.closeWrite();
  std::array<std::byte, 16> buffer{};
  CHECK(pipes.read(buffer).value() == 3U);
  CHECK(pipes.read(buffer).value() == 0U);
}

TEST_CASE("StdioPipes: cancel wakes a read that waits, and later reads",
          "[platform][pipes]") {
  const Pipe pipe;  // nothing is ever written
  StdioPipes pipes({pipe.readEnd, pipe.writeEnd});
  std::optional<size_t> woken;
  std::thread reader([&] {
    std::array<std::byte, 16> buffer{};
    if (const auto read = pipes.read(buffer)) {
      woken = *read;
    }
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  pipes.cancel();
  reader.join();
  CHECK(woken == 0U);

  std::array<std::byte, 16> buffer{};
  CHECK(pipes.read(buffer).value() == 0U);
  pipes.cancel();  // again: no harm
  CHECK(pipes.read(buffer).value() == 0U);
}

TEST_CASE("StdioPipes: a write to a closed pipe is an error",
          "[platform][pipes]") {
  // The error is only seen if SIGPIPE does not kill the test: takeOver, which
  // is tried below, ignores it.
  Pipe pipe;
  ::signal(SIGPIPE, SIG_IGN);
  StdioPipes pipes({pipe.readEnd, pipe.writeEnd});
  pipe.closeRead();
  const std::array<std::byte, 1> byte{std::byte{1}};
  const auto written = pipes.write(byte);
  REQUIRE_FALSE(written.has_value());
  CHECK(written.error().code == base::ERROR_CODE_IO);
}

// takeOver changes the descriptors of the process, so it is tried in a child
// that is started for it.
TEST_CASE("StdioPipes: takeOver keeps stdout for frames only",
          "[platform][pipes]") {
  Pipe standardIn;
  Pipe standardOut;
  Pipe standardError;
  std::fflush(nullptr);

  const pid_t child = ::fork();
  REQUIRE(child >= 0);
  if (child == 0) {
    // What a host gives its program.
    ::dup2(standardIn.readEnd, 0);
    ::dup2(standardOut.writeEnd, 1);
    ::dup2(standardError.writeEnd, 2);
    ::close(standardIn.writeEnd);
    ::close(standardOut.readEnd);
    ::close(standardError.readEnd);

    auto pipes = StdioPipes::takeOver();
    if (!pipes) {
      ::_exit(10);
    }
    // A stray print goes to stderr.
    if (::write(1, "stray\n", 6) != 6) {
      ::_exit(11);
    }
    // What the host said is read from stdin as it was.
    std::array<std::byte, 16> buffer{};
    const auto got = (*pipes)->read(buffer);
    if (!got || *got != 5U) {
      ::_exit(11);
    }
    // The old stdin is empty now.
    char byte = 0;
    if (::read(0, &byte, 1) != 0) {
      ::_exit(12);
    }
    // Frames still reach the host's pipe.
    const std::array<std::byte, 5> frame{std::byte{'F'}, std::byte{'R'},
                                         std::byte{'A'}, std::byte{'M'},
                                         std::byte{'E'}};
    if (!(*pipes)->write(frame)) {
      ::_exit(13);
    }
    // A pipe that is closed is an error of the write, not the end of the child.
    Pipe closed;
    closed.closeRead();
    if (::write(closed.writeEnd, "x", 1) != -1) {
      ::_exit(14);
    }
    ::_exit(0);
  }

  standardIn.closeRead();
  standardOut.closeWrite();
  standardError.closeWrite();
  REQUIRE(::write(standardIn.writeEnd, "hello", 5) == 5);
  standardIn.closeWrite();

  CHECK(readAll(standardOut.readEnd) == "FRAME");
  CHECK(readAll(standardError.readEnd) == "stray\n");
  int status = 0;
  REQUIRE(::waitpid(child, &status, 0) == child);
  REQUIRE(WIFEXITED(status));
  CHECK(WEXITSTATUS(status) == 0);
}

}  // namespace iv::platform
