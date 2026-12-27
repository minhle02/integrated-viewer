#include "iv/logcat/core/RegexGroups.h"

#include <re2/re2.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace iv::logcat {
namespace {

constexpr std::string_view SPECIAL = ".*+?()[]{}^$";

bool isPunctuation(const char i_char) {
  return (i_char >= '!' && i_char <= '/') || (i_char >= ':' && i_char <= '@') ||
         (i_char >= '[' && i_char <= '`') || (i_char >= '{' && i_char <= '~');
}

MatchSpan between(const size_t i_from, const size_t i_to) {
  return {static_cast<uint32_t>(i_from), static_cast<uint32_t>(i_to - i_from)};
}

// Where the character class that opens at i_at ends: after its ']'. A ']' that
// comes first is a character of the class, as are those of "[:alpha:]".
size_t pastClass(const std::string_view i_pattern, const size_t i_at) {
  size_t at = i_at + 1U;
  if (at < i_pattern.size() && i_pattern[at] == '^') {
    ++at;
  }
  if (at < i_pattern.size() && i_pattern[at] == ']') {
    ++at;
  }
  while (at < i_pattern.size() && i_pattern[at] != ']') {
    if (i_pattern[at] == '\\') {
      at += 2U;
    } else if (i_pattern.substr(at).starts_with("[:")) {
      const size_t end = i_pattern.find(":]", at + 2U);
      at = end == std::string_view::npos ? at + 1U : end + 2U;
    } else {
      ++at;
    }
  }
  return at + 1U;
}

// Whether the '(' at i_at starts a capture group: "(x", "(?P<n>x" or "(?<n>x".
bool captures(const std::string_view i_pattern, const size_t i_at) {
  const std::string_view rest = i_pattern.substr(i_at + 1U);
  return !rest.starts_with('?') || rest.starts_with("?P<") ||
         rest.starts_with("?<");
}

// Where each capture group of a pattern that is right is in it.
std::vector<MatchSpan> captureGroups(const std::string_view i_pattern) {
  std::vector<MatchSpan> groups;
  // For each '(' that is open: the group it started, or none.
  std::vector<std::optional<size_t>> open;
  size_t at = 0U;
  while (at < i_pattern.size()) {
    const char next = i_pattern[at];
    if (next == '\\') {
      // "\Q" makes all up to "\E" mean itself.
      if (i_pattern.substr(at).starts_with("\\Q")) {
        const size_t end = i_pattern.find("\\E", at + 2U);
        at = end == std::string_view::npos ? i_pattern.size() : end + 2U;
      } else {
        at += 2U;
      }
    } else if (next == '[') {
      at = pastClass(i_pattern, at);
    } else {
      if (next == '(' && captures(i_pattern, at)) {
        open.emplace_back(groups.size());
        groups.push_back(between(at, at + 1U));
      } else if (next == '(') {
        open.emplace_back(std::nullopt);
      } else if (next == ')' && !open.empty()) {
        if (const std::optional<size_t> group = open.back()) {
          groups[*group] = between(groups[*group].offset, at + 1U);
        }
        open.pop_back();
      }
      ++at;
    }
  }
  return groups;
}

// The branches of a pattern that is only plain texts with '|' between them, or
// none. One text alone has no branches.
std::vector<MatchSpan> plainBranches(const std::string_view i_pattern) {
  std::vector<MatchSpan> branches;
  size_t from = 0U;
  for (size_t at = 0U; at <= i_pattern.size(); ++at) {
    if (at == i_pattern.size() || i_pattern[at] == '|') {
      if (at == from) {
        return {};
      }
      branches.push_back(between(from, at));
      from = at + 1U;
    } else if (i_pattern[at] == '\\') {
      if (at + 1U >= i_pattern.size() || !isPunctuation(i_pattern[at + 1U])) {
        return {};
      }
      ++at;
    } else if (SPECIAL.find(i_pattern[at]) != std::string_view::npos) {
      return {};
    }
  }
  return branches.size() > 1U ? branches : std::vector<MatchSpan>{};
}

}  // namespace

PatternGroups RegexGroups::of(const std::string_view i_pattern) {
  re2::RE2::Options options;
  options.set_log_errors(false);
  const re2::RE2 compiled(i_pattern, options);
  if (!compiled.ok()) {
    return {};
  }
  if (compiled.NumberOfCapturingGroups() > 0) {
    std::vector<MatchSpan> groups = captureGroups(i_pattern);
    // Never a wrong color: a pattern read another way than RE2 reads it has
    // none.
    if (std::cmp_not_equal(groups.size(), compiled.NumberOfCapturingGroups())) {
      return {};
    }
    return {std::move(groups), std::nullopt};
  }
  PatternGroups found{plainBranches(i_pattern), std::nullopt};
  if (!found.groups.empty()) {
    std::string branched;
    for (const MatchSpan& branch : found.groups) {
      branched += branched.empty() ? "(" : "|(";
      branched += i_pattern.substr(branch.offset, branch.length);
      branched += ')';
    }
    found.branched = std::move(branched);
  }
  return found;
}

}  // namespace iv::logcat
