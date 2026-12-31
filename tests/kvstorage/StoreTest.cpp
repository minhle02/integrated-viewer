#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <string>

#include "MemoryKvBackend.h"
#include "iv/kvstorage/Store.h"

namespace iv::kvstorage {
namespace {

using std::chrono::milliseconds;

constexpr Store::TimePoint START{};

Store::TimePoint at(const int64_t i_milliseconds) {
  return START + milliseconds(i_milliseconds);
}

TEST_CASE("Store: it reads all sections of the backend") {
  MemoryKvBackend backend;
  backend.texts["logcat.ui"] = "version = 2\nwrap = true\nwidths = [10, 20]\n";
  backend.texts["logcat.filters"] = "include = '\\d+'\n";
  const Store store = Store::open(backend);
  CHECK(store.get({"logcat.ui", "wrap"}) == Value{true});
  CHECK(store.get({"logcat.ui", "widths"}) ==
        Value{List{int64_t{10}, int64_t{20}}});
  CHECK(store.get({"logcat.filters", "include"}) == Value{std::string("\\d+")});
  REQUIRE(store.section("logcat.ui") != nullptr);
  CHECK(store.section("logcat.ui")->version() == 2);
  CHECK(store.section("nothing") == nullptr);
  CHECK_FALSE(store.get({"logcat.ui", "missing"}).has_value());
  CHECK_FALSE(store.get({"nothing", "wrap"}).has_value());
}

TEST_CASE("Store: a section that does not parse is set aside and is empty") {
  MemoryKvBackend backend;
  backend.texts["logcat.ui"] = "this is = = not toml";
  backend.texts["logcat.other"] = "a = 1\n";
  const Store store = Store::open(backend);
  CHECK(backend.setAsides == 1);
  CHECK(backend.texts.contains("logcat.ui.bad"));
  CHECK(backend.texts["logcat.ui.bad"] == "this is = = not toml");
  CHECK_FALSE(backend.texts.contains("logcat.ui"));
  REQUIRE(store.section("logcat.ui") != nullptr);
  CHECK(store.section("logcat.ui")->entries().empty());
  CHECK(store.get({"logcat.other", "a"}) == Value{int64_t{1}});
}

TEST_CASE("Store: a section with a bad name is not read") {
  MemoryKvBackend backend;
  backend.texts["Bad Name"] = "a = 1\n";
  backend.texts["logcat.ui.bad"] = "a = 1\n";
  const Store store = Store::open(backend);
  CHECK(store.section("Bad Name") == nullptr);
  CHECK(store.section("logcat.ui.bad") == nullptr);
}

TEST_CASE("Store: getOr gives the default for a missing key or a wrong type") {
  MemoryKvBackend backend;
  backend.texts["a.b"] = "flag = true\ntext = 'x'\nnumber = 7\n";
  const Store store = Store::open(backend);
  CHECK(store.getOr<bool>({"a.b", "flag"}, false));
  CHECK(store.getOr<std::string>({"a.b", "text"}, "d") == "x");
  CHECK(store.getOr<int64_t>({"a.b", "number"}, 0) == 7);
  CHECK(store.getOr<std::string>({"a.b", "number"}, "d") == "d");
  CHECK(store.getOr<bool>({"a.b", "text"}, true));
  CHECK(store.getOr<double>({"a.b", "number"}, 0.5) == 0.5);
  CHECK(store.getOr<int64_t>({"a.b", "missing"}, 9) == 9);
  CHECK(store.getOr<int64_t>({"none", "missing"}, 9) == 9);
}

TEST_CASE("Store: set and get") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "key"}, std::string("value")).has_value());
  CHECK(store.get({"a.b", "key"}) == Value{std::string("value")});
  REQUIRE(store.set({"a.b", "key"}, int64_t{3}).has_value());
  CHECK(store.get({"a.b", "key"}) == Value{int64_t{3}});
  store.remove({"a.b", "key"});
  CHECK_FALSE(store.get({"a.b", "key"}).has_value());
  store.remove({"a.b", "key"});
  store.remove({"nothing", "key"});
}

TEST_CASE("Store: it refuses bad names and the key version") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  CHECK_FALSE(store.set({"a.b", "version"}, int64_t{1}).has_value());
  CHECK_FALSE(store.set({"Bad", "key"}, true).has_value());
  CHECK_FALSE(store.set({"a/b", "key"}, true).has_value());
  CHECK_FALSE(store.set({"a.b", "bad key"}, true).has_value());
  CHECK_FALSE(store.set({"a.b", ""}, true).has_value());
  const auto refused = store.set({"a.b", "version"}, int64_t{1});
  CHECK(refused.error().code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(store.section("a.b") == nullptr);
  store.flush();
  CHECK(backend.saves == 0);
}

TEST_CASE("Store: tick writes only when 0.5 s have passed since the change") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "key"}, true).has_value());
  store.tick(at(1000));  // sees the change
  store.tick(at(1499));
  CHECK(backend.saves == 0);
  store.tick(at(1500));
  CHECK(backend.saves == 1);
  CHECK(backend.texts["a.b"] == "key = true\n");
  store.tick(at(5000));
  CHECK(backend.saves == 1);  // nothing marked
}

TEST_CASE("Store: a change in the time moves the time") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "key"}, int64_t{1}).has_value());
  store.tick(at(0));
  store.tick(at(400));
  REQUIRE(store.set({"a.b", "key"}, int64_t{2}).has_value());
  store.tick(at(450));  // sees the second change
  store.tick(at(900));
  CHECK(backend.saves == 0);
  store.tick(at(950));
  CHECK(backend.saves == 1);
  CHECK(backend.texts["a.b"] == "key = 2\n");
}

TEST_CASE("Store: a set to the same value marks nothing") {
  MemoryKvBackend backend;
  backend.texts["a.b"] = "key = 1\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "key"}, int64_t{1}).has_value());
  store.remove({"a.b", "none"});
  store.setVersion("a.b", 0);
  store.flush();
  CHECK(backend.saves == 0);
}

TEST_CASE("Store: the revision grows at a change only") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  CHECK(store.revision() == 0U);
  REQUIRE(store.set({"ui.theme", "theme"}, std::string("dark")));
  const uint64_t first = store.revision();
  CHECK(first > 0U);
  REQUIRE(store.set({"ui.theme", "theme"}, std::string("dark")));
  store.flush();
  CHECK(store.revision() == first);
  store.remove({"ui.theme", "theme"});
  CHECK(store.revision() > first);
}

TEST_CASE("Store: flush writes all marked sections, and only those") {
  MemoryKvBackend backend;
  backend.texts["a.one"] = "x = 1\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.two", "y"}, int64_t{2}).has_value());
  REQUIRE(store.set({"a.three", "z"}, int64_t{3}).has_value());
  store.flush();
  CHECK(backend.saves == 2);
  CHECK(backend.texts["a.two"] == "y = 2\n");
  CHECK(backend.texts["a.three"] == "z = 3\n");
  CHECK(backend.texts["a.one"] == "x = 1\n");
  store.flush();
  CHECK(backend.saves == 2);
}

TEST_CASE("Store: a write to one section leaves the others") {
  MemoryKvBackend backend;
  backend.texts["a.one"] = "# a comment\nx = 1\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.two", "y"}, true).has_value());
  store.flush();
  CHECK(backend.texts["a.one"] == "# a comment\nx = 1\n");
}

TEST_CASE("Store: a failed save stays marked and is tried again") {
  MemoryKvBackend backend;
  backend.failures = 2;
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "key"}, true).has_value());
  store.tick(at(0));
  store.tick(at(500));  // fails
  CHECK(backend.saves == 0);
  store.tick(at(999));  // too soon
  CHECK(backend.failures == 1);
  store.tick(at(1000));  // fails again
  CHECK(backend.failures == 0);
  store.tick(at(1499));
  CHECK(backend.saves == 0);
  store.tick(at(1500));
  CHECK(backend.saves == 1);
  CHECK(backend.texts["a.b"] == "key = true\n");
}

TEST_CASE("Store: flush that fails leaves the section marked") {
  MemoryKvBackend backend;
  backend.failures = 1;
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "key"}, true).has_value());
  store.flush();
  CHECK(backend.saves == 0);
  store.flush();
  CHECK(backend.saves == 1);
}

TEST_CASE("Store: the version is kept and written") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  store.setVersion("a.b", 4);
  REQUIRE(store.set({"a.b", "key"}, true).has_value());
  store.flush();
  CHECK(backend.texts["a.b"] == "version = 4\nkey = true\n");
  CHECK(store.section("a.b")->version() == 4);
}

TEST_CASE("Store: a key that the store does not know is kept") {
  MemoryKvBackend backend;
  backend.texts["a.b"] = "known = 1\nunknown = 'x'\nwhen = 2024-01-02\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "known"}, int64_t{2}).has_value());
  store.flush();
  CHECK(backend.texts["a.b"] ==
        "known = 2\nunknown = 'x'\nwhen = 2024-01-02\n");
}

TEST_CASE("Store: a section larger than 64 KB is refused") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.b", "small"}, true).has_value());
  const std::string big(Store::MAX_SECTION_BYTES, 'x');
  CHECK_FALSE(store.set({"a.b", "big"}, big).has_value());
  CHECK_FALSE(store.get({"a.b", "big"}).has_value());
  CHECK(store.get({"a.b", "small"}) == Value{true});
  CHECK_FALSE(store.set({"a.fresh", "big"}, big).has_value());
  CHECK(store.section("a.fresh") == nullptr);
  const std::string fits(Store::MAX_SECTION_BYTES - 40U, 'x');
  CHECK(store.set({"a.b", "fits"}, fits).has_value());
}

TEST_CASE("Store: records count toward the size of a section") {
  MemoryKvBackend backend;
  Store store = Store::open(backend);
  const Records big{
      Record{{{"text", std::string(Store::MAX_SECTION_BYTES, 'x')}}}};
  CHECK_FALSE(store.set({"a.b", "rows"}, big).has_value());
  const Records fits{Record{{{"text", std::string(100U, 'x')}}}};
  CHECK(store.set({"a.b", "rows"}, fits).has_value());
  CHECK(store.get({"a.b", "rows"}) == Value{fits});
  store.flush();
  const Store again = Store::open(backend);
  CHECK(again.get({"a.b", "rows"}) == Value{fits});
}

TEST_CASE("Store: a section of the backend can be read again by a new store") {
  MemoryKvBackend backend;
  {
    Store store = Store::open(backend);
    REQUIRE(
        store.set({"a.b", "re"}, std::string(R"X(\d+\s"(\w+)")X")).has_value());
    REQUIRE(store.set({"a.b", "list"}, List{std::string("x"), std::string("y")})
                .has_value());
    store.setVersion("a.b", 2);
    store.flush();
  }
  const Store again = Store::open(backend);
  CHECK(again.get({"a.b", "re"}) == Value{std::string(R"X(\d+\s"(\w+)")X")});
  CHECK(again.get({"a.b", "list"}) ==
        Value{List{std::string("x"), std::string("y")}});
  CHECK(again.section("a.b")->version() == 2);
}

TEST_CASE("Store: two stores that change different keys keep both changes") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "wrap = false\nwidths = [ 1 ]\n";
  Store first = Store::open(backend);
  Store second = Store::open(backend);
  REQUIRE(first.set({"a.ui", "wrap"}, true).has_value());
  REQUIRE(second.set({"a.ui", "widths"}, List{int64_t{5}}).has_value());
  first.flush();
  second.flush();
  CHECK(backend.texts["a.ui"] == "wrap = true\nwidths = [ 5 ]\n");
  // The store that wrote last has the other's change too.
  CHECK(second.get({"a.ui", "wrap"}) == Value{true});
}

TEST_CASE("Store: two stores that change the same key keep the later write") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "wrap = false\n";
  Store first = Store::open(backend);
  Store second = Store::open(backend);
  REQUIRE(first.set({"a.ui", "wrap"}, true).has_value());
  REQUIRE(second.set({"a.ui", "wrap"}, int64_t{3}).has_value());
  first.flush();
  second.flush();
  CHECK(backend.texts["a.ui"] == "wrap = 3\n");
}

TEST_CASE("Store: a removal and an unrelated set both stay") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "one = 1\ntwo = 2\n";
  Store first = Store::open(backend);
  Store second = Store::open(backend);
  first.remove({"a.ui", "one"});
  REQUIRE(second.set({"a.ui", "two"}, int64_t{20}).has_value());
  first.flush();
  second.flush();
  CHECK(backend.texts["a.ui"] == "two = 20\n");
}

TEST_CASE("Store: keys new to the disk go after its keys, in its order") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "z = 1\na = 2\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.ui", "m"}, int64_t{3}).has_value());
  backend.texts["a.ui"] = "z = 1\na = 2\nb = 9\n";
  store.flush();
  CHECK(backend.texts["a.ui"] == "z = 1\na = 2\nb = 9\nm = 3\n");
}

TEST_CASE("Store: a failed save keeps the changes, and the retry merges") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "one = 1\ntwo = 2\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.ui", "one"}, int64_t{10}).has_value());
  backend.failures = 1;
  store.flush();
  CHECK(backend.texts["a.ui"] == "one = 1\ntwo = 2\n");
  backend.texts["a.ui"] = "one = 1\ntwo = 22\n";  // another window
  store.flush();
  CHECK(backend.texts["a.ui"] == "one = 10\ntwo = 22\n");
}

TEST_CASE("Store: the version of a store goes on top of the disk") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "version = 1\nx = 1\n";
  Store store = Store::open(backend);
  store.setVersion("a.ui", 2);
  backend.texts["a.ui"] = "version = 1\nx = 5\n";
  store.flush();
  CHECK(backend.texts["a.ui"] == "version = 2\nx = 5\n");
}

TEST_CASE(
    "Store: a section removed from the disk is made again from the changes") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "one = 1\ntwo = 2\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.ui", "one"}, int64_t{10}).has_value());
  backend.texts.erase("a.ui");
  store.flush();
  CHECK(backend.texts["a.ui"] == "one = 10\n");
}

TEST_CASE(
    "Store: a section that went bad on the disk is set aside, and our copy is "
    "written") {
  MemoryKvBackend backend;
  backend.texts["a.ui"] = "one = 1\n";
  Store store = Store::open(backend);
  REQUIRE(store.set({"a.ui", "one"}, int64_t{10}).has_value());
  backend.texts["a.ui"] = "broken = =";
  store.flush();
  CHECK(backend.texts["a.ui.bad"] == "broken = =");
  CHECK(backend.texts["a.ui"] == "one = 10\n");
}

}  // namespace
}  // namespace iv::kvstorage
