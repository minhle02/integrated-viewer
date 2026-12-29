#include "iv/base/FuzzyMatch.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace iv::base {
namespace {

constexpr size_t MAX_DISTANCE = 2U;
constexpr size_t SPREAD_FACTOR = 3U;

char folded(const char i_char) {
  return (i_char >= 'A' && i_char <= 'Z') ? static_cast<char>(i_char + 32)
                                          : i_char;
}

// The characters of the word that a scan skipped, as positions in the word: the
// first `distance` of them.
struct Scan {
  size_t distance = 0U;
  std::array<size_t, MAX_DISTANCE> skipped{};
};

// What a scan reads: the value, the word, and the most typos it may skip.
struct ScanInput {
  std::string_view value;
  std::string_view word;
  size_t allowed = 0U;
};

// One pass over the value. Counter k is the count of word characters that are
// done, when at most k of them may be skipped. To take the earliest character
// that fits is the best choice for a subsequence, so the scan is exact.
std::optional<Scan> scan(const ScanInput& i_input) {
  const std::string_view value = i_input.value;
  const std::string_view word = i_input.word;
  const size_t allowed = i_input.allowed;
  const size_t length = word.size();
  std::array<size_t, MAX_DISTANCE + 1U> done{};
  // Counter k has k skipped characters, once it is past counter k - 1.
  std::array<std::array<size_t, MAX_DISTANCE>, MAX_DISTANCE + 1U> skipped{};
  // A skip of one word character moves counter k past counter k - 1.
  const auto skip = [&] {
    for (size_t k = 1U; k <= allowed; ++k) {
      if (done[k - 1U] < length && done[k - 1U] + 1U > done[k]) {
        done[k] = done[k - 1U] + 1U;
        skipped[k] = skipped[k - 1U];
        skipped[k][k - 1U] = done[k - 1U];
      }
    }
  };
  skip();
  for (const char c : value) {
    for (size_t k = 0U; k <= allowed; ++k) {
      if (done[k] < length && folded(word[done[k]]) == folded(c)) {
        ++done[k];
      }
    }
    skip();
  }
  for (size_t k = 0U; k <= allowed; ++k) {
    if (done[k] >= length) {
      return Scan{k, skipped[k]};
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

// The word without the characters that the scan skipped.
std::string matchedChars(const std::string_view i_word,
                         const std::span<const size_t> i_skipped) {
  std::string chars;
  for (size_t at = 0U; at < i_word.size(); ++at) {
    if (!std::ranges::contains(i_skipped, at)) {
      chars += i_word[at];
    }
  }
  return chars;
}

}  // namespace

size_t FuzzyMatch::allowedDistance(const size_t i_wordLength) {
  if (i_wordLength >= 6U) {
    return 2U;
  }
  return i_wordLength >= 3U ? 1U : 0U;
}

size_t FuzzyMatch::allowedSpread(const size_t i_wordLength) {
  return SPREAD_FACTOR * i_wordLength;
}

std::vector<FuzzyHit> FuzzyMatch::match(
    const std::string_view i_word,
    const std::span<const std::string_view> i_names, const size_t i_limit) {
  std::vector<FuzzyHit> found;
  if (i_word.empty()) {
    return found;
  }
  const size_t allowed = allowedDistance(i_word.size());
  for (size_t index = 0U; index < i_names.size(); ++index) {
    const std::string_view name = i_names[index];
    const std::optional<Scan> scanned = scan({name, i_word, allowed});
    if (!scanned) {
      continue;
    }
    const std::string chars = matchedChars(
        i_word, std::span(scanned->skipped).first(scanned->distance));
    std::vector<size_t> places = tightestPlaces(name, chars);
    if (places.empty()) {
      continue;
    }
    const size_t spread = places.back() - places.front() + 1U - chars.size();
    if (spread > allowedSpread(i_word.size())) {
      continue;
    }
    found.push_back(
        FuzzyHit{index, scanned->distance, spread, std::move(places)});
  }
  std::ranges::stable_sort(found,
                           [](const FuzzyHit& i_left, const FuzzyHit& i_right) {
                             if (i_left.distance != i_right.distance) {
                               return i_left.distance < i_right.distance;
                             }
                             return i_left.spread < i_right.spread;
                           });
  if (found.size() > i_limit) {
    found.resize(i_limit);
  }
  return found;
}

}  // namespace iv::base
