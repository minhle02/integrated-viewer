#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/adb/DeviceListDecoder.h"

namespace iv::adb {
namespace {

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

// "serial=state" for each device, joined with spaces.
std::string textOf(const std::vector<DeviceEntry>& i_devices) {
  std::string text;
  for (const DeviceEntry& device : i_devices) {
    text += (text.empty() ? "" : " ") + device.serial + "=" + device.state;
  }
  return text;
}

// The list that a feed completed, which there must be.
std::vector<DeviceEntry> listOf(
    const std::expected<std::optional<std::vector<DeviceEntry>>, base::Error>&
        i_result) {
  REQUIRE(i_result.has_value());
  REQUIRE(i_result->has_value());
  return i_result->value_or(std::vector<DeviceEntry>{});
}

TEST_CASE("DeviceListDecoder reads a list, however it is cut") {
  const std::string data = "0026abc\tdevice\nemulator-5554\tunauthorized\n";

  for (size_t cut = 0U; cut < data.size(); ++cut) {
    CAPTURE(cut);
    DeviceListDecoder decoder;
    const auto first = decoder.feed(bytesOf(data.substr(0U, cut)));
    REQUIRE(first.has_value());
    CHECK_FALSE(first->has_value());

    const auto second = decoder.feed(bytesOf(data.substr(cut)));
    CHECK(textOf(listOf(second)) == "abc=device emulator-5554=unauthorized");
  }
}

TEST_CASE("DeviceListDecoder gives the newest of several lists") {
  DeviceListDecoder decoder;

  const auto both =
      decoder.feed(bytesOf("000babc\tdevice\n000cabc\toffline\n"));

  CHECK(textOf(listOf(both)) == "abc=offline");
}

TEST_CASE("DeviceListDecoder reads an empty list") {
  DeviceListDecoder decoder;

  const auto none = decoder.feed(bytesOf("0000"));

  CHECK(listOf(none).empty());
}

TEST_CASE("DeviceListDecoder refuses data it does not understand") {
  for (const std::string_view data : {"zzzz", "0006abcdef", "0008\tdevice\n"}) {
    CAPTURE(data);
    DeviceListDecoder decoder;

    CHECK_FALSE(decoder.feed(bytesOf(data)).has_value());
  }
}

}  // namespace
}  // namespace iv::adb
