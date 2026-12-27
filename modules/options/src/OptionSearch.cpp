#include "iv/options/OptionSearch.h"

#include <algorithm>
#include <string>

namespace iv::options {
namespace {

char lower(const char i_char) {
  return (i_char >= 'A' && i_char <= 'Z')
             ? static_cast<char>(i_char - 'A' + 'a')
             : i_char;
}

// Whether the text has the needle, which is already lowercase.
bool has(const std::string_view i_text, const std::string_view i_needle) {
  return !std::ranges::search(i_text, i_needle,
                              [](const char i_left, const char i_right) {
                                return lower(i_left) == i_right;
                              })
              .empty();
}

}  // namespace

std::vector<PartMatch> OptionSearch::find(
    const std::span<const OptionPart> i_parts, const std::string_view i_text) {
  std::string needle(i_text);
  std::ranges::transform(needle, needle.begin(), lower);
  std::vector<PartMatch> matches;
  for (size_t part = 0U; part < i_parts.size(); ++part) {
    PartMatch match{.part = part, .entries = {}};
    const std::vector<OptionEntry>& entries = i_parts[part].entries;
    for (size_t entry = 0U; entry < entries.size(); ++entry) {
      const OptionSpec& spec = entries[entry].spec;
      if (needle.empty() || has(spec.title, needle) ||
          has(spec.description, needle) || has(spec.key, needle)) {
        match.entries.push_back(entry);
      }
    }
    if (needle.empty() || !match.entries.empty()) {
      matches.push_back(std::move(match));
    }
  }
  return matches;
}

size_t OptionSearch::count(const std::span<const PartMatch> i_matches) {
  size_t total = 0U;
  for (const PartMatch& match : i_matches) {
    total += match.entries.size();
  }
  return total;
}

}  // namespace iv::options
