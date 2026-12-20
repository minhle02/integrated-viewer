#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "iv/adb/ServiceName.h"
#include "iv/adb/SyncPush.h"

namespace iv::adb {
namespace {

std::vector<std::byte> bytesOf(const std::string_view i_text) {
  std::vector<std::byte> bytes;
  for (const char letter : i_text) {
    bytes.push_back(static_cast<std::byte>(letter));
  }
  return bytes;
}

std::string textOf(const std::vector<std::byte>& i_bytes, const size_t i_at,
                   const size_t i_size) {
  std::string text;
  for (size_t index = i_at; index < i_at + i_size; ++index) {
    text.push_back(static_cast<char>(i_bytes[index]));
  }
  return text;
}

uint32_t numberAt(const std::vector<std::byte>& i_bytes, const size_t i_at) {
  uint32_t value = 0U;
  for (size_t index = 0U; index < 4U; ++index) {
    value |= static_cast<uint32_t>(i_bytes[i_at + index]) << (8U * index);
  }
  return value;
}

}  // namespace

TEST_CASE("ServiceName: the names of the services of a copy and a command") {
  CHECK(ServiceName::sync() == "sync:");
  CHECK(ServiceName::shell("ls /") == "shell:ls /");
  CHECK(ServiceName::localAbstract("scrcpy_0a") == "localabstract:scrcpy_0a");
}

TEST_CASE("SyncPush: a file of no bytes is SEND and DONE") {
  const auto out = SyncPush::encode("/data/f", 0644, {}, 1234U);
  // 8 + "/data/f,420", then 8.
  REQUIRE(out.size() == 8U + 11U + 8U);
  CHECK(textOf(out, 0U, 4U) == "SEND");
  CHECK(numberAt(out, 4U) == 11U);
  CHECK(textOf(out, 8U, 11U) == "/data/f,420");
  CHECK(textOf(out, 19U, 4U) == "DONE");
  CHECK(numberAt(out, 23U) == 1234U);
}

TEST_CASE("SyncPush: a file of 64 KiB is one DATA") {
  const std::vector<std::byte> file(SyncPush::MAX_DATA, std::byte{7});
  const auto out = SyncPush::encode("/f", 0644, file, 5U);
  const size_t send = 8U + 6U;  // "/f,420"
  REQUIRE(out.size() == send + 8U + SyncPush::MAX_DATA + 8U);
  CHECK(textOf(out, send, 4U) == "DATA");
  CHECK(numberAt(out, send + 4U) == SyncPush::MAX_DATA);
  CHECK(textOf(out, out.size() - 8U, 4U) == "DONE");
}

TEST_CASE("SyncPush: a file of 64 KiB and a byte is two DATA") {
  const std::vector<std::byte> file(SyncPush::MAX_DATA + 1U, std::byte{7});
  const auto out = SyncPush::encode("/f", 0644, file, 5U);
  const size_t first = 8U + 6U;
  REQUIRE(out.size() == first + (8U + SyncPush::MAX_DATA) + (8U + 1U) + 8U);
  CHECK(numberAt(out, first + 4U) == SyncPush::MAX_DATA);
  const size_t second = first + 8U + SyncPush::MAX_DATA;
  CHECK(textOf(out, second, 4U) == "DATA");
  CHECK(numberAt(out, second + 4U) == 1U);
  CHECK(textOf(out, second + 9U, 4U) == "DONE");
}

TEST_CASE("SyncPush: the answer OKAY is a success") {
  const auto answer = SyncPush::reply(bytesOf(std::string("OKAY\0\0\0\0", 8U)));
  if (!answer.has_value()) {
    FAIL("no answer");
    return;
  }
  CHECK(answer.value().has_value());
}

TEST_CASE("SyncPush: the answer FAIL gives the reason") {
  std::string text = "FAIL";
  text.append("\x07\0\0\0", 4U);
  text += "no room";
  const auto answer = SyncPush::reply(bytesOf(text));
  if (!answer.has_value()) {
    FAIL("no answer");
    return;
  }
  REQUIRE_FALSE(answer.value().has_value());
  CHECK(answer.value().error().message ==
        "the device refused the file: no room");
}

TEST_CASE("SyncPush: an answer that is not whole gives nothing yet") {
  CHECK_FALSE(SyncPush::reply(bytesOf("OKA")).has_value());
  std::string text = "FAIL";
  text.append("\x07\0\0\0", 4U);
  text += "no ro";
  CHECK_FALSE(SyncPush::reply(bytesOf(text)).has_value());
}

TEST_CASE("SyncPush: an answer that is neither is an error") {
  const auto answer = SyncPush::reply(bytesOf("WHAT1234"));
  if (!answer.has_value()) {
    FAIL("no answer");
    return;
  }
  CHECK_FALSE(answer.value().has_value());
}

}  // namespace iv::adb
