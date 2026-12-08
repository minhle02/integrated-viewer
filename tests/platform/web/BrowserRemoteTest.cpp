#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <future>
#include <string>
#include <vector>

#include "iv/platform/BrowserRemote.h"
#include "iv/platform/RemoteFilePicker.h"

// In FakeRemote.js.
extern "C" {
void ivTestAddRemote();
void ivTestRemoveRemote();
}

namespace iv::platform {
namespace {

using namespace std::chrono_literals;

TEST_CASE("BrowserRemote: offered only by a page that has window.ivRemote") {
  ivTestRemoveRemote();
  CHECK_FALSE(BrowserRemote::isOffered());
  ivTestAddRemote();
  CHECK(BrowserRemote::isOffered());
}

TEST_CASE("BrowserRemote: sends messages, and is given what comes back") {
  ivTestAddRemote();
  std::promise<std::vector<std::byte>> received;
  std::promise<std::string> lost;
  {
    BrowserRemote remote;
    remote.listen(
        [&received](const std::span<const std::byte> i_message) {
          received.set_value({i_message.begin(), i_message.end()});
        },
        [&lost](const std::string& i_why) { lost.set_value(i_why); });

    remote.send(std::vector{std::byte{1}, std::byte{2}, std::byte{3}});
    auto back = received.get_future();
    REQUIRE(back.wait_for(10s) == std::future_status::ready);
    CHECK(back.get() == std::vector{std::byte{3}, std::byte{2}, std::byte{1}});

    remote.send(std::vector{std::byte{0}});
    auto why = lost.get_future();
    REQUIRE(why.wait_for(10s) == std::future_status::ready);
    CHECK(why.get() == "the host went away");
  }
}

TEST_CASE("RemoteFilePicker: the names the page's host gives") {
  ivTestAddRemote();
  std::promise<std::vector<std::filesystem::path>> chosen;
  RemoteFilePicker picker;
  picker.choose([&chosen](std::vector<std::filesystem::path> i_names) {
    chosen.set_value(std::move(i_names));
  });
  auto names = chosen.get_future();
  REQUIRE(names.wait_for(10s) == std::future_status::ready);
  const std::vector<std::filesystem::path> got = names.get();
  REQUIRE(got.size() == 2U);
  CHECK(got[0] == "T1/log01");
  CHECK(got[1].u8string() == u8"T1/로그02");
}

}  // namespace
}  // namespace iv::platform
