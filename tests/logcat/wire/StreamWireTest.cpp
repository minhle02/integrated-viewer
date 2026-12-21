#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/wire/StreamWire.h"

namespace iv::logcat {
namespace {

StreamRequest requestBack(const StreamRequest& i_request) {
  const auto decoded = StreamWire::decode(StreamWire::encode(i_request));
  REQUIRE(decoded.has_value());
  REQUIRE(std::holds_alternative<StreamRequest>(*decoded));
  return std::get<StreamRequest>(*decoded);
}

StreamEvent eventBack(const StreamEvent& i_event) {
  const auto decoded = StreamWire::decode(StreamWire::encode(i_event));
  REQUIRE(decoded.has_value());
  REQUIRE(std::holds_alternative<StreamEvent>(*decoded));
  return std::get<StreamEvent>(*decoded);
}

}  // namespace

TEST_CASE("StreamWire: each request goes round", "[wire][stream]") {
  SECTION("start") {
    const auto got = std::get<StartStream>(requestBack(
        StartStream{"emulator-5554", 18'446'744'073'709'551'615U, {}}));
    CHECK(got.serial == "emulator-5554");
    CHECK(got.ticket == 18'446'744'073'709'551'615U);
  }
  SECTION("start, joining a capture") {
    const auto got = std::get<StartStream>(requestBack(StartStream{
        "abc", 2U,
        ports::FileRef{ports::VOLUME_ID_CAPTURES,
                       std::filesystem::path("/captures/logcat-1.log")}}));
    REQUIRE(got.join.has_value());
    CHECK(got.join.value_or(ports::FileRef{}) ==
          ports::FileRef{ports::VOLUME_ID_CAPTURES,
                         std::filesystem::path("/captures/logcat-1.log")});
    CHECK_FALSE(std::get<StartStream>(requestBack(StartStream{"abc", 2U, {}}))
                    .join.has_value());
  }
  SECTION("stop and retry") {
    CHECK(std::holds_alternative<StopStream>(requestBack(StopStream{})));
    CHECK(std::holds_alternative<RetryDevices>(requestBack(RetryDevices{})));
  }
}

TEST_CASE("StreamWire: a list of devices goes round", "[wire][stream]") {
  SECTION("each status, in order") {
    DeviceList list;
    for (uint8_t status = 0U; status < ports::DEVICE_STATUS_MAX; ++status) {
      list.devices.push_back({"serial-" + std::to_string(status),
                              static_cast<ports::DeviceStatus>(status)});
    }
    const auto got = std::get<DeviceList>(eventBack(list));
    REQUIRE(got.devices.size() == list.devices.size());
    for (size_t index = 0U; index < got.devices.size(); ++index) {
      CHECK(got.devices[index].serial == list.devices[index].serial);
      CHECK(got.devices[index].status == list.devices[index].status);
    }
    CHECK_FALSE(got.error.has_value());
  }
  SECTION("none, and why") {
    const auto got = std::get<DeviceList>(eventBack(DeviceList{
        {}, base::Error{base::ERROR_CODE_IO, "the adb server is not there"}}));
    CHECK(got.devices.empty());
    REQUIRE(got.error.has_value());
    const base::Error error = got.error.value_or(base::Error{});
    CHECK(error.code == base::ERROR_CODE_IO);
    CHECK(error.message == "the adb server is not there");
  }
}

TEST_CASE("StreamWire: a change of a stream goes round", "[wire][stream]") {
  SECTION("each state of a join") {
    for (uint8_t join = 0U; join < JOIN_STATE_MAX; ++join) {
      StreamChanged changed;
      changed.ticket = 7U;
      changed.join = static_cast<JoinState>(join);
      CHECK(std::get<StreamChanged>(eventBack(changed)).join == changed.join);
    }
  }
  SECTION("with its file") {
    StreamChanged changed;
    changed.ticket = 7U;
    changed.status = STREAM_STATUS_RUNNING;
    changed.file = {ports::VOLUME_ID_CAPTURES,
                    std::filesystem::path("/captures/logcat-1.log")};
    const auto got = std::get<StreamChanged>(eventBack(changed));
    CHECK(got.ticket == 7U);
    CHECK(got.status == STREAM_STATUS_RUNNING);
    CHECK(got.file == changed.file);
    CHECK_FALSE(got.error.has_value());
  }
  SECTION("without a file, and why") {
    StreamChanged changed;
    changed.ticket = 2U;
    changed.status = STREAM_STATUS_STOPPED;
    changed.error = base::Error{base::ERROR_CODE_NOT_FOUND, "no such device"};
    const auto got = std::get<StreamChanged>(eventBack(changed));
    CHECK(got.file.path.empty());
    REQUIRE(got.error.has_value());
    const base::Error error = got.error.value_or(base::Error{});
    CHECK(error.code == base::ERROR_CODE_NOT_FOUND);
    CHECK(error.message == "no such device");
  }
  SECTION("every status") {
    for (uint8_t status = 0U; status < STREAM_STATUS_MAX; ++status) {
      StreamChanged changed;
      changed.status = static_cast<StreamStatus>(status);
      CHECK(std::get<StreamChanged>(eventBack(changed)).status ==
            changed.status);
    }
  }
}

TEST_CASE("StreamWire: text is not changed", "[wire][stream]") {
  std::string odd = "로그 \xF0\x9F\x93\xB1 with a \n and a NUL ";
  odd.push_back('\0');
  odd += " in it";
  const auto got = std::get<StartStream>(requestBack(StartStream{odd, 1U, {}}));
  CHECK(got.serial == odd);
  const std::filesystem::path path(std::u8string(u8"/캡처/한글.log"));
  StreamChanged changed;
  changed.file = {ports::VOLUME_ID_CAPTURES, path};
  CHECK(std::get<StreamChanged>(eventBack(changed)).file.path == path);
}

TEST_CASE("StreamWire: bytes that are not a message are an error",
          "[wire][stream]") {
  const auto good = StreamWire::encode(StartStream{"serial", 1U, {}});
  CHECK_FALSE(StreamWire::decode({}).has_value());
  const std::vector<std::byte> junk(40U, std::byte{0x41});
  CHECK_FALSE(StreamWire::decode(junk).has_value());
  for (const size_t keep : {size_t{4U}, good.size() / 2U, good.size() - 12U}) {
    const std::vector<std::byte> cut(
        good.begin(), good.begin() + static_cast<ptrdiff_t>(keep));
    CHECK_FALSE(StreamWire::decode(cut).has_value());
  }
}

TEST_CASE("StreamWire: a value of an enum that is not known is an error",
          "[wire][stream]") {
  // The status is one byte of the table (a status that is the default is not
  // written): change each byte, and see that one of them is a status that is
  // not known.
  StreamChanged running;
  running.status = STREAM_STATUS_RUNNING;
  const auto bytes = StreamWire::encode(running);
  bool sawStatus = false;
  for (size_t index = 0U; index < bytes.size(); ++index) {
    auto changed = bytes;
    changed[index] = std::byte{0x7F};
    const auto decoded = StreamWire::decode(changed);
    if (!decoded && decoded.error().message.contains("no such")) {
      sawStatus = true;
    }
  }
  CHECK(sawStatus);
}

TEST_CASE("StreamWire: a changed byte never crashes", "[wire][stream]") {
  DeviceList list;
  list.devices = {{"a", ports::DEVICE_STATUS_READY},
                  {"b", ports::DEVICE_STATUS_OFFLINE}};
  list.error = base::Error{base::ERROR_CODE_IO, "why"};
  for (const auto& bytes :
       {StreamWire::encode(list), StreamWire::encode(StartStream{"s", 3U, {}}),
        StreamWire::encode(StreamChanged{})}) {
    for (size_t index = 0U; index < bytes.size(); ++index) {
      for (const auto value : {std::byte{0x00}, std::byte{0xFF}}) {
        auto changed = bytes;
        changed[index] = value;
        const auto decoded = StreamWire::decode(changed);
        CHECK((decoded.has_value() || !decoded.error().message.empty()));
      }
    }
  }
}

}  // namespace iv::logcat
