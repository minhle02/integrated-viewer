#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/wire/Wire.h"

namespace iv::logcat {
namespace {

// A path as UTF-8, which every platform can give.
std::string utf8(const std::filesystem::path& i_path) {
  const std::u8string text = i_path.generic_u8string();
  return {reinterpret_cast<const char*>(text.data()), text.size()};
}

// Every field of a value, as text, so that two values can be compared.
std::string show(const base::Error& i_error) {
  return std::format("error({},{})", static_cast<int>(i_error.code),
                     i_error.message);
}

template <typename T>
std::string show(const std::optional<T>& i_value) {
  if (!i_value) {
    return "none";
  }
  if constexpr (std::is_same_v<T, base::Error>) {
    return show(*i_value);
  } else {
    return std::format("{}", *i_value);
  }
}

std::string show(const std::optional<TextMatch>& i_match) {
  return i_match ? std::format("[{}/{}]", i_match->pattern, i_match->ignoreCase)
                 : "none";
}

std::string show(const std::optional<TimePoint>& i_point) {
  return i_point ? std::format("{}-{}-{}", i_point->year, i_point->monthDay,
                               i_point->ms)
                 : "none";
}

std::string show(const Predicate& i_when) {
  const std::string time =
      i_when.time ? show(i_when.time->from) + ".." + show(i_when.time->to)
                  : "any";
  return std::format("{},{},{},{},{},{},{}", time, i_when.levels,
                     show(i_when.pid), show(i_when.tid), show(i_when.tag),
                     show(i_when.message), show(i_when.line));
}

std::string show(const Filter& i_filter) {
  return std::format("filter({},{},{},{})", i_filter.id,
                     static_cast<int>(i_filter.kind), i_filter.enabled,
                     show(i_filter.when));
}

std::string show(const TextRange& i_range) {
  return std::format("{}+{}", i_range.offset, i_range.length);
}

std::string show(const std::vector<Row>& i_rows) {
  std::string text;
  for (const Row& row : i_rows) {
    text += std::format("row({}:{},{},{},{},{},{},{},{},{},{},{}) ",
                        row.id.segment, row.id.line, row.line, show(row.date),
                        show(row.clockTime), show(row.pid), show(row.tid),
                        show(row.levelText), show(row.tag), show(row.message),
                        static_cast<int>(row.level), row.lineNumber);
  }
  return text;
}

std::string show(const ports::FileRef& i_file) {
  return std::format("{}:{}", static_cast<int>(i_file.volume),
                     utf8(i_file.path));
}

struct Shower {
  std::string operator()(const OpenFiles& i_open) const {
    std::string text = "open:";
    for (const ports::FileRef& file : i_open.files) {
      text += show(file) + ";";
    }
    return text;
  }
  std::string operator()(const FetchRows& i_fetch) const {
    const std::string start =
        std::holds_alternative<LineId>(i_fetch.start)
            ? std::format("line {}:{}", std::get<LineId>(i_fetch.start).segment,
                          std::get<LineId>(i_fetch.start).line)
            : std::format("row {}", std::get<uint64_t>(i_fetch.start));
    return std::format("fetch({},{},{},{})", start, i_fetch.count,
                       i_fetch.ticket, static_cast<int>(i_fetch.panel));
  }
  std::string operator()(const CloseSession&) const { return "close"; }
  std::string operator()(const SetLayer& i_set) const {
    std::string text =
        std::format("layer({},{}):", static_cast<int>(i_set.layer),
                    static_cast<int>(i_set.extent));
    for (const Filter& filter : i_set.filters) {
      text += show(filter);
    }
    return text;
  }
  std::string operator()(const FetchCopy& i_copy) const {
    std::string text = std::format(
        "copy({},{}):", static_cast<int>(i_copy.from), i_copy.ticket);
    for (const RowSpan& span : i_copy.spans) {
      text += std::format("{}+{};", span.first, span.count);
    }
    return text;
  }
  std::string operator()(const LoadProgress& i_event) const {
    return std::format("load({},{},{},{},{},{})", i_event.run,
                       i_event.fileIndex, i_event.fileCount,
                       i_event.fileBytesDone, i_event.fileSize,
                       i_event.lineCount);
  }
  std::string operator()(const PanelProgress& i_event) const {
    return std::format("panel({},{},{},{},{},{})", i_event.run,
                       static_cast<int>(i_event.panel), i_event.view,
                       i_event.rowCount, i_event.linesChecked,
                       i_event.linesToCheck);
  }
  std::string operator()(const PanelFinished& i_event) const {
    return std::format("finished({},{},{})", i_event.run,
                       static_cast<int>(i_event.panel), i_event.view);
  }
  std::string operator()(const PanelError& i_event) const {
    return std::format("panelError({},{},{},{},{})", i_event.run,
                       static_cast<int>(i_event.panel), i_event.view,
                       show(i_event.fileIndex), show(i_event.error));
  }
  std::string operator()(const RowsReady& i_event) const {
    return std::format("rows({},{},{},{},{},{},{}):{}", i_event.run,
                       static_cast<int>(i_event.panel), i_event.view,
                       i_event.firstRow, i_event.rowCount,
                       show(i_event.anchorRow), i_event.ticket,
                       show(i_event.rows));
  }
  std::string operator()(const LoadFinished& i_event) const {
    return std::format("loaded({})", i_event.run);
  }
  std::string operator()(const EngineError& i_event) const {
    return std::format("engineError({},{},{})", i_event.run,
                       show(i_event.fileIndex), show(i_event.error));
  }
  std::string operator()(const CopyReady& i_event) const {
    return std::format("copied({},{}):{}", i_event.run, i_event.ticket,
                       show(i_event.rows));
  }
  std::string operator()(const CacheChecking& i_event) const {
    return std::format("checking({},{},{})", i_event.run, i_event.fileIndex,
                       i_event.fileCount);
  }
  std::string operator()(const CacheChecked& i_event) const {
    std::string text = std::format("checked({}):", i_event.run);
    for (const CacheState state : i_event.files) {
      text += std::format("{};", static_cast<int>(state));
    }
    return text;
  }
  std::string operator()(const CountLinesByTag& i_count) const {
    return std::format("count({},{})", i_count.ticket,
                       static_cast<int>(i_count.id));
  }
  std::string operator()(const FindLines& i_find) const {
    return std::format("find({},{},{})", i_find.ticket, show(i_find.where),
                       i_find.limit);
  }
  std::string operator()(const ListDays& i_list) const {
    return std::format("days({})", i_list.ticket);
  }
  std::string operator()(const DaysListed& i_event) const {
    std::string text = std::format("days({},{}):", i_event.run, i_event.ticket);
    for (const std::string& day : i_event.days) {
      text += day + ";";
    }
    return text;
  }
  std::string operator()(const ScanDone& i_event) const {
    std::string text = std::format(
        "scan({},{},{},{},{}):", i_event.run, i_event.ticket, i_event.lineCount,
        i_event.cut, i_event.error ? show(*i_event.error) : "none");
    for (const TagCount& tag : i_event.tags) {
      text += std::format("{}={}", tag.tag, tag.lines);
      for (const uint32_t id : tag.ids) {
        text += std::format(" {}", id);
      }
      for (const uint64_t lines : tag.idLines) {
        text += std::format(" +{}", lines);
      }
      text += ';';
    }
    return text + show(i_event.rows);
  }
};

template <typename... T>
std::string show(const std::variant<T...>& i_value) {
  return std::visit(Shower{}, i_value);
}

TextMatch match(const std::string& i_pattern, const bool i_ignoreCase) {
  return TextMatch{i_pattern, i_ignoreCase};
}

// One of each request, with no field left at its default.
std::vector<Request> allRequests() {
  Predicate when;
  when.levels = 0x30U;
  when.pid = match("12", false);
  when.tid = match("34", true);
  when.tag = match("Tag", false);
  when.message = match("m.*e", true);
  when.line = match("whole", false);
  Predicate some;
  some.tag = match("only", true);
  some.time = TimeLimits{TimePoint{2026U, 1120U, 5}, std::nullopt};
  Predicate until;
  until.time = TimeLimits{std::nullopt, TimePoint{0U, 101U, 86'399'999}};
  return {
      OpenFiles{
          {{ports::VOLUME_ID_FILES, "/logs/a.log"},
           {ports::VOLUME_ID_HOST, std::filesystem::path(u8"/logs/한글 b.log")},
           {ports::VOLUME_ID_CAPTURES, "relative.log"}}},
      FetchRows{uint64_t{42}, 100U, 7U, PANEL_SEARCH},
      FetchRows{LineId{3U, 5'000'000'000ULL}, 10000U, 8U, PANEL_LOG},
      CloseSession{},
      SetLayer{LAYER_FILTERS,
               {Filter{9U, FILTER_KIND_NEGATIVE, false, when},
                Filter{10U, FILTER_KIND_POSITIVE, true, some}},
               LAYER_EXTENT_SHOWN},
      SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL},
      FetchCopy{PANEL_SEARCH, {{1U, 2U}, {9'000'000'000ULL, 3U}}, 11U},
      CountLinesByTag{12U, TAG_COUNT_ID_TID},
      FindLines{13U, when, 500U},
      SetLayer{LAYER_TIME,
               {Filter{0U, FILTER_KIND_POSITIVE, true, until}},
               LAYER_EXTENT_ALL},
      SetLayer{LAYER_QUICK, {}, LAYER_EXTENT_ALL},
      ListDays{14U},
  };
}

Row row(const uint64_t i_number) {
  Row row;
  row.id = LineId{2U, i_number};
  row.line = "11-29 09:21:04.103 1 2 D Tag: line " + std::to_string(i_number);
  row.date = {0U, 5U};
  row.clockTime = {6U, 12U};
  row.pid = {19U, 1U};
  row.tid = {21U, 1U};
  row.levelText = {23U, 1U};
  row.tag = {25U, 3U};
  row.message = {30U, 6U};
  row.level = LOG_LEVEL_DEBUG;
  row.lineNumber = 1'000'000U + i_number;
  return row;
}

// One of each event, with no field left at its default, and some that leave
// out what may be left out.
std::vector<Event> allEvents() {
  const base::Error fault{base::ERROR_CODE_IO, "cannot read"};
  return {
      LoadProgress{1U, 2U, 3U, 4U, 5U, 6U},
      PanelProgress{7U, PANEL_SEARCH, 8U, 9U, 10U, 11U},
      PanelFinished{12U, PANEL_SEARCH, 13U},
      PanelError{14U, PANEL_SEARCH, 15U, 16U, fault},
      PanelError{14U, PANEL_LOG, 15U, std::nullopt, fault},
      RowsReady{17U, PANEL_SEARCH, 18U, 19U, 20U, 21U, {row(1U), row(2U)}, 22U},
      RowsReady{17U, PANEL_LOG, 0U, 0U, 0U, std::nullopt, {}, 0U},
      LoadFinished{23U},
      EngineError{24U, 25U, base::Error{base::ERROR_CODE_NOT_FOUND, "gone"}},
      EngineError{24U, std::nullopt, fault},
      CopyReady{26U, 27U, {row(3U)}},
      CacheChecking{30U, 31U, 32U},
      CacheChecked{
          33U, {CACHE_STATE_SEALED, CACHE_STATE_TEXT, CACHE_STATE_FOLLOWED}},
      ScanDone{34U,
               35U,
               9'000'000'000ULL,
               true,
               {{"Tag", 7'000'000'000ULL, {1U, 2U}, {6'999'999'999ULL, 1U}},
                {"", 0U, {}, {}}},
               {row(4U)},
               std::nullopt},
      ScanDone{36U, 37U, 0U, false, {}, {}, fault},
      DaysListed{38U, 39U, {"11-20", "2026-11-21"}},
  };
}

TEST_CASE("Wire: every request comes back as it went") {
  for (const Request& request : allRequests()) {
    const auto back = Wire::decodeRequest(Wire::encode(request));
    REQUIRE(back.has_value());
    CHECK(show(*back) == show(request));
  }
}

TEST_CASE("Wire: every event comes back as it went, in one batch") {
  const std::vector<Event> events = allEvents();
  const auto back = Wire::decodeEvents(Wire::encode(events));
  REQUIRE(back.has_value());
  REQUIRE(back->size() == events.size());
  for (size_t index = 0U; index < events.size(); ++index) {
    CHECK(show((*back)[index]) == show(events[index]));
  }
}

TEST_CASE("Wire: an empty batch, and a request error") {
  const auto empty = Wire::decodeEvents(Wire::encode(std::vector<Event>{}));
  REQUIRE(empty.has_value());
  CHECK(empty->empty());

  for (const RequestError& error :
       {RequestError{7U, {base::ERROR_CODE_INVALID_ARGUMENT, "no condition"}},
        RequestError{std::nullopt, {base::ERROR_CODE_IO, ""}}}) {
    const auto back = Wire::decodeRequestError(Wire::encode(error));
    REQUIRE(back.has_value());
    CHECK(show(back->filterId) == show(error.filterId));
    CHECK(show(back->error) == show(error.error));
  }
}

TEST_CASE("Wire: a file of a volume nobody knows is refused") {
  const ports::FileRef unknown{ports::VOLUME_ID_MAX, "a.log"};
  CHECK_FALSE(Wire::decodeRequest(Wire::encode(Request{OpenFiles{{unknown}}}))
                  .has_value());
}

TEST_CASE("Wire: bytes that are not a message are an error") {
  const std::vector<std::byte> request =
      Wire::encode(Request{OpenFiles{{{ports::VOLUME_ID_FILES, "a.log"}}}});
  const std::vector<std::byte> events = Wire::encode(allEvents());

  CHECK_FALSE(Wire::decodeRequest({}).has_value());
  const std::string text = "GET / HTTP/1.1\r\n\r\n";
  CHECK_FALSE(Wire::decodeRequest(std::as_bytes(std::span(text))).has_value());

  // Cut short anywhere: an error, unless only the padding at the end was cut,
  // which leaves the whole message.
  const std::string sent =
      show(Request{OpenFiles{{{ports::VOLUME_ID_FILES, "a.log"}}}});
  size_t whole = 0U;
  for (size_t size = 0U; size < request.size(); ++size) {
    const auto cut = Wire::decodeRequest(std::span(request).first(size));
    if (cut) {
      CHECK(show(*cut) == sent);
      ++whole;
    }
  }
  CHECK(whole < 4U);
  for (size_t size = 0U; size < events.size(); size += 7U) {
    const auto cut = Wire::decodeEvents(std::span(events).first(size));
    if (cut) {
      CHECK(size + 8U > events.size());
      CHECK(cut->size() == allEvents().size());
    }
  }

  // Changed anywhere: an error, or a message, but never a crash.
  for (size_t index = 0U; index < events.size(); ++index) {
    std::vector<std::byte> changed = events;
    changed[index] ^= std::byte{0xFF};
    const auto decoded = Wire::decodeEvents(changed);
    CHECK((decoded.has_value() || !decoded.error().message.empty()));
  }

  // A message, but of another kind.
  CHECK_FALSE(Wire::decodeEvents(request).has_value());
  CHECK_FALSE(Wire::decodeRequest(events).has_value());
  CHECK_FALSE(Wire::decodeRequestError(events).has_value());
}

TEST_CASE("Wire: a value this side does not know is an error") {
  // A panel there is not.
  const auto panel = Wire::encode(
      Request{FetchRows{uint64_t{0}, 1U, 0U, static_cast<Panel>(PANEL_MAX)}});
  const auto badPanel = Wire::decodeRequest(panel);
  REQUIRE_FALSE(badPanel.has_value());
  CHECK(badPanel.error().code == base::ERROR_CODE_INVALID_ARGUMENT);

  const auto level = Wire::encode(
      std::vector<Event>{CopyReady{1U,
                                   1U,
                                   {Row{{},
                                        "x",
                                        {},
                                        {},
                                        {},
                                        {},
                                        {},
                                        {},
                                        {},
                                        static_cast<LogLevel>(LOG_LEVEL_MAX),
                                        0U}}}});
  CHECK_FALSE(Wire::decodeEvents(level).has_value());
}

}  // namespace
}  // namespace iv::logcat
