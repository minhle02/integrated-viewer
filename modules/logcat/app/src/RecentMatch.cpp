#include "iv/logcat/app/RecentMatch.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace iv::logcat {
namespace {

constexpr size_t MAX_DISTANCE = 2U;
constexpr size_t SPREAD_FACTOR = 3U;

char folded(const char i_char) {
  return (i_char >= 'A' && i_char <= 'Z') ? static_cast<char>(i_char + 32)
                                          : i_char;
}

// The query characters that a scan skipped, as positions in the query.
struct Scan {
  size_t distance = 0U;
  std::vector<size_t> skipped;
};

// What a scan reads: the value, the query, and the most typos it may skip.
struct ScanInput {
  std::string_view value;
  std::string_view query;
  size_t allowed = 0U;
};

// One pass over the value. Counter k is the count of query characters that are
// done, when at most k of them may be skipped. To take the earliest character
// that fits is the best choice for a subsequence, so the scan is exact.
std::optional<Scan> scan(const ScanInput& i_input) {
  const std::string_view value = i_input.value;
  const std::string_view query = i_input.query;
  const size_t allowed = i_input.allowed;
  const size_t length = query.size();
  std::array<size_t, MAX_DISTANCE + 1U> done{};
  std::array<std::vector<size_t>, MAX_DISTANCE + 1U> skipped;
  // A skip of one query character moves counter k past counter k - 1.
  const auto skip = [&] {
    for (size_t k = 1U; k <= allowed; ++k) {
      if (done[k - 1U] < length && done[k - 1U] + 1U > done[k]) {
        done[k] = done[k - 1U] + 1U;
        skipped[k] = skipped[k - 1U];
        skipped[k].push_back(done[k - 1U]);
      }
    }
  };
  skip();
  for (const char c : value) {
    for (size_t k = 0U; k <= allowed; ++k) {
      if (done[k] < length && folded(query[done[k]]) == folded(c)) {
        ++done[k];
      }
    }
    skip();
  }
  for (size_t k = 0U; k <= allowed; ++k) {
    if (done[k] >= length) {
      return Scan{k, std::move(skipped[k])};
    }
  }
  return std::nullopt;
}

// The earliest end of a match of i_chars that starts at or after i_from.
std::optional<size_t> matchEnd(const std::string_view i_value,
                               const std::string& i_chars,
                               const size_t i_from) {
  size_t matched = 0U;
  for (size_t at = i_from; at < i_value.size(); ++at) {
    if (folded(i_value[at]) == folded(i_chars[matched])) {
      ++matched;
      if (matched == i_chars.size()) {
        return at;
      }
    }
  }
  return std::nullopt;
}

// From the end of a match, the tightest start: each step takes the latest
// character that fits. Gives the places of the matched characters.
std::vector<size_t> matchPlaces(const std::string_view i_value,
                                const std::string& i_chars,
                                const size_t i_end) {
  std::vector<size_t> places(i_chars.size());
  size_t left = i_chars.size();
  for (size_t at = i_end + 1U; at > 0U && left > 0U; --at) {
    if (folded(i_value[at - 1U]) == folded(i_chars[left - 1U])) {
      --left;
      places[left] = at - 1U;
    }
  }
  return places;
}

// The places of the matched characters in the smallest window of the value.
std::vector<size_t> tightestPlaces(const std::string_view i_value,
                                   const std::string& i_chars) {
  std::vector<size_t> best;
  size_t from = 0U;
  while (from < i_value.size()) {
    const std::optional<size_t> end = matchEnd(i_value, i_chars, from);
    if (!end) {
      break;
    }
    std::vector<size_t> places = matchPlaces(i_value, i_chars, *end);
    if (best.empty() ||
        places.back() - places.front() < best.back() - best.front()) {
      best = places;
    }
    from = places.front() + 1U;
  }
  return best;
}

// The query without the characters that the scan skipped.
std::string matchedChars(const std::string_view i_query,
                         const std::vector<size_t>& i_skipped) {
  std::string chars;
  for (size_t at = 0U; at < i_query.size(); ++at) {
    if (!std::ranges::contains(i_skipped, at)) {
      chars += i_query[at];
    }
  }
  return chars;
}

}  // namespace

size_t RecentMatch::allowedDistance(const size_t i_queryLength) {
  if (i_queryLength >= 6U) {
    return 2U;
  }
  return i_queryLength >= 3U ? 1U : 0U;
}

size_t RecentMatch::allowedSpread(const size_t i_queryLength) {
  return SPREAD_FACTOR * i_queryLength;
}

std::vector<Suggestion> RecentMatch::suggest(const RecentValues& i_list,
                                             const std::string_view i_query) {
  std::vector<Suggestion> found;
  const size_t count = std::min(i_list.size(), RecentList::MAX_COUNT);
  if (i_query.empty()) {
    for (size_t index = 0U; index < count; ++index) {
      found.push_back(Suggestion{index, 0U, 0U, {}});
    }
    return found;
  }
  const size_t allowed = allowedDistance(i_query.size());
  for (size_t index = 0U; index < count; ++index) {
    const std::string_view value = i_list[index];
    std::optional<Scan> scanned = scan({value, i_query, allowed});
    if (!scanned) {
      continue;
    }
    const std::string chars = matchedChars(i_query, scanned->skipped);
    std::vector<size_t> places = tightestPlaces(value, chars);
    if (places.empty()) {
      continue;
    }
    const size_t spread = places.back() - places.front() + 1U - chars.size();
    if (spread > allowedSpread(i_query.size())) {
      continue;
    }
    found.push_back(
        Suggestion{index, scanned->distance, spread, std::move(places)});
  }
  std::ranges::stable_sort(
      found, [](const Suggestion& i_left, const Suggestion& i_right) {
        if (i_left.distance != i_right.distance) {
          return i_left.distance < i_right.distance;
        }
        return i_left.spread < i_right.spread;
      });
  return found;
}

}  // namespace iv::logcat
