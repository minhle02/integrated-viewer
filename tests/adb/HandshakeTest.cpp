#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/adb/Handshake.h"
#include "iv/adb/ServiceName.h"

namespace iv::adb {
namespace {

std::span<const std::byte> bytesOf(const std::string_view i_text) {
  return std::as_bytes(std::span(i_text));
}

std::string textOf(const std::span<const std::byte> i_bytes) {
  std::string text;
  for (const std::byte byte : i_bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

// What a handshake sent, what it left over and how it ended.
struct Exchange {
  std::vector<std::string> requests;
  std::string data;
  std::string error;
  bool done = false;
};

// Gives i_reply to a handshake in two parts, cut at i_cut, answering each
// request as it is made.
Exchange runCut(const std::vector<std::string>& i_services,
                const std::string_view i_reply, const size_t i_cut) {
  Handshake handshake(i_services);
  Exchange exchange;
  const auto send = [&handshake, &exchange] {
    if (!handshake.request().empty()) {
      exchange.requests.push_back(textOf(handshake.request()));
      handshake.requestSent();
    }
  };
  send();
  for (std::string_view part :
       {i_reply.substr(0U, i_cut), i_reply.substr(i_cut)}) {
    while (!part.empty() && !handshake.isDone()) {
      const auto used = handshake.feed(bytesOf(part));
      if (!used) {
        exchange.error = used.error().message;
        return exchange;
      }
      part.remove_prefix(*used);
      send();
    }
    if (handshake.isDone()) {
      exchange.data += part;
    }
  }
  exchange.done = handshake.isDone();
  return exchange;
}

TEST_CASE("Handshake asks for each service in turn") {
  const std::vector<std::string> services{ServiceName::transport("abc"),
                                          ServiceName::logcat()};
  const std::string reply = "OKAYOKAY11-29 first bytes of the log";

  // The reply may arrive cut anywhere.
  for (size_t cut = 0U; cut <= reply.size(); ++cut) {
    CAPTURE(cut);
    const Exchange exchange = runCut(services, reply, cut);

    REQUIRE(exchange.done);
    CHECK(exchange.requests ==
          std::vector<std::string>{"0012host:transport:abc",
                                   "001eexec:logcat -v threadtime -T 1"});
    CHECK(exchange.data == "11-29 first bytes of the log");
  }
}

TEST_CASE("Handshake gives the server's reason for refusing") {
  const std::vector<std::string> services{ServiceName::transport("abc"),
                                          ServiceName::logcat()};
  const std::string reply = "FAIL0016device 'abc' not found";

  for (size_t cut = 0U; cut <= reply.size(); ++cut) {
    CAPTURE(cut);
    const Exchange exchange = runCut(services, reply, cut);

    CHECK_FALSE(exchange.done);
    CHECK(exchange.error == "device 'abc' not found");
    CHECK(exchange.requests.size() == 1U);  // the second is never asked for
  }
}

TEST_CASE("Handshake refuses a reply it does not understand") {
  for (const std::string_view reply :
       {"NOPE", "FAILzzzzoops", "FAIL0000", "HTTP/1.1 400 Bad Request"}) {
    CAPTURE(reply);
    const Exchange exchange = runCut({"host:version"}, reply, reply.size());

    CHECK_FALSE(exchange.done);
    CHECK_FALSE(exchange.error.empty());
  }
}

TEST_CASE("Handshake gives the same error again") {
  Handshake handshake({"host:version"});
  handshake.requestSent();
  REQUIRE_FALSE(handshake.feed(bytesOf("NOPE")).has_value());

  CHECK_FALSE(handshake.feed(bytesOf("OKAY")).has_value());
  CHECK_FALSE(handshake.isDone());
  CHECK(handshake.request().empty());
}

TEST_CASE("Handshake is not done while a reply is cut off") {
  for (const std::string_view reply : {"", "OKA", "FAIL00", "FAIL0004ab"}) {
    CAPTURE(reply);
    const Exchange exchange = runCut({"host:version"}, reply, 0U);

    CHECK_FALSE(exchange.done);
    CHECK(exchange.error.empty());
  }
}

TEST_CASE("Handshake rejects a service name it cannot write") {
  Handshake handshake({std::string(70000U, 'x')});

  CHECK(handshake.request().empty());
  CHECK_FALSE(handshake.feed(bytesOf("OKAY")).has_value());
}

}  // namespace
}  // namespace iv::adb
