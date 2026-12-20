#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "RelayKvBackend.h"
#include "iv/kvstorage/Store.h"
#include "iv/ports/KvBackend.h"

namespace iv::webview {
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

// Each text with a zero byte after it.
std::string zeroTerminated(const std::vector<std::string_view>& i_texts) {
  std::string bytes;
  for (const std::string_view text : i_texts) {
    bytes += text;
    bytes.push_back('\0');
  }
  return bytes;
}

// What the page sent to the extension.
struct Sent {
  std::string section;
  std::optional<std::string> text;

  bool operator==(const Sent&) const = default;
};

RelayKvBackend backendOf(RelayKvBackend::Sections i_sections,
                         std::vector<Sent>& o_sent) {
  return RelayKvBackend(
      std::move(i_sections),
      [&o_sent](const std::string_view i_section,
                const std::optional<std::string_view>& i_text) {
        o_sent.push_back(
            {std::string(i_section),
             i_text ? std::optional<std::string>(*i_text) : std::nullopt});
      });
}

TEST_CASE("RelayKvBackend: sections come from the bytes of the page") {
  const std::string bytes =
      zeroTerminated({"a.one", "x = 1\n", "a.two", "", "a.three", "y = 2\n"});
  const auto sections = RelayKvBackend::sectionsOf(bytes);
  CHECK(sections.size() == 3U);
  CHECK(sections.at("a.one") == "x = 1\n");
  CHECK(sections.at("a.two").empty());
  CHECK(sections.at("a.three") == "y = 2\n");
}

TEST_CASE(
    "RelayKvBackend: bytes that end in the middle drop the last section") {
  CHECK(RelayKvBackend::sectionsOf({}).empty());
  CHECK(RelayKvBackend::sectionsOf(zeroTerminated({"a.one"})).empty());
  CHECK(RelayKvBackend::sectionsOf(zeroTerminated({"a.one"}) + "text").empty());
  const auto sections =
      RelayKvBackend::sectionsOf(zeroTerminated({"a.one", "x", "b.two"}) + "y");
  CHECK(sections.size() == 1U);
}

TEST_CASE("RelayKvBackend: it lists and loads what the extension gave") {
  std::vector<Sent> sent;
  RelayKvBackend backend = backendOf(
      {{"a.one", "x = 1\n"}, {"a.two", "y = 2\n"}, {"a.two.bad", "z"}}, sent);
  auto names = backend.list();
  std::ranges::sort(names);
  CHECK(names == std::vector<std::string>{"a.one", "a.two"});
  CHECK(textOf(backend, "a.one") == "x = 1\n");
  CHECK_FALSE(backend.load("a.none")->has_value());
  CHECK(sent.empty());
}

TEST_CASE("RelayKvBackend: a save is sent, and is then loaded") {
  std::vector<Sent> sent;
  RelayKvBackend backend = backendOf({}, sent);
  REQUIRE(backend.save({.name = "a.one", .text = "x = 1\n"}).has_value());
  CHECK(sent == std::vector<Sent>{{"a.one", "x = 1\n"}});
  CHECK(textOf(backend, "a.one") == "x = 1\n");
}

TEST_CASE(
    "RelayKvBackend: setAside sends the text as .bad, and drops the section") {
  std::vector<Sent> sent;
  RelayKvBackend backend = backendOf({{"a.one", "bad = = 1\n"}}, sent);
  backend.setAside("a.one");
  CHECK(sent == std::vector<Sent>{{"a.one.bad", "bad = = 1\n"},
                                  {"a.one", std::nullopt}});
  CHECK(backend.list().empty());
  backend.setAside("a.none");
  CHECK(sent.size() == 2U);
}

TEST_CASE(
    "RelayKvBackend: a store over it reads what was given and sends what "
    "changes") {
  std::vector<Sent> sent;
  RelayKvBackend backend =
      backendOf({{"a.one", "x = 1\n"}, {"a.two", "no toml = ="}}, sent);
  kvstorage::Store store = kvstorage::Store::open(backend);
  CHECK(store.get({"a.one", "x"}) == kvstorage::Value{int64_t{1}});
  CHECK(sent == std::vector<Sent>{{"a.two.bad", "no toml = ="},
                                  {"a.two", std::nullopt}});
  sent.clear();
  REQUIRE(store.set({"a.one", "x"}, int64_t{2}).has_value());
  CHECK(sent.empty());  // not yet: 0.5 s
  store.flush();
  CHECK(sent == std::vector<Sent>{{"a.one", "x = 2\n"}});
}

TEST_CASE(
    "RelayKvBackend: stored changes what a load gives, and sends nothing") {
  std::vector<Sent> sent;
  RelayKvBackend backend = backendOf({{"a.one", "x = 1\n"}}, sent);
  backend.stored("a.one", std::string_view("x = 5\n"));
  CHECK(textOf(backend, "a.one") == "x = 5\n");
  backend.stored(zeroTerminated({"a.two"}) + "y = 2\n", true);
  CHECK(textOf(backend, "a.two") == "y = 2\n");
  backend.stored(zeroTerminated({"a.one"}), false);
  CHECK(textOf(backend, "a.one") == "<none>");
  backend.stored("no zero byte", true);
  CHECK(backend.list() == std::vector<std::string>{"a.two"});
  CHECK(sent.empty());
}

TEST_CASE(
    "RelayKvBackend: two pages that change other keys of one section keep "
    "both changes") {
  // The extension: it keeps each section, and tells the other page.
  std::vector<Sent> fromFirst;
  std::vector<Sent> fromSecond;
  RelayKvBackend first = backendOf({{"a.ui", "one = 1\ntwo = 2\n"}}, fromFirst);
  RelayKvBackend second =
      backendOf({{"a.ui", "one = 1\ntwo = 2\n"}}, fromSecond);
  kvstorage::Store firstStore = kvstorage::Store::open(first);
  kvstorage::Store secondStore = kvstorage::Store::open(second);

  REQUIRE(firstStore.set({"a.ui", "one"}, int64_t{10}).has_value());
  firstStore.flush();
  REQUIRE(fromFirst.size() == 1U);
  second.stored(fromFirst[0].section, fromFirst[0].text);

  REQUIRE(secondStore.set({"a.ui", "two"}, int64_t{20}).has_value());
  secondStore.flush();
  REQUIRE(fromSecond.size() == 1U);
  CHECK(fromSecond[0].text ==
        std::optional<std::string>("one = 10\ntwo = 20\n"));
}

}  // namespace
}  // namespace iv::webview
