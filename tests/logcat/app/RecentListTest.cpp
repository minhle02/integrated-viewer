#include <catch2/catch_test_macros.hpp>
#include <string>

#include "iv/logcat/app/RecentList.h"

namespace iv::logcat {
namespace {

TEST_CASE("RecentList: a value goes to the top") {
  RecentValues list;
  CHECK(RecentList::pushed(list, "a"));
  CHECK(RecentList::pushed(list, "b"));
  CHECK(list == RecentValues{"b", "a"});
}

TEST_CASE("RecentList: a copy moves to the top") {
  RecentValues list{"c", "b", "a"};
  CHECK(RecentList::pushed(list, "a"));
  CHECK(list == RecentValues{"a", "c", "b"});
}

TEST_CASE("RecentList: the top value again changes nothing") {
  RecentValues list{"b", "a"};
  CHECK_FALSE(RecentList::pushed(list, "b"));
  CHECK(list == RecentValues{"b", "a"});
}

TEST_CASE("RecentList: the 21st value drops the oldest") {
  RecentValues list;
  for (size_t number = 0U; number < RecentList::MAX_COUNT + 1U; ++number) {
    RecentList::pushed(list, std::to_string(number));
  }
  REQUIRE(list.size() == RecentList::MAX_COUNT);
  CHECK(list.front() == "20");
  CHECK(list.back() == "1");
}

TEST_CASE("RecentList: an empty or too long value changes nothing") {
  RecentValues list{"a"};
  CHECK_FALSE(RecentList::pushed(list, ""));
  CHECK_FALSE(
      RecentList::pushed(list, std::string(RecentList::MAX_LENGTH + 1U, 'x')));
  CHECK(list == RecentValues{"a"});
  CHECK(RecentList::pushed(list, std::string(RecentList::MAX_LENGTH, 'x')));
  CHECK(list.size() == 2U);
}

}  // namespace
}  // namespace iv::logcat
