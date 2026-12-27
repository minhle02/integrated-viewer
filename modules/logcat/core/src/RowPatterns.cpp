#include "iv/logcat/core/RowPatterns.h"

#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <string>
#include <string_view>

namespace iv::logcat {
namespace {

// The letter of each level, as the rows of a block have it.
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";

bool testBit(const std::vector<uint64_t>& i_bits, const size_t i_line) {
  return (i_bits[i_line / 64U] >> (i_line % 64U) & 1U) != 0U;
}

void setBit(std::vector<uint64_t>& o_bits, const size_t i_line) {
  o_bits[i_line / 64U] |= uint64_t{1} << (i_line % 64U);
}

bool anyBit(const std::vector<uint64_t>& i_bits) {
  return std::ranges::any_of(
      i_bits, [](const uint64_t i_word) { return i_word != 0U; });
}

// Whether a byte may be of a date or a clock: a digit, ':', '.', '-'.
bool isTimeByte(const char i_char) {
  return (i_char >= '0' && i_char <= '9') || i_char == ':' || i_char == '.' ||
         i_char == '-';
}

// What ends a part of a search line: the space between parts, and the ':' after
// the tag, which is in no part.
constexpr std::string_view PART_ENDS = " :";

// The longest word of a text, that is, of its pieces between spaces and ':',
// that has a byte which is not of a date or a clock: such a word is in a row
// only in the parts that are not the time. Empty if there is none.
std::string longestSafeWord(const std::string_view i_text) {
  std::string_view best;
  size_t start = 0U;
  while (start <= i_text.size()) {
    size_t end = i_text.find_first_of(PART_ENDS, start);
    if (end == std::string_view::npos) {
      end = i_text.size();
    }
    const std::string_view word = i_text.substr(start, end - start);
    if (word.size() > best.size() && !std::ranges::all_of(word, isTimeByte)) {
      best = word;
    }
    start = end + 1U;
  }
  return std::string(best);
}

bool isAsciiText(const std::string_view i_text) {
  return std::ranges::all_of(i_text, [](const char i_char) {
    return static_cast<uint8_t>(i_char) < 0x80U;
  });
}

}  // namespace

RowPatterns::RowPatterns(const std::span<const TextMatch> i_patterns) {
  m_entries.reserve(i_patterns.size());
  for (const TextMatch& match : i_patterns) {
    Entry entry{PatternPlan::of(match), {}, {}, false};
    if (entry.plan.kind() == PLAN_LITERALS &&
        entry.plan.literals().size() <= MessagePatterns::MOST_LITERALS) {
      entry.usable = true;
      for (const PlanLiteral& literal : entry.plan.literals()) {
        // A ':' may be the one after the tag, which only the whole line has.
        const bool inOnePart =
            literal.bytes.find_first_of(PART_ENDS) == std::string::npos;
        if (inOnePart && !std::ranges::all_of(literal.bytes, isTimeByte)) {
          entry.words.push_back({literal, true});
          continue;
        }
        // Across parts, or of digits: a word of it, if there is a safe one.
        std::string word = longestSafeWord(literal.bytes);
        if (word.empty()) {
          entry.usable = false;
          break;
        }
        PlanLiteral narrow;
        narrow.bytes = std::move(word);
        narrow.caseless = literal.caseless;
        entry.words.push_back({std::move(narrow), false});
      }
    } else if (entry.plan.kind() == PLAN_PREFILTER &&
               entry.plan.atoms().size() <= MOST_WORDS) {
      entry.usable = true;
      for (const std::string& atom : entry.plan.atoms()) {
        std::string word = longestSafeWord(atom);
        if (word.empty()) {
          entry.usable = false;
          break;
        }
        PlanLiteral narrow;
        narrow.bytes = std::move(word);
        narrow.caseless = true;  // the atoms are in lower case
        entry.words.push_back({std::move(narrow), false});
      }
    }
    if (entry.words.size() > MOST_WORDS) {
      entry.usable = false;
    }
    if (entry.usable) {
      for (const Word& word : entry.words) {
        entry.matchers.emplace_back(std::span(&word.literal, 1U));
      }
    }
    m_entries.push_back(std::move(entry));
  }
  m_modes.assign(m_entries.size(), MODE_REGEX);
  m_possible.assign(m_entries.size(), 1U);
  m_skip.assign(m_entries.size(), 0U);
  m_yes.resize(m_entries.size());
  m_ask.resize(m_entries.size());
}

void RowPatterns::findWord(const Entry& i_entry, const size_t i_word,
                           const ColumnSource& i_block,
                           const MessageBlock& i_messages,
                           std::vector<uint64_t>& o_lines) const {
  const LiteralMatcher& matcher = i_entry.matchers[i_word];
  const size_t lines = i_messages.lineCount();
  o_lines.assign((lines + 63U) / 64U, 0U);
  // In the message, which is the whole row of a line that is not logcat.
  markLinesWithHit(matcher, i_messages, o_lines);

  // In the tag, by the numbers of the lines into its dictionary, and in the
  // letter of the level. The PID and TID are not looked at: they are digits (a
  // line with others is not logcat), and a word has a byte that is not.
  const auto tags = i_block.columnDictionary(COLUMN_TAG);
  std::vector<uint8_t> found(tags.size(), 0U);
  bool anyTag = false;
  for (size_t entry = 0U; entry < tags.size(); ++entry) {
    if (!tags[entry].empty() && matcher.contains(tags[entry])) {
      found[entry] = 1U;
      anyTag = true;
    }
  }
  std::array<uint8_t, 8> level{};
  bool anyLevel = false;
  for (size_t index = 1U; index < LEVEL_LETTERS.size(); ++index) {
    if (matcher.contains(LEVEL_LETTERS.substr(index, 1U))) {
      level[index] = 1U;
      anyLevel = true;
    }
  }
  if (!anyTag && !anyLevel) {
    return;
  }
  const std::span<const uint8_t> levels = i_block.columnLevels();
  const std::span<const uint32_t> numbers = i_block.columnNumbers(COLUMN_TAG);
  for (size_t line = 0U; line < lines; ++line) {
    if (levels[line] == LOG_LEVEL_UNKNOWN) {
      continue;  // its row is its message
    }
    if ((anyLevel && level[levels[line]] != 0U) ||
        (anyTag && found[numbers[line]] != 0U)) {
      setBit(o_lines, line);
    }
  }
}

void RowPatterns::prepare(const ColumnSource& i_block,
                          const MessageBlock& i_messages,
                          const size_t i_aliveLines, MessageStats& o_stats) {
  const size_t lines = i_messages.lineCount();
  const bool worth = lines > 0U && i_aliveLines * LOOKED_AT_IN >= lines;
  // Whether every text of the block is ASCII, found when a pattern needs it.
  std::optional<bool> ascii;
  const auto allAscii = [&]() {
    if (!ascii) {
      bool all = i_messages.ascii();
      for (size_t field = 0U; field < COLUMN_FIELD_MAX && all; ++field) {
        for (const std::string_view text :
             i_block.columnDictionary(static_cast<ColumnField>(field))) {
          all = all && isAsciiText(text);
        }
      }
      ascii = all;
    }
    return *ascii;
  };

  for (size_t index = 0U; index < m_entries.size(); ++index) {
    const Entry& entry = m_entries[index];
    m_modes[index] = MODE_REGEX;
    m_possible[index] = 1U;
    if (m_skip[index] > 0U) {
      --m_skip[index];  // it was busy in the blocks before: not tried again yet
      ++o_stats.regexes;
      continue;
    }
    if (!worth || !entry.usable ||
        (entry.plan.needsAsciiText() && !allAscii())) {
      ++o_stats.regexes;
      continue;
    }
    // The lines that have each word. For a pattern that needs atoms, as soon
    // as too many lines have one, the rest is not looked for.
    const size_t wordsOfBits = (lines + 63U) / 64U;
    std::vector<std::vector<uint64_t>> words(entry.words.size());
    std::vector<uint64_t> anyWord(wordsOfBits, 0U);
    bool busy = false;
    for (size_t word = 0U; word < entry.words.size() && !busy; ++word) {
      findWord(entry, word, i_block, i_messages, words[word]);
      if (entry.plan.kind() == PLAN_PREFILTER) {
        size_t count = 0U;
        for (size_t at = 0U; at < wordsOfBits; ++at) {
          anyWord[at] |= words[word][at];
          count += static_cast<size_t>(std::popcount(anyWord[at]));
        }
        busy = count * BUSY_LINES_IN > lines;
      }
    }
    if (busy) {
      m_skip[index] = SKIP_BLOCKS;
      ++o_stats.regexes;
      continue;
    }
    std::vector<uint64_t>& yes = m_yes[index];
    std::vector<uint64_t>& ask = m_ask[index];
    yes.assign(wordsOfBits, 0U);
    ask.assign(wordsOfBits, 0U);
    if (entry.plan.kind() == PLAN_LITERALS) {
      for (size_t word = 0U; word < words.size(); ++word) {
        std::vector<uint64_t>& into = entry.words[word].exact ? yes : ask;
        for (size_t at = 0U; at < wordsOfBits; ++at) {
          into[at] |= words[word][at];
        }
      }
      for (size_t at = 0U; at < wordsOfBits; ++at) {
        ask[at] &= ~yes[at];  // what is known is not asked
      }
      ++o_stats.literals;
    } else {
      // The atoms found in each line that has any of their words.
      std::vector<int> found;
      for (size_t line = 0U; line < lines; ++line) {
        if (!testBit(anyWord, line)) {
          continue;
        }
        found.clear();
        for (size_t word = 0U; word < words.size(); ++word) {
          if (testBit(words[word], line)) {
            found.push_back(static_cast<int>(word));
          }
        }
        if (entry.plan.potentialMatch(found)) {
          setBit(ask, line);
        }
      }
      ++o_stats.candidates;
    }
    m_modes[index] = MODE_PLAN;
    m_possible[index] = (anyBit(yes) || anyBit(ask)) ? 1U : 0U;
  }
}

bool RowPatterns::anyPossible() const {
  return std::ranges::any_of(m_possible,
                             [](const uint8_t i_one) { return i_one != 0U; });
}

Answer RowPatterns::ask(const size_t i_pattern, const size_t i_line) const {
  if (m_modes[i_pattern] == MODE_REGEX) {
    return Answer::ANSWER_ASK;
  }
  if (testBit(m_yes[i_pattern], i_line)) {
    return Answer::ANSWER_YES;
  }
  return testBit(m_ask[i_pattern], i_line) ? Answer::ANSWER_ASK
                                           : Answer::ANSWER_NO;
}

Answer RowPatterns::askAny(const size_t i_line) const {
  bool ask = false;
  for (size_t index = 0U; index < m_modes.size(); ++index) {
    const bool regex = m_modes[index] == MODE_REGEX;
    if (!regex && testBit(m_yes[index], i_line)) {
      return Answer::ANSWER_YES;
    }
    ask = ask || regex || testBit(m_ask[index], i_line);
  }
  return ask ? Answer::ANSWER_ASK : Answer::ANSWER_NO;
}

}  // namespace iv::logcat
