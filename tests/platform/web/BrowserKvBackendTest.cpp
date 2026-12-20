#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "iv/platform/BrowserKvBackend.h"
#include "iv/ports/KvBackend.h"

// In FakeLocalStorage.js. Referring to them puts the fake in place.
extern "C" {
void ivTestStorageClear();
void ivTestStoragePut(const char* i_key, const char* i_value);
int32_t ivTestStorageHas(const char* i_key);
void ivTestStorageBlock(int32_t i_blocked);
}

namespace iv::platform {
namespace {

// The text of a section, or "<none>" if there is none or it cannot be read.
std::string textOf(ports::KvBackend& o_backend,
                   const std::string_view i_section) {
  const auto loaded = o_backend.load(i_section);
  if (!loaded.has_value()) {
    return "<none>";
  }
  if (!loaded->has_value()) {
    return "<none>";
  }
  return **loaded;
}

constexpr const char* PREFIX = "iv:default:";

// An empty localStorage for the test, and its backend.
class Page {
 public:
  Page() : m_backend(PREFIX) {
    ivTestStorageBlock(0);
    ivTestStorageClear();
  }

  BrowserKvBackend& backend() { return m_backend; }

 private:
  BrowserKvBackend m_backend;
};

TEST_CASE("BrowserKvBackend: a section is saved as an entry with the prefix") {
  Page page;
  REQUIRE(page.backend()
              .save({.name = "logcat.ui", .text = "a = 1\n"})
              .has_value());
  CHECK(ivTestStorageHas("iv:default:logcat.ui") == 1);
  const auto loaded = page.backend().load("logcat.ui");
  REQUIRE(loaded.has_value());
  CHECK(*loaded == std::optional<std::string>("a = 1\n"));
}

TEST_CASE("BrowserKvBackend: a section that is not there is none") {
  Page page;
  const auto loaded = page.backend().load("logcat.ui");
  REQUIRE(loaded.has_value());
  CHECK_FALSE(loaded->has_value());
  CHECK(page.backend().list().empty());
}

TEST_CASE("BrowserKvBackend: a save replaces the text") {
  Page page;
  REQUIRE(
      page.backend().save({.name = "a.b", .text = "one = 1\n"}).has_value());
  REQUIRE(
      page.backend().save({.name = "a.b", .text = "two = 2\n"}).has_value());
  CHECK(textOf(page.backend(), "a.b") == "two = 2\n");
}

TEST_CASE("BrowserKvBackend: text keeps its characters") {
  Page page;
  const std::string text = "a = '\\d+'\nb = \"\xE6\x97\xA5\xE6\x9C\xAC\"\n";
  REQUIRE(page.backend().save({.name = "a.b", .text = text}).has_value());
  CHECK(textOf(page.backend(), "a.b") == text);
}

TEST_CASE("BrowserKvBackend: a long text is read whole") {
  Page page;
  std::string text;
  while (text.size() < 4500U) {
    text += "key = 'a longer value than the first buffer holds'\n";
  }
  REQUIRE(page.backend().save({.name = "a.b", .text = text}).has_value());
  CHECK(textOf(page.backend(), "a.b") == text);
}

TEST_CASE("BrowserKvBackend: it lists its own sections only") {
  Page page;
  REQUIRE(
      page.backend().save({.name = "a.one", .text = "x = 1\n"}).has_value());
  REQUIRE(
      page.backend().save({.name = "a.two", .text = "x = 2\n"}).has_value());
  ivTestStoragePut("iv:default:a.two.bad", "x = = 2\n");
  ivTestStoragePut("iv:other:a.three", "x = 3\n");
  ivTestStoragePut("unrelated", "x");
  std::vector<std::string> names = page.backend().list();
  std::ranges::sort(names);
  CHECK(names == std::vector<std::string>{"a.one", "a.two"});
}

TEST_CASE("BrowserKvBackend: setAside moves the text to a .bad entry") {
  Page page;
  ivTestStoragePut("iv:default:a.b", "bad = = 1\n");
  page.backend().setAside("a.b");
  CHECK(ivTestStorageHas("iv:default:a.b") == 0);
  CHECK(ivTestStorageHas("iv:default:a.b.bad") == 1);
  CHECK(page.backend().list().empty());
  page.backend().setAside("a.none");  // nothing to do
  CHECK(ivTestStorageHas("iv:default:a.none.bad") == 0);
}

TEST_CASE(
    "BrowserKvBackend: a full localStorage fails the save and keeps the old") {
  Page page;
  REQUIRE(
      page.backend().save({.name = "a.b", .text = "old = 1\n"}).has_value());
  const auto failed =
      page.backend().save({.name = "a.b", .text = std::string(6000U, 'x')});
  REQUIRE_FALSE(failed.has_value());
  CHECK(failed.error().code == base::ERROR_CODE_IO);
  CHECK(failed.error().message.find("QuotaExceededError") != std::string::npos);
  CHECK(textOf(page.backend(), "a.b") == "old = 1\n");
}

TEST_CASE("BrowserKvBackend: a localStorage that is blocked gives errors") {
  Page page;
  REQUIRE(
      page.backend().save({.name = "a.b", .text = "old = 1\n"}).has_value());
  ivTestStorageBlock(1);
  CHECK_FALSE(
      page.backend().save({.name = "a.b", .text = "new = 1\n"}).has_value());
  CHECK_FALSE(page.backend().load("a.b").has_value());
  CHECK(page.backend().list().empty());
  ivTestStorageBlock(0);
  CHECK(textOf(page.backend(), "a.b") == "old = 1\n");
}

}  // namespace
}  // namespace iv::platform
