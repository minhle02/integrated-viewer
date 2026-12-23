#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <thread>

#include "iv/platform/BrowserAsset.h"

// In FakeFetch.js.
extern "C" {
void ivTestServeFolder(const char* i_folder);
void ivTestServeFile(const char* i_path, const char* i_text);
void ivTestServeStatus(const char* i_path, int32_t i_status);
void ivTestFetchedUrls(char* o_target, int32_t i_size);
}

namespace iv::platform {
namespace {

constexpr const char* FOLDER = "/user-plugins/p0";

// Polls until the fetch ends, for at most 2 s.
BrowserAsset::Poll ended(const uint32_t i_id) {
  for (int tries = 0; tries < 2000; ++tries) {
    const BrowserAsset::Poll poll = BrowserAsset::poll(i_id);
    if (poll.state != FETCH_STATE_LOADING) {
      return poll;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return {};
}

std::string fetchedUrls() {
  std::array<char, 1024> text{};
  ivTestFetchedUrls(text.data(), static_cast<int32_t>(text.size()));
  return text.data();
}

}  // namespace

TEST_CASE("BrowserAsset: a folder with no URL is the app's own") {
  ivTestServeFolder(FOLDER);
  CHECK(BrowserAsset::start("/plugins/touch-lab", "data/k.txt") == 0U);
}

TEST_CASE("BrowserAsset: a file of a site's plugin is fetched from its URL") {
  ivTestServeFolder(FOLDER);
  ivTestServeFile("data/keys.txt", "KEY_A 30");
  const uint32_t id = BrowserAsset::start(FOLDER, "data/keys.txt");
  REQUIRE(id != 0U);
  const BrowserAsset::Poll poll = ended(id);
  REQUIRE(poll.state == FETCH_STATE_READY);
  REQUIRE(poll.bytes != nullptr);
  CHECK(std::string(reinterpret_cast<const char*>(poll.bytes), poll.size) ==
        "KEY_A 30");
  std::free(poll.bytes);
  CHECK(fetchedUrls() == "https://site/plugin/data/keys.txt");
  // The fetch is gone once it was taken.
  CHECK(BrowserAsset::poll(id).state == FETCH_STATE_FAILED);
}

TEST_CASE("BrowserAsset: a missing file is not found, an error is failed") {
  ivTestServeFolder(FOLDER);
  ivTestServeStatus("broken", 500);
  CHECK(ended(BrowserAsset::start(FOLDER, "none")).state ==
        FETCH_STATE_NOT_FOUND);
  CHECK(ended(BrowserAsset::start(FOLDER, "broken")).state ==
        FETCH_STATE_FAILED);
}

TEST_CASE("BrowserAsset: a fetch that is dropped is not given") {
  ivTestServeFolder(FOLDER);
  ivTestServeFile("k", "x");
  const uint32_t id = BrowserAsset::start(FOLDER, "k");
  BrowserAsset::drop(id);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  CHECK(BrowserAsset::poll(id).state == FETCH_STATE_FAILED);
}

}  // namespace iv::platform
