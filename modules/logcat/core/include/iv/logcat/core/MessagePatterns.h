#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/logcat/core/LiteralMatcher.h"
#include "iv/logcat/core/PatternPlan.h"
#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// The messages of a block as one text, as ColumnSource gives them.
class MessageBlock {
 public:
  MessageBlock(const std::string_view i_text,
               const std::span<const uint32_t> i_starts,
               const std::span<const uint32_t> i_ends)
      : m_text(i_text), m_starts(i_starts), m_ends(i_ends) {}

  std::string_view text() const { return m_text; }
  size_t lineCount() const { return m_starts.size(); }
  std::span<const uint32_t> starts() const { return m_starts; }
  std::span<const uint32_t> ends() const { return m_ends; }

  // Whether every byte of the text is ASCII. Looked at once, when first asked.
  bool ascii() const;

 private:
  std::string_view m_text;
  std::span<const uint32_t> m_starts;
  std::span<const uint32_t> m_ends;
  mutable std::optional<bool> m_ascii;
};

// Sets the bit of each line of the block whose message has a hit of the
// matcher, in o_lines, which is made for the lines of the block. Goes on to the
// next line after a hit.
void markLinesWithHit(const LiteralMatcher& i_matcher,
                      const MessageBlock& i_block,
                      std::vector<uint64_t>& o_lines);

// What is said of a pattern and a line without the regular expression engine.
enum class Answer : uint8_t {
  ANSWER_NO,   // the line does not match
  ANSWER_YES,  // it does
  ANSWER_ASK,  // the engine must say
};

// How many patterns were answered by each plan, over the blocks looked at.
struct MessageStats {
  uint64_t literals = 0U;    // by a search for their literals
  uint64_t candidates = 0U;  // by a search for their atoms
  uint64_t regexes = 0U;     // left to the engine
};

// Patterns on the message, which are answered for all the lines of a block
// before any is looked at, as far as their plans allow: a pattern of literals
// by a search of the messages joined into one text, and a pattern that needs
// some atoms by a search for them, which rules out the lines that lack them.
// What is left is Ask, and the caller asks the engine, so the answers are the
// engine's.
//
// A plan is used for a block only where it pays and where it is right: where
// enough of the lines are looked at to make a pass over the text worth it, and,
// for a pattern that depends on how the engine folds letters beyond ASCII,
// where the text has none. The others are Ask.
class MessagePatterns {
 public:
  MessagePatterns() = default;
  // The patterns must be ones the engine accepts, in the order the caller will
  // ask for them.
  explicit MessagePatterns(std::span<const TextMatch> i_patterns);

  bool empty() const { return m_entries.empty(); }

  // At most this many literals are given to the matcher for a pattern: more are
  // no faster than the engine, which looks for all at once.
  static constexpr size_t MOST_LITERALS = 3U;
  // A pattern that needs atoms is not looked at by them if more than this many
  // lines in this many have any of them: the engine is then no slower.
  static constexpr size_t BUSY_LINES_IN = 10U;
  // The plans are used where at least one line in this many is looked at.
  static constexpr size_t LOOKED_AT_IN = 8U;
  // A pattern that needs atoms and was found busy is not tried for this many of
  // the blocks after: it is likely to be busy in them too.
  static constexpr uint8_t SKIP_BLOCKS = 8U;

  // Finds what the plans can for a block, of which i_aliveLines lines are to be
  // looked at, and adds to i_stats what was done.
  void prepare(const MessageBlock& i_block, size_t i_aliveLines,
               MessageStats& o_stats);

  // Whether the pattern may match some line of the block prepared: false only
  // if its plan found that no line has it, or can.
  bool possible(size_t i_pattern) const { return m_possible[i_pattern] != 0U; }
  // Whether any of the patterns may match some line of the block prepared.
  bool anyPossible() const;

  // The answer for one pattern and one line of the block prepared.
  Answer ask(size_t i_pattern, size_t i_line) const;
  // The answer for whether any pattern matches the line.
  Answer askAny(size_t i_line) const;

 private:
  enum Mode : uint8_t {
    MODE_REGEX,       // Ask for every line
    MODE_LITERALS,    // m_lines has the lines that have it
    MODE_CANDIDATES,  // m_lines has the lines that may have it
  };

  struct Entry {
    PatternPlan plan;
    // The literals, or the atoms as literals that ignore the case.
    std::optional<LiteralMatcher> matcher;
  };

  void findLiterals(const Entry& i_entry, const MessageBlock& i_block,
                    std::vector<uint64_t>& o_lines) const;
  // Whether the lines that may have the pattern were found, and are few.
  bool findCandidates(const Entry& i_entry, const MessageBlock& i_block,
                      std::vector<uint64_t>& o_lines) const;

  std::vector<Entry> m_entries;
  std::vector<Mode> m_modes;
  std::vector<uint8_t> m_possible;  // for each entry
  std::vector<uint8_t> m_skip;      // blocks to go before trying an entry again
  std::vector<std::vector<uint64_t>> m_lines;  // for each entry
};

}  // namespace iv::logcat
