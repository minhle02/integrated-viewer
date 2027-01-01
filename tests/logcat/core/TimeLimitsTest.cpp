#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <format>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/BlockTimes.h"
#include "iv/logcat/core/TimeLimits.h"
#include "support/Required.h"

namespace iv::logcat {
namespace {

using testsupport::Required;

// "MM-DD HH:MM:SS.mmm", with or without a year.
TimePoint at(const std::string_view i_text) {
  const size_t space = i_text.find(' ');
  return Required::of(
      TimePoints::read({i_text.substr(0U, space), i_text.substr(space + 1U)}));
}

}  // namespace

TEST_CASE("TimePoints reads the times a log writes") {
  CHECK(at("11-20 14:05:06.007") == TimePoint{0U, 1120U, 50'706'007});
  CHECK(at("2026-11-20 00:00:00.000") == TimePoint{2026U, 1120U, 0});
  CHECK(at("11-20 00:00:01.123456") == TimePoint{0U, 1120U, 1123});
  CHECK(at("11-20 00:00:01") == TimePoint{0U, 1120U, 1000});
  CHECK(at("11-20 00:00:01.5") == TimePoint{0U, 1120U, 1500});
  CHECK_FALSE(TimePoints::read({"", ""}).has_value());
  CHECK_FALSE(TimePoints::read({"11-20", "14:05"}).has_value());
  CHECK_FALSE(TimePoints::read({"11-20", "14:61:00.000"}).has_value());
  CHECK_FALSE(TimePoints::read({"11-20", "14:01:00,000"}).has_value());
  CHECK_FALSE(TimePoints::read({"1120", "14:01:00.000"}).has_value());
  CHECK_FALSE(TimePoints::read({"ab-cd", "14:01:00.000"}).has_value());
}

TEST_CASE("TimeLimits has both of its ends") {
  const TimeLimits limits{at("11-20 23:50:00.000"), at("11-21 00:10:00.999")};
  CHECK(limits.contains(at("11-20 23:50:00.000")));
  CHECK(limits.contains(at("11-21 00:10:00.999")));
  CHECK_FALSE(limits.contains(at("11-20 23:49:59.999")));
  CHECK_FALSE(limits.contains(at("11-21 00:10:01.000")));
  CHECK_FALSE(limits.contains(at("11-21 23:55:00.000")));

  const TimeLimits from{at("11-20 12:00:00.000"), std::nullopt};
  CHECK(from.contains(at("12-31 00:00:00.000")));
  CHECK_FALSE(from.contains(at("11-20 11:59:59.999")));
  const TimeLimits to{std::nullopt, at("11-20 12:00:00.000")};
  CHECK(to.contains(at("01-01 00:00:00.000")));
  CHECK_FALSE(to.contains(at("11-20 12:00:00.001")));
}

TEST_CASE("TimeLimits: the end of a year, and logs that write the year") {
  const TimeLimits newYear{at("12-31 23:00:00.000"), at("01-01 01:00:00.000")};
  CHECK(newYear.contains(at("12-31 23:30:00.000")));
  CHECK(newYear.contains(at("01-01 00:30:00.000")));
  CHECK_FALSE(newYear.contains(at("01-01 01:30:00.000")));
  CHECK_FALSE(newYear.contains(at("12-31 22:30:00.000")));

  const TimeLimits years{at("2026-12-31 23:00:00.000"),
                         at("2027-01-01 01:00:00.000")};
  CHECK(years.contains(at("2026-12-31 23:30:00.000")));
  CHECK_FALSE(years.contains(at("2025-12-31 23:30:00.000")));
  // A line with no year is compared without it.
  CHECK(years.contains(at("12-31 23:30:00.000")));
}

TEST_CASE("BlockTimes: what it says of a block is what its lines say") {
  const uint32_t seed = GENERATE(range(0U, 10U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  const auto pick = [&random](const uint32_t i_count) {
    return static_cast<uint32_t>(random() % i_count);
  };
  const std::vector<std::string> days{"12-30", "12-31", "01-01"};
  uint32_t none = 0U;
  uint32_t all = 0U;
  for (uint32_t round = 0U; round < 500U; ++round) {
    CAPTURE(round);
    // A few lines near one another, whose clock may jump back.
    const uint32_t firstDay = pick(3U);
    const uint32_t hour = pick(22U);
    std::vector<std::string> clocks(1U + pick(4U));
    std::vector<LogLine> lines;
    for (std::string& clock : clocks) {
      LogLine line;
      if (pick(8U) != 0U) {
        clock = std::format("{:02}:{:02}:00.000", hour + pick(3U), pick(60U));
        line.date = days[(firstDay + (pick(6U) == 0U ? 1U : 0U)) % 3U];
        line.clockTime = clock;
        line.level = LOG_LEVEL_INFO;
      }
      lines.push_back(line);
    }
    TimeLimits limits;
    const auto point = [&] {
      return at(std::format("{} {:02}:{:02}:00.000", days[pick(3U)], pick(24U),
                            pick(60U)));
    };
    const uint32_t which = pick(3U);
    if (which != 0U) {
      limits.from = point();
    }
    if (which != 1U) {
      limits.to = point();
    }

    size_t passed = 0U;
    for (const LogLine& line : lines) {
      const auto time = TimePoints::read({line.date, line.clockTime});
      passed += time && limits.contains(*time) ? 1U : 0U;
    }
    const TimeReach reach = BlockTimes::of(lines).reach(limits);
    if (reach == TIME_REACH_NONE) {
      CHECK(passed == 0U);
      ++none;
    } else if (reach == TIME_REACH_ALL) {
      CHECK(passed == lines.size());
      ++all;
    }
  }
  // Both answers were given, many times.
  CHECK(none > 50U);
  CHECK(all > 50U);
}

TEST_CASE("BlockTimes: times that are not known say nothing") {
  BlockTimes times;
  times.known = false;
  CHECK(times.reach(TimeLimits{at("11-20 12:00:00.000"), std::nullopt}) ==
        TIME_REACH_SOME);
}

}  // namespace iv::logcat
