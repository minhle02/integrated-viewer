#include "iv/logcat/core/RegexGroups.h"

#include <re2/re2.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace iv::logcat {
namespace {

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

// Where to read on after i_at: past an escape or a class, else the next
// character. So what means itself there is not read as syntax.
size_t pastAtom(const std::string_view i_pattern, const size_t i_at) {
  if (i_pattern[i_at] == '[') {
    return pastClass(i_pattern, i_at);
  }
  if (i_pattern[i_at] != '\\') {
    return i_at + 1U;
  }
  // "\Q" makes all up to "\E" mean itself.
  if (i_pattern.substr(i_at).starts_with("\\Q")) {
    const size_t end = i_pattern.find("\\E", i_at + 2U);
    return end == std::string_view::npos ? i_pattern.size() : end + 2U;
  }
  return i_at + 2U;
}

// Where the flags that are set at i_at end, as in "(?i)", or i_at with none. A
// group with flags, as "(?i:x)", is not one of these.
size_t pastFlags(const std::string_view i_pattern, const size_t i_at) {
  if (!i_pattern.substr(i_at).starts_with("(?")) {
    return i_at;
  }
  const size_t end = i_pattern.find_first_not_of("imsU-", i_at + 2U);
  return end != std::string_view::npos && i_pattern[end] == ')' ? end + 1U
                                                                : i_at;
}

// Where each capture group of a pattern that is right is in it.
std::vector<MatchSpan> captureGroups(const std::string_view i_pattern) {
  std::vector<MatchSpan> groups;
  // For each '(' that is open: the group it started, or none.
  std::vector<std::optional<size_t>> open;
  size_t at = 0U;
  while (at < i_pattern.size()) {
    const char next = i_pattern[at];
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
    at = pastAtom(i_pattern, at);
  }
  return groups;
}

// The branches of a pattern: what the '|' that are in no group cut it into.
// Flags that are set at its start are before the first branch. None with one
// branch, with an empty one, or with flags set later out of all groups: these
// go on into the next branches, and parentheses would end them.
std::vector<MatchSpan> topBranches(const std::string_view i_pattern) {
  size_t from = 0U;
  for (size_t next = pastFlags(i_pattern, from); next != from;
       next = pastFlags(i_pattern, from)) {
    from = next;
  }
  std::vector<MatchSpan> branches;
  size_t depth = 0U;
  size_t at = from;
  while (at < i_pattern.size()) {
    const char next = i_pattern[at];
    if (next == '|' && depth == 0U) {
      if (at == from) {
        return {};
      }
      branches.push_back(between(from, at));
      from = at + 1U;
    } else if (next == '(') {
      if (depth == 0U && pastFlags(i_pattern, at) != at) {
        return {};
      }
      ++depth;
    } else if (next == ')' && depth > 0U) {
      --depth;
    }
    at = pastAtom(i_pattern, at);
  }
  if (branches.empty() || from == i_pattern.size()) {
    return {};
  }
  branches.push_back(between(from, i_pattern.size()));
  return branches;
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
  std::vector<MatchSpan> branches = topBranches(i_pattern);
  if (branches.empty()) {
    return {};
  }
  std::string branched(i_pattern.substr(0U, branches.front().offset));
  for (size_t index = 0U; index < branches.size(); ++index) {
    branched += index == 0U ? "(" : "|(";
    branched +=
        i_pattern.substr(branches[index].offset, branches[index].length);
    branched += ')';
  }
  // Never a wrong color: each branch must be one group for RE2 too.
  const re2::RE2 wrapped(branched, options);
  if (!wrapped.ok() ||
      std::cmp_not_equal(branches.size(), wrapped.NumberOfCapturingGroups())) {
    return {};
  }
  return {std::move(branches), std::move(branched)};
}

}  // namespace iv::logcat
