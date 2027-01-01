// The rules of the time filter's text: what the user types, and the labels.

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/app/time/TimeText.h"

namespace iv::logcat {
namespace {

const std::vector<std::string>& logDays() {
  static const std::vector<std::string> days = {"11-20", "11-21", "11-22"};
  return days;
}

// The limits that the entries mean, in full, or the error.
std::string read(const TimeEntries& i_entries,
                 const std::vector<std::string>& i_days = logDays()) {
  const auto choice = TimeText::read(i_entries, i_days);
  return choice ? TimeText::full(choice->limits) : choice.error().text;
}

TimeLimits limits(const std::string_view i_from, const std::string_view i_to) {
  return {TimeText::parse(i_from), TimeText::parse(i_to)};
}

TEST_CASE("A short time starts at its first moment and ends at its last") {
  struct Case {
    std::string_view typed;
    std::string_view from;
    std::string_view to;
  };
  for (const Case& each : {
           Case{"14:05", "14:05:00.000", "14:05:59.999"},
           Case{" 9 ", "09:00:00.000", "09:59:59.999"},
           Case{"14:05:07", "14:05:07.000", "14:05:07.999"},
           Case{"14:05:07.1", "14:05:07.100", "14:05:07.199"},
           Case{"14:05:07.12", "14:05:07.120", "14:05:07.129"},
           Case{"14:05:07.123", "14:05:07.123", "14:05:07.123"},
           Case{"", "00:00:00.000", "23:59:59.999"},
       }) {
    CAPTURE(each.typed);
    const std::string typed(each.typed);
    CHECK(read({{"11-20", typed}, {}}) ==
          "From 11-20 " + std::string(each.from));
    CHECK(read({{}, {"11-20", typed}}) ==
          "Up to 11-20 " + std::string(each.to));
  }
}

TEST_CASE("What is not a time is said of its limit") {
  for (const char* const typed :
       {"24", "14:5", "14:60", "14:05:60", "14:05:07.", "14:05:07.1234",
        "14.05", "x", "14:05x", "14:", ":05", "140"}) {
    CAPTURE(typed);
    const auto from = TimeText::read({{"11-20", typed}, {}}, logDays());
    REQUIRE_FALSE(from.has_value());
    CHECK(from.error().side == TIME_SIDE_FROM);
    CHECK(from.error().text == "From is not a time. Example: 14:05");
    CHECK(read({{}, {"11-20", typed}}) == "To is not a time. Example: 14:05");
  }
}

TEST_CASE("A time with no day takes one of the log") {
  // Of the other limit first.
  CHECK(read({{"", "14:05"}, {"11-21", "15"}}) ==
        "From 11-21 14:05:00.000 to 11-21 15:59:59.999");
  CHECK(read({{"11-21", ""}, {"", "15"}}) ==
        "From 11-21 00:00:00.000 to 11-21 15:59:59.999");
  CHECK(read({{"", "14:05"}, {"", "15"}}) ==
        "From 11-20 14:05:00.000 to 11-22 15:59:59.999");
  CHECK(read({{"", "14:05"}, {}}, {}) == "From needs a day of the log");
  CHECK(read({}).empty());
}

TEST_CASE("A whole timestamp is read as a day and a time") {
  CHECK(TimeText::readStamp("11-20 14:05:06.163") ==
        TimeEntry{"11-20", "14:05:06.163"});
  CHECK(TimeText::readStamp(" \t2026-11-20 14:05:06\r\n") ==
        TimeEntry{"2026-11-20", "14:05:06"});
  // The time filter goes to the millisecond.
  CHECK(TimeText::readStamp("11-20 14:05:06.163123") ==
        TimeEntry{"11-20", "14:05:06.163"});
  for (const char* const text :
       {"", "14:05:06.163", "11-20", "11-20 14:05", "11-20 24:05:06",
        "11-20-14:05:06", "9:0511-20 14:05:06.163", "11-20 14:05:06.1639:05",
        "x"}) {
    CAPTURE(text);
    CHECK_FALSE(TimeText::readStamp(text).has_value());
  }
  CHECK(TimeText::isBlank(""));
  CHECK(TimeText::isBlank(" \t\r\n"));
  CHECK_FALSE(TimeText::isBlank(" 9 "));
}

TEST_CASE("The order of the limits is that of the log") {
  CHECK(read({{"11-22", ""}, {"11-20", ""}}) == "From is later than To");
  CHECK(read({{"11-20", "15"}, {"11-20", "14"}}) == "From is later than To");
  CHECK(read({{"11-20", "23:50"}, {"11-21", "00:10"}}) ==
        "From 11-20 23:50:00.000 to 11-21 00:10:59.999");
  // Over the end of a year, and a day that the log has not shown yet.
  CHECK(read({{"12-31", ""}, {"01-01", ""}}, {"12-31", "01-01"}) ==
        "From 12-31 00:00:00.000 to 01-01 23:59:59.999");
  CHECK(read({{"01-01", ""}, {"12-31", ""}}, {"12-31", "01-01"}) ==
        "From is later than To");
  CHECK(read({{"11-22", ""}, {"11-20", ""}}, {}) ==
        "From 11-22 00:00:00.000 to 11-20 23:59:59.999");
}

TEST_CASE("The label is short, and seconds show only inside a minute") {
  struct Case {
    std::string_view from;
    std::string_view to;
    std::string_view label;
  };
  for (const Case& each : {
           Case{"", "", ""},
           Case{"11-20 14:05:00.000", "11-20 14:10:59.999", "14:05\u201314:10"},
           Case{"11-20 00:00:00.000", "11-20 23:59:59.999", "11-20"},
           Case{"11-20 23:50:00.000", "11-22 00:10:59.999", "11-20\u201311-22"},
           Case{"2026-12-31 23:50:00.000", "2027-01-01 00:10:59.999",
                "12-31\u201301-01"},
           Case{"11-20 14:05:00.000", "", "from 14:05"},
           Case{"11-20 00:00:00.000", "", "from 11-20"},
           Case{"", "11-20 14:05:59.999", "to 14:05"},
           Case{"", "11-20 23:59:59.999", "to 11-20"},
           Case{"11-20 14:05:00.000", "11-20 14:05:59.999", "14:05"},
           Case{"11-20 14:05:03.000", "11-20 14:05:10.999",
                "14:05:03\u201314:05:10"},
       }) {
    CAPTURE(each.label);
    CHECK(TimeText::label(limits(each.from, each.to)) == each.label);
  }
}

TEST_CASE("Limits go round as entries, and as text") {
  const TimeLimits sent =
      limits("2026-11-20 14:05:00.000", "2026-11-21 00:10:07.999");
  const TimeEntries entries = TimeText::entries(sent);
  CHECK(entries.from == TimeEntry{"2026-11-20", "14:05"});
  CHECK(entries.to == TimeEntry{"2026-11-21", "00:10:07"});
  const auto back = TimeText::read(entries, {});
  REQUIRE(back.has_value());
  CHECK(back->limits == sent);

  // A whole day needs no time, and a limit in between needs all of it.
  CHECK(TimeText::entries(limits("11-20 00:00:00.000", "11-20 23:59:59.999")) ==
        TimeEntries{{"11-20", ""}, {"11-20", ""}});
  CHECK(TimeText::entries(limits("11-20 00:00:00.001", "")).from.clock ==
        "00:00:00.001");
  CHECK_FALSE(TimeText::parse("11-20").has_value());
  CHECK_FALSE(TimeText::parse("14:05:00.000 11-20").has_value());
}

}  // namespace
}  // namespace iv::logcat
