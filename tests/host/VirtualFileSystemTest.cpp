#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <future>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "TempFolder.h"
#include "iv/host/VirtualFileSystem.h"

namespace iv::host {
namespace {

using namespace std::chrono_literals;

// What an open gave, read whole, or its error. It runs on threads of its own as
// well as the test's, and Catch2's assertions are for the test's alone, so a
// failure to read is returned as text for the test to compare.
std::string readAll(
    std::expected<std::unique_ptr<ports::ByteSource>, base::Error> i_source) {
  if (!i_source) {
    return "error: " + i_source.error().message;
  }
  std::string text(static_cast<size_t>((*i_source)->size()), '\0');
  const auto count = (*i_source)->read(
      0U, std::as_writable_bytes(std::span(text.data(), text.size())));
  if (!count) {
    return "error reading: " + count.error().message;
  }
  text.resize(*count);
  return text;
}

TEST_CASE("VirtualFileSystem: the identity is there before the file") {
  VirtualFileSystem files;
  files.add("T1/a.log", {"/nowhere/a.log", "T1:1234:99"});

  const auto identity = files.identity("T1/a.log");
  REQUIRE(identity.has_value());
  CHECK(*identity == "T1:1234:99");
  CHECK(files.identity("./T1/../T1/a.log").value_or("") == "T1:1234:99");
  CHECK_FALSE(files.identity("T1/b.log").has_value());
  CHECK_FALSE(files.open("T1/b.log").has_value());
}

TEST_CASE("VirtualFileSystem: open tells the host, and waits for the file") {
  const TempFolder folder;
  VirtualFileSystem files;
  std::promise<std::string> asked;
  files.onOpen([&asked](const std::filesystem::path& i_name) {
    asked.set_value(i_name.generic_string());
  });
  files.add("a.log", {folder.path() / "a.log", "a"});

  auto opened = std::async(std::launch::async,
                           [&files] { return readAll(files.open("a.log")); });
  // The host is told, and the open waits while the file is on its way.
  auto wanted = asked.get_future();
  REQUIRE(wanted.wait_for(5s) == std::future_status::ready);
  CHECK(wanted.get() == "a.log");
  CHECK(opened.wait_for(50ms) == std::future_status::timeout);

  folder.write("a.log", "one\ntwo\n");
  CHECK(files.complete("a.log"));
  REQUIRE(opened.wait_for(5s) == std::future_status::ready);
  CHECK(opened.get() == "one\ntwo\n");

  // Complete already: no wait.
  CHECK(readAll(files.open("a.log")) == "one\ntwo\n");
}

TEST_CASE("VirtualFileSystem: fail and remove end a wait with their error") {
  VirtualFileSystem files;
  files.add("failed.log", {"/nowhere/failed.log", "f"});
  files.add("removed.log", {"/nowhere/removed.log", "r"});

  auto failed = std::async(std::launch::async, [&files] {
    return readAll(files.open("failed.log"));
  });
  auto removed = std::async(std::launch::async, [&files] {
    return readAll(files.open("removed.log"));
  });
  std::this_thread::sleep_for(20ms);
  CHECK(files.fail("failed.log",
                   base::Error{base::ERROR_CODE_IO, "cannot decrypt"}));
  CHECK(files.remove("removed.log"));

  REQUIRE(failed.wait_for(5s) == std::future_status::ready);
  CHECK(failed.get() == "error: cannot decrypt");
  REQUIRE(removed.wait_for(5s) == std::future_status::ready);
  CHECK(removed.get().starts_with("error: the host no longer serves"));
  CHECK_FALSE(files.identity("removed.log").has_value());
  CHECK_FALSE(files.complete("never-added.log"));
}

TEST_CASE("VirtualFileSystem: a timeout, or a stop, ends a wait") {
  VirtualFileSystem timed(20ms);
  timed.add("slow.log", {"/nowhere/slow.log", "s"});
  CHECK(readAll(timed.open("slow.log")).ends_with("did not come in time"));

  VirtualFileSystem files;
  files.add("slow.log", {"/nowhere/slow.log", "s"});
  std::stop_source stop;
  auto opened = std::async(std::launch::async, [&files, &stop] {
    return readAll(files.open("slow.log", stop.get_token()));
  });
  CHECK(opened.wait_for(20ms) == std::future_status::timeout);
  stop.request_stop();
  REQUIRE(opened.wait_for(5s) == std::future_status::ready);
  CHECK(opened.get().starts_with("error: the engine stopped waiting"));
}

TEST_CASE("VirtualFileSystem: a name added again starts over") {
  const TempFolder folder;
  VirtualFileSystem files;
  files.add("a.log", {folder.write("old.log", "old\n"), "1"});
  files.complete("a.log");
  files.add("a.log", {folder.write("new.log", "new\n"), "2"});

  CHECK(files.identity("a.log").value_or("") == "2");
  CHECK(files.complete("a.log"));
  CHECK(readAll(files.open("a.log")) == "new\n");
}

TEST_CASE("VirtualFileSystem: an error of the disk does not name its path") {
  VirtualFileSystem files;
  files.add("T1/gone.log", {"/secret/place/gone.log", "T1:1"});
  files.complete("T1/gone.log");
  const auto opened = files.open("T1/gone.log");
  REQUIRE_FALSE(opened.has_value());
  CHECK(opened.error().message == "cannot open the file T1/gone.log");
  CHECK_FALSE(opened.error().message.contains("secret"));
}

}  // namespace
}  // namespace iv::host
