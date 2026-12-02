#include "FilterSets.h"

#include <string>
#include <utility>

namespace iv::bench {
namespace {

using logcat::FilterKind;
using logcat::LevelMask;
using logcat::LogLevel;
using logcat::Predicate;
using logcat::TextMatch;

// Phrases made of the generator's words that its messages never hold: each ends
// in a word it does not use.
constexpr const char* const ABSENT[] = {
    "binder died",     "socket reset",    "window leaked",   "frame dropped",
    "service crashed", "buffer overflow", "request aborted", "connection reset",
    "layer destroyed", "state corrupted", "timeout expired", "surface released",
    "proc killed",     "retry exhausted",
};

constexpr LevelMask levels(const LogLevel i_from) {
  // That level and all more severe ones.
  return static_cast<LevelMask>(0xFFU << i_from);
}

Predicate message(const std::string& i_pattern, const LevelMask i_levels = 0U) {
  Predicate when;
  when.levels = i_levels;
  when.message = TextMatch{i_pattern, true};
  return when;
}

// Adds a filter with the next id.
void add(logcat::FilterSet& o_set, const FilterKind i_kind, Predicate i_when) {
  const auto id = static_cast<logcat::FilterId>(o_set.filters.size() + 1U);
  o_set.filters.push_back(logcat::Filter{id, i_kind, true, std::move(i_when)});
}

}  // namespace

std::optional<logcat::FilterSet> FilterSets::named(
    const std::string_view i_name) {
  if (i_name == "none") {
    return logcat::FilterSet{};
  }
  if (i_name == "plain") {
    return plain();
  }
  if (i_name == "mixed") {
    return mixed();
  }
  if (i_name == "sparse") {
    return sparse();
  }
  return std::nullopt;
}

logcat::FilterSet FilterSets::plain() {
  logcat::FilterSet set;
  for (size_t index = 0U; index < 10U; ++index) {
    add(set, logcat::FILTER_KIND_NEGATIVE, message(ABSENT[index]));
  }
  return set;
}

logcat::FilterSet FilterSets::mixed() {
  logcat::FilterSet set;
  // 14 that remove nothing, and so are all tried: 8 of them limited to levels,
  // which makes them dearer than the 6 plain ones.
  for (size_t index = 0U; index < 14U; ++index) {
    const LevelMask limited =
        index < 8U ? levels(logcat::LOG_LEVEL_DEBUG) : LevelMask{0U};
    add(set, logcat::FILTER_KIND_NEGATIVE, message(ABSENT[index], limited));
  }
  // 4 that keep: by tag, by pid, and by level with a message.
  Predicate managers;
  managers.tag = TextMatch{"manager", true};
  add(set, logcat::FILTER_KIND_POSITIVE, managers);
  Predicate lowPids;
  lowPids.pid = TextMatch{"^1", false};
  add(set, logcat::FILTER_KIND_POSITIVE, lowPids);
  add(set, logcat::FILTER_KIND_POSITIVE,
      message("failed|timeout", levels(logcat::LOG_LEVEL_WARNING)));
  add(set, logcat::FILTER_KIND_POSITIVE,
      message("retry", levels(logcat::LOG_LEVEL_DEBUG)));
  // 2 that color what is shown.
  add(set, logcat::FILTER_KIND_COLOR, message("error:"));
  add(set, logcat::FILTER_KIND_COLOR, message("socket closed"));
  return set;
}

logcat::FilterSet FilterSets::sparse() {
  // Pieces of the checksum that ends every row, so matches are spread evenly.
  constexpr const char* const PIECES[] = {"#a1f", "#b2e", "#c3d", "#d4c",
                                          "#e5b", "#f6a", "#079", "#188",
                                          "#297", "#3a6"};
  logcat::FilterSet set;
  for (const char* const piece : PIECES) {
    Predicate when;
    when.message = TextMatch{piece, false};
    add(set, logcat::FILTER_KIND_POSITIVE, when);
  }
  return set;
}

}  // namespace iv::bench
