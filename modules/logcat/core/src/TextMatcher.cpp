#include "iv/logcat/core/TextMatcher.h"

#include <re2/re2.h>
#include <re2/set.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <utility>
#include <vector>

namespace iv::logcat {
namespace {

constexpr size_t MEMORY_BUDGET = size_t{8} << 20U;

re2::RE2::Options optionsFor(const size_t i_memoryBudget) {
  re2::RE2::Options options;
  options.set_log_errors(false);
  // Only whether and which patterns match is wanted, not their groups.
  options.set_never_capture(true);
  options.set_max_mem(static_cast<int64_t>(i_memoryBudget));
  return options;
}

// All the patterns as one, or nothing if that cannot be done.
std::unique_ptr<re2::RE2::Set> join(const std::span<const TextMatch> i_matches,
                                    const size_t i_memoryBudget) {
  if (i_matches.empty()) {
    return nullptr;
  }
  auto joined = std::make_unique<re2::RE2::Set>(optionsFor(i_memoryBudget),
                                                re2::RE2::UNANCHORED);
  for (const TextMatch& match : i_matches) {
    // The flag counts for this pattern only.
    const std::string pattern =
        match.ignoreCase ? "(?i)" + match.pattern : match.pattern;
    if (joined->Add(pattern, nullptr) < 0) {
      return nullptr;
    }
  }
  if (!joined->Compile()) {
    return nullptr;
  }
  return joined;
}

}  // namespace

struct TextMatcher::Compiled {
  std::vector<std::unique_ptr<re2::RE2>> patterns;
  // Null if they cannot be joined: then they are tried one by one.
  std::unique_ptr<re2::RE2::Set> joined;
};

std::expected<TextMatcher, TextMatchError> TextMatcher::create(
    const std::span<const TextMatch> i_matches) {
  return create(i_matches, MEMORY_BUDGET);
}

std::expected<TextMatcher, TextMatchError> TextMatcher::create(
    const std::span<const TextMatch> i_matches, const size_t i_memoryBudget) {
  auto compiled = std::make_unique<Compiled>();
  compiled->patterns.reserve(i_matches.size());
  for (size_t index = 0U; index < i_matches.size(); ++index) {
    re2::RE2::Options options = optionsFor(i_memoryBudget);
    options.set_case_sensitive(!i_matches[index].ignoreCase);
    auto pattern =
        std::make_unique<re2::RE2>(i_matches[index].pattern, options);
    if (!pattern->ok()) {
      return std::unexpected(TextMatchError{
          index,
          {base::ERROR_CODE_INVALID_ARGUMENT,
           std::format("invalid pattern: {}", pattern->error())}});
    }
    compiled->patterns.push_back(std::move(pattern));
  }
  compiled->joined = join(i_matches, i_memoryBudget);
  return TextMatcher(std::move(compiled));
}

TextMatcher::TextMatcher(std::unique_ptr<Compiled> i_compiled)
    : m_compiled(std::move(i_compiled)) {}
TextMatcher::TextMatcher(TextMatcher&& i_other) noexcept = default;
TextMatcher& TextMatcher::operator=(TextMatcher&& i_other) noexcept = default;
TextMatcher::~TextMatcher() = default;

bool TextMatcher::matchesAny(const std::string_view i_text) const {
  if (m_compiled->joined) {
    re2::RE2::Set::ErrorInfo info{};
    if (m_compiled->joined->Match(i_text, nullptr, &info)) {
      return true;
    }
    // Out of memory, "no match" is not an answer.
    if (info.kind != re2::RE2::Set::kOutOfMemory) {
      return false;
    }
  }
  return std::ranges::any_of(m_compiled->patterns, [i_text](const auto& i_one) {
    return re2::RE2::PartialMatch(i_text, *i_one);
  });
}

std::optional<size_t> TextMatcher::firstMatch(
    const std::string_view i_text) const {
  if (m_compiled->joined) {
    std::vector<int> found;  // RE2 asks for this type
    re2::RE2::Set::ErrorInfo info{};
    if (m_compiled->joined->Match(i_text, &found, &info)) {
      return static_cast<size_t>(*std::ranges::min_element(found));
    }
    if (info.kind != re2::RE2::Set::kOutOfMemory) {
      return std::nullopt;
    }
  }
  for (size_t index = 0U; index < m_compiled->patterns.size(); ++index) {
    if (re2::RE2::PartialMatch(i_text, *m_compiled->patterns[index])) {
      return index;
    }
  }
  return std::nullopt;
}

}  // namespace iv::logcat
