#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "iv/adb/ServiceName.h"
#include "iv/adb/ShellPacket.h"

namespace iv::adb {
namespace {

std::vector<std::byte> bytesOf(const std::string& i_text) {
  const auto view = std::as_bytes(std::span(i_text));
  return {view.begin(), view.end()};
}

std::string textOf(const std::vector<std::byte>& i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

}  // namespace

TEST_CASE("ShellPacket: a packet is its id, its length and its data") {
  const auto bytes =
      ShellPacket::encode(SHELL_PACKET_ID_STDIN, bytesOf("ls\r"));
  REQUIRE(bytes.size() == 8U);
  CHECK(bytes[0] == std::byte{0});
  CHECK(bytes[1] == std::byte{3});
  CHECK(bytes[2] == std::byte{0});
  CHECK(bytes[3] == std::byte{0});
  CHECK(bytes[4] == std::byte{0});
  CHECK(textOf({bytes.begin() + 5, bytes.end()}) == "ls\r");
}

TEST_CASE("ShellPacket: an empty stdin packet has a length of zero") {
  const auto bytes = ShellPacket::encode(SHELL_PACKET_ID_STDIN, {});
  CHECK(bytes.size() == 5U);
  ShellPacketReader reader;
  reader.feed(bytes);
  const auto packet = reader.next();
  REQUIRE(packet.has_value());
  CHECK(packet.value_or(ShellPacketData{}).id == SHELL_PACKET_ID_STDIN);
  CHECK(packet.value_or(ShellPacketData{}).data.empty());
  CHECK_FALSE(reader.next().has_value());
}

TEST_CASE("ShellPacket: the window size packet gives rows, then columns") {
  const auto bytes = ShellPacket::windowSize(132U, 40U);
  CHECK(bytes[0] == std::byte{5});
  CHECK(textOf({bytes.begin() + 5, bytes.end()}) == "40x132,0x0");
}

TEST_CASE("ShellPacket: a long packet has a length over one byte") {
  const std::vector<std::byte> data(300U, std::byte{'a'});
  const auto bytes = ShellPacket::encode(SHELL_PACKET_ID_STDOUT, data);
  CHECK(bytes[1] == std::byte{0x2C});
  CHECK(bytes[2] == std::byte{0x01});
  ShellPacketReader reader;
  reader.feed(bytes);
  const auto packet = reader.next();
  REQUIRE(packet.has_value());
  CHECK(packet.value_or(ShellPacketData{}).data.size() == 300U);
}

TEST_CASE("ShellPacketReader: each id is read") {
  ShellPacketReader reader;
  for (uint8_t id = 0U; id < SHELL_PACKET_ID_MAX; ++id) {
    const std::vector<std::byte> data = {std::byte{7}};
    reader.feed(ShellPacket::encode(static_cast<ShellPacketId>(id), data));
    const auto packet = reader.next();
    REQUIRE(packet.has_value());
    CHECK(static_cast<uint8_t>(packet.value_or(ShellPacketData{}).id) == id);
    CHECK(packet.value_or(ShellPacketData{}).data == data);
  }
}

TEST_CASE("ShellPacketReader: a packet cut at any place is read whole") {
  const auto whole =
      ShellPacket::encode(SHELL_PACKET_ID_STDOUT, bytesOf("hello"));
  for (size_t cut = 0U; cut <= whole.size(); ++cut) {
    ShellPacketReader reader;
    reader.feed(std::span(whole).first(cut));
    if (cut < whole.size()) {
      CHECK_FALSE(reader.next().has_value());
    }
    reader.feed(std::span(whole).subspan(cut));
    const auto packet = reader.next();
    REQUIRE(packet.has_value());
    CHECK(textOf(packet.value_or(ShellPacketData{}).data) == "hello");
    CHECK_FALSE(reader.next().has_value());
  }
}

TEST_CASE("ShellPacketReader: two packets in one read come out in order") {
  ShellPacketReader reader;
  auto both = ShellPacket::encode(SHELL_PACKET_ID_STDOUT, bytesOf("one"));
  const auto second = ShellPacket::encode(SHELL_PACKET_ID_EXIT,
                                          std::vector<std::byte>{std::byte{3}});
  both.insert(both.end(), second.begin(), second.end());
  reader.feed(both);
  const auto first = reader.next();
  REQUIRE(first.has_value());
  CHECK(textOf(first.value_or(ShellPacketData{}).data) == "one");
  const auto exit = reader.next();
  REQUIRE(exit.has_value());
  CHECK(exit.value_or(ShellPacketData{}).id == SHELL_PACKET_ID_EXIT);
  CHECK(exit.value_or(ShellPacketData{}).data.front() == std::byte{3});
}

TEST_CASE("ShellPacketReader: an unknown id is skipped") {
  ShellPacketReader reader;
  auto bytes = ShellPacket::encode(SHELL_PACKET_ID_STDOUT, bytesOf("x"));
  bytes[0] = std::byte{99};
  const auto after = ShellPacket::encode(SHELL_PACKET_ID_STDOUT, bytesOf("y"));
  bytes.insert(bytes.end(), after.begin(), after.end());
  reader.feed(bytes);
  const auto packet = reader.next();
  REQUIRE(packet.has_value());
  CHECK(textOf(packet.value_or(ShellPacketData{}).data) == "y");
}

TEST_CASE("ServiceName: the names of the shell services") {
  CHECK(ServiceName::shellPty("xterm-256color") ==
        "shell,v2,TERM=xterm-256color,pty:");
  CHECK(ServiceName::features("R1") == "host-serial:R1:features");
  CHECK(ServiceName::root() == "root:");
  CHECK(ServiceName::unroot() == "unroot:");
  CHECK(ServiceName::waitForDisconnect("R1") ==
        "host-serial:R1:wait-for-any-disconnect");
  CHECK(ServiceName::waitForDevice("R1") ==
        "host-serial:R1:wait-for-any-device");
}

}  // namespace iv::adb
