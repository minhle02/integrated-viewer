#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

#include "iv/host/LogWire.h"
#include "iv/host/VirtualFileWire.h"

namespace iv::host {
namespace {

VirtualFileMessage roundTrip(const VirtualFileMessage& i_message) {
  const auto bytes = VirtualFileWire::encode(i_message);
  const auto decoded = VirtualFileWire::decode(bytes);
  REQUIRE(decoded.has_value());
  REQUIRE(decoded->index() == i_message.index());
  return *decoded;
}

}  // namespace

TEST_CASE("VirtualFileWire: each message goes round", "[host][wire]") {
  SECTION("added") {
    const auto got = std::get<FileAdded>(roundTrip(
        FileAdded{"T1/first.log", "/work/T1/first.log", "T1:00ff:1234"}));
    CHECK(got.name == "T1/first.log");
    CHECK(got.diskPath == "/work/T1/first.log");
    CHECK(got.identity == "T1:00ff:1234");
  }
  SECTION("completed") {
    CHECK(std::get<FileCompleted>(roundTrip(FileCompleted{"T1/a"})).name ==
          "T1/a");
  }
  SECTION("failed") {
    const auto got =
        std::get<FileFailed>(roundTrip(FileFailed{"T1/a", "the zip is bad"}));
    CHECK(got.name == "T1/a");
    CHECK(got.why == "the zip is bad");
  }
  SECTION("removed") {
    CHECK(std::get<FileRemoved>(roundTrip(FileRemoved{"T1/a"})).name == "T1/a");
  }
  SECTION("wanted") {
    CHECK(std::get<FileWanted>(roundTrip(FileWanted{"T1/a"})).name == "T1/a");
  }
}

TEST_CASE("VirtualFileWire: text is not changed", "[host][wire]") {
  // UTF-8, an empty name, and a name with a zero byte in it.
  const std::string odd("a\0b", 3);
  const auto got =
      std::get<FileAdded>(roundTrip(FileAdded{"로그/한글.log", "", odd}));
  CHECK(got.name == "로그/한글.log");
  CHECK(got.diskPath.empty());
  CHECK(got.identity == odd);
}

TEST_CASE("VirtualFileWire: bytes that are not a message are an error",
          "[host][wire]") {
  const auto bytes = VirtualFileWire::encode(FileAdded{"n", "/p", "i"});

  CHECK_FALSE(VirtualFileWire::decode({}).has_value());
  for (size_t length = 0U; length < bytes.size() / 2U; ++length) {
    CHECK_FALSE(
        VirtualFileWire::decode(std::span(bytes).first(length)).has_value());
  }
  const std::vector<std::byte> noise(64U, std::byte{0x5A});
  CHECK_FALSE(VirtualFileWire::decode(noise).has_value());
}

TEST_CASE("VirtualFileWire: a record of the log is not a message about files",
          "[host][wire]") {
  const auto log = LogWire::encode(LogRecord{3U, 1U, "text", 0U});
  CHECK_FALSE(VirtualFileWire::decode(log).has_value());
  const auto files = VirtualFileWire::encode(FileRemoved{"n"});
  CHECK_FALSE(LogWire::decode(files).has_value());
}

TEST_CASE("VirtualFileWire: a changed byte never crashes", "[host][wire]") {
  const auto bytes = VirtualFileWire::encode(FileFailed{"name", "why"});
  bool sawUnknownKind = false;
  for (size_t index = 0U; index < bytes.size(); ++index) {
    for (const auto value : {std::byte{0x00}, std::byte{0xFF}}) {
      auto changed = bytes;
      changed[index] = value;
      const auto decoded = VirtualFileWire::decode(changed);
      if (!decoded && decoded.error().message.contains("kind not known")) {
        sawUnknownKind = true;
      }
    }
  }
  // The byte that says which message it is was one of them.
  CHECK(sawUnknownKind);
}

}  // namespace iv::host
