#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <future>
#include <string>
#include <vector>

#include "iv/platform/BrowserRemote.h"
#include "iv/platform/RemoteFilePicker.h"
#include "iv/platform/RemoteHostFiles.h"

// In FakeRemote.js.
extern "C" {
void ivTestAddRemote();
void ivTestAddBareRemote();
void ivTestRemoveRemote();
void ivTestSetOpenFilesAtStart(int i_mode);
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

TEST_CASE("RemoteFilePicker: opens files at start only for the value true") {
  ivTestAddRemote();
  CHECK_FALSE(RemoteFilePicker::openFilesAtStart());
  ivTestSetOpenFilesAtStart(1);
  CHECK(RemoteFilePicker::openFilesAtStart());
  ivTestSetOpenFilesAtStart(2);
  CHECK_FALSE(RemoteFilePicker::openFilesAtStart());
  ivTestSetOpenFilesAtStart(3);
  CHECK_FALSE(RemoteFilePicker::openFilesAtStart());
  ivTestSetOpenFilesAtStart(0);
  CHECK_FALSE(RemoteFilePicker::openFilesAtStart());
  ivTestRemoveRemote();
  CHECK_FALSE(RemoteFilePicker::openFilesAtStart());
}

TEST_CASE("RemoteHostFiles: offered only as far as the page's host offers") {
  ivTestRemoveRemote();
  CHECK_FALSE(RemoteHostFiles::offersList());
  CHECK_FALSE(RemoteHostFiles::offersSave());
  CHECK(RemoteHostFiles::rootFolder().empty());

  ivTestAddBareRemote();
  CHECK_FALSE(RemoteHostFiles::offersList());
  CHECK_FALSE(RemoteHostFiles::offersSave());

  ivTestAddRemote();
  CHECK(RemoteHostFiles::offersList());
  CHECK(RemoteHostFiles::offersSave());
  CHECK(RemoteHostFiles::rootFolder() == "T1");
}

TEST_CASE("RemoteHostFiles: lists a folder of the host") {
  ivTestAddRemote();
  std::promise<std::expected<std::vector<RemoteEntry>, base::Error>> listed;
  RemoteHostFiles files;
  files.list("T1", [&listed](auto i_result) {
    listed.set_value(std::move(i_result));
  });
  auto result = listed.get_future();
  REQUIRE(result.wait_for(10s) == std::future_status::ready);
  const auto entries = result.get();
  REQUIRE(entries.has_value());
  REQUIRE(entries->size() == 2U);
  CHECK((*entries)[0].name == "T1/log01");
  CHECK_FALSE((*entries)[0].folder);
  CHECK((*entries)[0].size == 5000000000ULL);  // more than 32 bits
  CHECK((*entries)[1].name.u8string() == u8"T1/로그");
  CHECK((*entries)[1].folder);
  CHECK((*entries)[1].size == 0U);
}

TEST_CASE("RemoteHostFiles: a listing the host refuses is an error") {
  ivTestAddRemote();
  std::promise<std::expected<std::vector<RemoteEntry>, base::Error>> listed;
  RemoteHostFiles files;
  files.list("T2", [&listed](auto i_result) {
    listed.set_value(std::move(i_result));
  });
  auto result = listed.get_future();
  REQUIRE(result.wait_for(10s) == std::future_status::ready);
  const auto entries = result.get();
  REQUIRE_FALSE(entries.has_value());
  CHECK(entries.error().message == "no folder T2");
}

TEST_CASE("RemoteHostFiles: a page without a listing says so") {
  ivTestAddBareRemote();
  std::promise<std::expected<std::vector<RemoteEntry>, base::Error>> listed;
  RemoteHostFiles files;
  files.list("T1", [&listed](auto i_result) {
    listed.set_value(std::move(i_result));
  });
  auto result = listed.get_future();
  REQUIRE(result.wait_for(10s) == std::future_status::ready);
  CHECK_FALSE(result.get().has_value());
}

TEST_CASE("RemoteHostFiles: saves names in the order given, under a name") {
  ivTestAddRemote();
  RemoteHostFiles files;

  std::promise<std::expected<void, base::Error>> ok;
  files.save({"T1/a", "T1/b"}, "ok.log", [&ok](auto i_result) {
    ok.set_value(std::move(i_result));
  });
  auto started = ok.get_future();
  REQUIRE(started.wait_for(10s) == std::future_status::ready);
  CHECK(started.get().has_value());

  // The fake refuses with what it was given.
  std::promise<std::expected<void, base::Error>> refused;
  files.save({"T1/b", std::filesystem::path(u8"T1/로그")}, "combined.log",
             [&refused](auto i_result) {
               refused.set_value(std::move(i_result));
             });
  auto refusal = refused.get_future();
  REQUIRE(refusal.wait_for(10s) == std::future_status::ready);
  const auto result = refusal.get();
  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().message == "T1/b|T1/로그 as combined.log");
}

}  // namespace
}  // namespace iv::platform
