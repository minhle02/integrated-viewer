#include "iv/logcat/core/TextFinder.h"

#include <re2/re2.h>

#include <format>
#include <utility>
#include <vector>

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

namespace {

// Where to look next after a match of nothing at i_at: the next character, past
// the bytes that continue this one.
size_t after(const std::string_view i_text, const size_t i_at) {
  size_t next = i_at + 1U;
  while (next < i_text.size() &&
         (static_cast<uint8_t>(i_text[next]) & 0xC0U) == 0x80U) {
    ++next;
  }
  return next;
}

MatchSpan spanOf(const std::string_view i_text, const std::string_view i_part) {
  return {static_cast<uint32_t>(i_part.data() - i_text.data()),
          static_cast<uint32_t>(i_part.size())};
}

// Calls i_each with the parts of each match from i_from on: the whole match,
// then its i_count - 1 first groups. Matches of nothing are left out.
template <class Each>
void eachMatch(const re2::RE2& i_pattern, const std::string_view i_text,
               const size_t i_from, std::vector<std::string_view>& o_parts,
               const Each& i_each) {
  size_t from = i_from;
  uint32_t found = 0U;
  while (found < TextFinder::MOST && from < i_text.size() &&
         i_pattern.Match(i_text, from, i_text.size(), re2::RE2::UNANCHORED,
                         o_parts.data(), static_cast<int>(o_parts.size()))) {
    const MatchSpan whole = spanOf(i_text, o_parts.front());
    if (whole.length == 0U) {
      from = after(i_text, whole.offset);
      continue;
    }
    i_each();
    ++found;
    from = size_t{whole.offset} + whole.length;
  }
}

}  // namespace

void TextFinder::find(const std::string_view i_text,
                      std::vector<MatchSpan>& o_spans) const {
  std::vector<std::string_view> parts(1U);
  eachMatch(*m_compiled->pattern, i_text, 0U, parts,
            [&] { o_spans.push_back(spanOf(i_text, parts.front())); });
}

void TextFinder::findGroups(const std::string_view i_text, const size_t i_from,
                            std::vector<GroupMatch>& o_matches) const {
  const auto groups =
      static_cast<size_t>(m_compiled->pattern->NumberOfCapturingGroups());
  std::vector<std::string_view> parts(groups + 1U);
  eachMatch(*m_compiled->pattern, i_text, i_from, parts, [&] {
    GroupMatch match{spanOf(i_text, parts.front()), {}};
    match.groups.reserve(groups);
    for (size_t group = 1U; group < parts.size(); ++group) {
      // A group that took no part has no place in the text.
      match.groups.push_back(parts[group].data() == nullptr
                                 ? std::nullopt
                                 : std::optional(spanOf(i_text, parts[group])));
    }
    o_matches.push_back(std::move(match));
  });
}

}  // namespace iv::logcat
