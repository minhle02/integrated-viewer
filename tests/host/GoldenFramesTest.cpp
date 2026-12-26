#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "FakePipes.h"
#include "iv/host/FrameReader.h"
#include "iv/host/LogWire.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/wire/StreamWire.h"
#include "iv/logcat/wire/Wire.h"

namespace iv::host {
namespace {

std::string hexOf(const std::vector<std::byte>& i_bytes) {
  static constexpr char DIGITS[] = "0123456789abcdef";
  std::string text;
  for (const std::byte byte : i_bytes) {
    text += DIGITS[static_cast<uint8_t>(byte) >> 4U];
    text += DIGITS[static_cast<uint8_t>(byte) & 0xFU];
  }
  return text;
}

std::vector<std::byte> bytesOfHex(const std::string& i_hex) {
  std::vector<std::byte> bytes;
  for (size_t at = 0U; at + 1U < i_hex.size(); at += 2U) {
    bytes.push_back(
        static_cast<std::byte>(std::stoul(i_hex.substr(at, 2U), nullptr, 16)));
  }
  return bytes;
}

// "label: hex" lines of tests/data/host/frames.hex, which the clients of other
// languages read too. A line that starts with '#' is a comment.
std::map<std::string, std::string> golden() {
  std::map<std::string, std::string> lines;
  std::ifstream file(std::string(IV_TEST_DATA) + "/host/frames.hex");
  REQUIRE(file.is_open());
  std::string line;
  while (std::getline(file, line)) {
    const auto colon = line.find(": ");
    if (line.empty() || line[0] == '#' || colon == std::string::npos) {
      continue;
    }
    lines[line.substr(0U, colon)] = line.substr(colon + 2U);
  }
  return lines;
}

}  // namespace

TEST_CASE("Golden frames: what is written is what the file says, and it reads",
          "[host][golden]") {
  // The messages, and what each is called in the file.
  struct Case {
    std::string label;
    uint8_t kind;
    std::vector<std::byte> payload;
  };
  const std::vector<Case> cases{
      {"engine close session", FRAME_KIND_ENGINE_MESSAGE,
       logcat::Wire::encode(logcat::Request{logcat::CloseSession{}})},
      {"file added", FRAME_KIND_VIRTUAL_FILE_MESSAGE,
       VirtualFileWire::encode(
           FileAdded{"T1/first.log", "/work/T1/first.log", "T1:00ff:1234"})},
      {"file completed", FRAME_KIND_VIRTUAL_FILE_MESSAGE,
       VirtualFileWire::encode(FileCompleted{"T1/first.log"})},
      {"file failed", FRAME_KIND_VIRTUAL_FILE_MESSAGE,
       VirtualFileWire::encode(FileFailed{"T1/first.log", "the zip is bad"})},
      {"file removed", FRAME_KIND_VIRTUAL_FILE_MESSAGE,
       VirtualFileWire::encode(FileRemoved{"T1/first.log"})},
      {"file wanted", FRAME_KIND_VIRTUAL_FILE_MESSAGE,
       VirtualFileWire::encode(FileWanted{"T1/first.log"})},
      {"stream start", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(
           logcat::StartStream{"emulator-5554", 7U, {}})},
      {"stream stop", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(logcat::StopStream{})},
      {"stream retry", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(logcat::RetryDevices{})},
      {"stream devices", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(
           logcat::DeviceList{{{"emulator-5554", ports::DEVICE_STATUS_READY},
                               {"R5CT1234", ports::DEVICE_STATUS_UNAUTHORIZED}},
                              std::nullopt})},
      {"stream devices failed", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(logcat::DeviceList{
           {}, base::Error{base::ERROR_CODE_IO, "no adb server"}})},
      {"stream changed", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(logcat::StreamChanged{
           7U,
           logcat::STREAM_STATUS_RUNNING,
           std::nullopt,
           {ports::VOLUME_ID_CAPTURES, "/captures/logcat-1.log"}})},
      {"stream stopped", FRAME_KIND_STREAM_MESSAGE,
       logcat::StreamWire::encode(logcat::StreamChanged{
           7U,
           logcat::STREAM_STATUS_STOPPED,
           base::Error{base::ERROR_CODE_NOT_FOUND, "no such device"},
           {}})},
      {"log", FRAME_KIND_LOG_MESSAGE,
       LogWire::encode(LogRecord{3U, 1'765'000'000'123U,
                                 "[Main.cpp:12][main] started", 2U})},
  };

  // After a change of the format that is meant, the file is made again with
  // IV_WRITE_GOLDEN=<path of the file> set.
  if (const char* const target = std::getenv("IV_WRITE_GOLDEN")) {
    std::ofstream out(target, std::ios::binary);
    out << "# Frames as the wire has them, in hex, one per line as \"label: "
           "hex\":\n"
           "# [u32 length, little-endian][u8 kind][payload]. The C++ codec "
           "writes\n"
           "# and reads them, and so do the clients of other languages. See\n"
           "# docs/features/remote-engine/DESIGN.md, \"The wire format\".\n";
    for (const Case& one : cases) {
      out << one.label << ": " << hexOf(frameBytes(one.kind, one.payload))
          << "\n";
    }
  }

  const auto lines = golden();
  for (const Case& one : cases) {
    INFO(one.label);
    const auto frame = frameBytes(one.kind, one.payload);
    const auto found = lines.find(one.label);
    REQUIRE(found != lines.end());
    CHECK(found->second == hexOf(frame));

    // And the file's own bytes read as the frame they say.
    FrameReader reader;
    REQUIRE(reader.feed(bytesOfHex(found->second)).has_value());
    const auto next = reader.next();
    REQUIRE(next.has_value());
    const Frame got = next.value_or(Frame{});
    CHECK(got.kind == one.kind);
    CHECK(got.payload == one.payload);
  }
}

}  // namespace iv::host
