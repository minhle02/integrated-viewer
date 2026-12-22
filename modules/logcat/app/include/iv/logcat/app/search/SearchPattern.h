#pragma once

#include <string>
#include <string_view>

namespace iv::logcat {

// How what the user typed with Re off becomes a pattern for the engine. The
// rules are in docs/features/engine-search/INTENT.md, "Words: Re off". With Re
// on, the text goes as it is.
class SearchPattern {
 public:
  // What ends a word, besides whitespace: each ASCII punctuation mark but '_',
  // which are the default word separators of VSCode.
  static bool isSeparator(char i_char);

  // Re off. A pattern that finds the words of the text in the same order, next
  // to each other, with one or more spaces or separators between them. The
  // first word may be the end of a word of the line and the last the start of
  // one. One word is found anywhere. A text with no words is found as it is.
  static std::string words(std::string_view i_text);

  // A pattern that finds the text as it is: every ASCII punctuation mark is
  // escaped, so that none means anything to the regular expression. Letters,
  // digits, spaces and non-ASCII characters are left as they are.
  static std::string literal(std::string_view i_text);
};

}  // namespace iv::logcat
