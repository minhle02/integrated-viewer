#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "iv/logcat/core/ColumnSource.h"
#include "iv/logcat/core/LiteralMatcher.h"
#include "iv/logcat/core/MessagePatterns.h"
#include "iv/logcat/core/PatternPlan.h"
#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// Patterns on the search line, answered for all the lines of a block before any
// search line is built, as far as their plans allow.
//
// A search line is the parts of a line that are not empty, joined by one space,
// with a ':' after the tag that is in no part (LogLineReconstructor):
//
//   <date> <clock> <pid> <tid> <level> <tag>: <message>
//
// A text with no space and no ':' in it can only be inside one of those, as a
// space ends a part, and a part is looked for in the dictionary of its field,
// once for each of its texts, and in the messages joined into one text. A text
// of letters, that is, with a byte that is not of a date or a clock, is not in
// those, so it is found in the other parts, and is found exactly. What has a
// space or a ':' in it (across two parts, or the ':' after the tag) or is one
// of a pattern that needs atoms is not found exactly but narrowed: a row that
// has not even its longest word, between spaces and ':', is ruled out, and the
// others are Ask, and the engine says on the search line. A text of digits, and
// colons, dots and hyphens only, may be in the date or the clock, which are not
// looked at, so a pattern with one is not helped and every row is Ask.
//
// The answers are the engine's: Yes and No only where a plan proved them.
class RowPatterns {
 public:
  RowPatterns() = default;
  // The patterns must be ones the engine accepts, in the order the caller will
  // ask for them.
  explicit RowPatterns(std::span<const TextMatch> i_patterns);

  bool empty() const { return m_entries.empty(); }

  // Most words looked for by one pattern: each is a pass of the text and of the
  // dictionaries.
  static constexpr size_t MOST_WORDS = 8U;
  // As in MessagePatterns.
  static constexpr size_t BUSY_LINES_IN = MessagePatterns::BUSY_LINES_IN;
  static constexpr size_t LOOKED_AT_IN = MessagePatterns::LOOKED_AT_IN;
  // A pattern that needs atoms and was found busy is not tried for this many of
  // the blocks after: it is likely to be busy in them too.
  static constexpr uint8_t SKIP_BLOCKS = 8U;

  // Finds what the plans can for a block, of which i_aliveLines lines are to be
  // looked at, and adds to io_stats what was done.
  void prepare(const ColumnSource& i_block, const MessageBlock& i_messages,
               size_t i_aliveLines, MessageStats& io_stats);

  // Whether the pattern may match some line of the block prepared.
  bool possible(size_t i_pattern) const { return m_possible[i_pattern] != 0U; }
  bool anyPossible() const;

  // The answer for one pattern and one line, and for any pattern.
  Answer ask(size_t i_pattern, size_t i_line) const;
  Answer askAny(size_t i_line) const;

 private:
  enum Mode : uint8_t {
    MODE_REGEX,  // Ask for every line
    MODE_PLAN,   // m_yes has the lines that match, m_ask those to be asked
  };

  // A word looked for in the parts of a row.
  struct Word {
    PlanLiteral literal;
    // It is the whole literal of a pattern of literals, which is found exactly;
    // not a word of it, or of an atom, that rules lines out.
    bool exact = false;
  };

  struct Entry {
    PatternPlan plan;
    std::vector<Word> words;
    std::vector<LiteralMatcher> matchers;  // for each word
    bool usable = false;                   // each word was found
  };

  // The lines of the block that have the word in a part of their row.
  void findWord(const Entry& i_entry, size_t i_word,
                const ColumnSource& i_block, const MessageBlock& i_messages,
                std::vector<uint64_t>& o_lines) const;

  std::vector<Entry> m_entries;
  std::vector<Mode> m_modes;
  std::vector<uint8_t> m_possible;
  std::vector<uint8_t> m_skip;  // blocks to go before trying an entry again
  std::vector<std::vector<uint64_t>> m_yes;
  std::vector<std::vector<uint64_t>> m_ask;
};

}  // namespace iv::logcat
