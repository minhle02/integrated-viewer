#include "iv/logcat/core/TextFinder.h"

#include <re2/re2.h>

#include <format>
#include <utility>

namespace iv::logcat {

struct TextFinder::Compiled {
  std::unique_ptr<re2::RE2> pattern;
};

std::expected<TextFinder, base::Error> TextFinder::create(
    const TextMatch& i_match) {
  re2::RE2::Options options;
  options.set_log_errors(false);
  options.set_case_sensitive(!i_match.ignoreCase);
  auto compiled = std::make_unique<Compiled>();
  compiled->pattern = std::make_unique<re2::RE2>(i_match.pattern, options);
  if (!compiled->pattern->ok()) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_INVALID_ARGUMENT,
        std::format("invalid pattern: {}", compiled->pattern->error())});
  }
  return TextFinder(std::move(compiled));
}

TextFinder::TextFinder(std::unique_ptr<Compiled> i_compiled)
    : m_compiled(std::move(i_compiled)) {}
TextFinder::TextFinder(TextFinder&& i_other) noexcept = default;
TextFinder& TextFinder::operator=(TextFinder&& i_other) noexcept = default;
TextFinder::~TextFinder() = default;

void TextFinder::find(const std::string_view i_text,
                      std::vector<MatchSpan>& o_spans) const {
  size_t from = 0U;
  uint32_t found = 0U;
  std::string_view match;
  while (found < MOST && from < i_text.size() &&
         m_compiled->pattern->Match(i_text, from, i_text.size(),
                                    re2::RE2::UNANCHORED, &match, 1)) {
    const auto at = static_cast<size_t>(match.data() - i_text.data());
    if (!match.empty()) {
      o_spans.push_back(
          {static_cast<uint32_t>(at), static_cast<uint32_t>(match.size())});
      ++found;
      from = at + match.size();
      continue;
    }
    // A match of nothing: go on from the next character, past the bytes that
    // continue this one.
    from = at + 1U;
    while (from < i_text.size() &&
           (static_cast<uint8_t>(i_text[from]) & 0xC0U) == 0x80U) {
      ++from;
    }
  }
}

}  // namespace iv::logcat
