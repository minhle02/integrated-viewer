#include "iv/logcat/core/MessagePatterns.h"

#include <algorithm>
#include <cstring>

namespace iv::logcat {
namespace {

// The most atoms of a pattern that are remembered for a line, one bit each.
constexpr size_t MOST_ATOMS = 64U;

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

}  // namespace

bool MessageBlock::ascii() const {
  if (!m_ascii) {
    constexpr uint64_t HIGHS = 0x8080808080808080ULL;
    bool all = true;
    size_t at = 0U;
    for (; at + 8U <= m_text.size() && all; at += 8U) {
      uint64_t word = 0U;
      std::memcpy(&word, m_text.data() + at, 8U);
      all = (word & HIGHS) == 0U;
    }
    for (; at < m_text.size() && all; ++at) {
      all = static_cast<uint8_t>(m_text[at]) < 0x80U;
    }
    m_ascii = all;
  }
  return *m_ascii;
}

MessagePatterns::MessagePatterns(const std::span<const TextMatch> i_patterns) {
  m_entries.reserve(i_patterns.size());
  for (const TextMatch& match : i_patterns) {
    Entry entry{PatternPlan::of(match), std::nullopt};
    if (entry.plan.kind() == PLAN_LITERALS &&
        entry.plan.literals().size() <= MOST_LITERALS) {
      entry.matcher.emplace(entry.plan.literals());
    } else if (entry.plan.kind() == PLAN_PREFILTER &&
               entry.plan.atoms().size() <= MOST_ATOMS) {
      // The atoms are looked for ignoring the case of ASCII letters, as they
      // are in lower case.
      std::vector<PlanLiteral> atoms;
      for (const std::string& atom : entry.plan.atoms()) {
        PlanLiteral literal;
        literal.bytes = atom;
        literal.caseless = true;
        atoms.push_back(std::move(literal));
      }
      entry.matcher.emplace(atoms);
    }
    m_entries.push_back(std::move(entry));
  }
  m_modes.assign(m_entries.size(), MODE_REGEX);
  m_possible.assign(m_entries.size(), 1U);
  m_skip.assign(m_entries.size(), 0U);
  m_lines.resize(m_entries.size());
}

void markLinesWithHit(const LiteralMatcher& i_matcher,
                      const MessageBlock& i_block,
                      std::vector<uint64_t>& o_lines) {
  const size_t lines = i_block.lineCount();
  LiteralMatcher::Scan scan = i_matcher.scan(i_block.text());
  size_t line = 0U;
  while (const auto hit = scan.next()) {
    // The hits come as the text goes on, so the line does too.
    while (line < lines && i_block.ends()[line] <= hit->begin) {
      ++line;
    }
    if (line == lines) {
      break;
    }
    if (i_block.starts()[line] <= hit->begin) {
      setBit(o_lines, line);
    }
    // The line is known to have it: go on to the next.
    scan.skipTo(static_cast<size_t>(i_block.ends()[line]) + 1U);
  }
}

void MessagePatterns::findLiterals(const Entry& i_entry,
                                   const MessageBlock& i_block,
                                   std::vector<uint64_t>& o_lines) const {
  o_lines.assign((i_block.lineCount() + 63U) / 64U, 0U);
  if (i_entry.matcher) {
    markLinesWithHit(*i_entry.matcher, i_block, o_lines);
  }
}

bool MessagePatterns::findCandidates(const Entry& i_entry,
                                     const MessageBlock& i_block,
                                     std::vector<uint64_t>& o_lines) const {
  if (!i_entry.matcher) {
    return false;
  }
  const size_t lines = i_block.lineCount();
  // The atoms found in each line that has any, in the order of the lines.
  struct Found {
    size_t line;
    uint64_t atoms;
  };
  std::vector<Found> found;
  LiteralMatcher::Scan scan = i_entry.matcher->scan(i_block.text());
  size_t line = 0U;
  while (const auto hit = scan.next()) {
    while (line < lines && i_block.ends()[line] <= hit->begin) {
      ++line;
    }
    if (line == lines) {
      break;
    }
    if (i_block.starts()[line] > hit->begin) {
      continue;
    }
    if (found.empty() || found.back().line != line) {
      found.push_back({line, 0U});
      // Too many lines have an atom: asking the engine is no slower.
      if (found.size() * BUSY_LINES_IN > lines) {
        return false;
      }
    }
    found.back().atoms |= uint64_t{1} << hit->literal;
    // This atom is known in this line: go on to the next for it.
    scan.skipLiteralTo(hit->literal,
                       static_cast<size_t>(i_block.ends()[line]) + 1U);
  }
  o_lines.assign((lines + 63U) / 64U, 0U);
  std::vector<int> atoms;
  for (const Found& one : found) {
    atoms.clear();
    for (size_t atom = 0U; atom < MOST_ATOMS; ++atom) {
      if ((one.atoms >> atom & 1U) != 0U) {
        atoms.push_back(static_cast<int>(atom));
      }
    }
    if (i_entry.plan.potentialMatch(atoms)) {
      setBit(o_lines, one.line);
    }
  }
  return true;
}

void MessagePatterns::prepare(const MessageBlock& i_block,
                              const size_t i_aliveLines,
                              MessageStats& o_stats) {
  const size_t lines = i_block.lineCount();
  // A pass over the text is not worth it for a few lines: the engine is asked
  // for each.
  const bool worth = lines > 0U && i_aliveLines * LOOKED_AT_IN >= lines;
  for (size_t index = 0U; index < m_entries.size(); ++index) {
    const Entry& entry = m_entries[index];
    m_modes[index] = MODE_REGEX;
    m_possible[index] = 1U;
    if (m_skip[index] > 0U) {
      --m_skip[index];  // it was busy in the blocks before
      ++o_stats.regexes;
      continue;
    }
    const bool usable = worth && entry.matcher &&
                        (!entry.plan.needsAsciiText() || i_block.ascii());
    if (usable && entry.plan.kind() == PLAN_LITERALS) {
      findLiterals(entry, i_block, m_lines[index]);
      m_modes[index] = MODE_LITERALS;
      m_possible[index] = anyBit(m_lines[index]) ? 1U : 0U;
      ++o_stats.literals;
    } else if (usable && entry.plan.kind() == PLAN_PREFILTER &&
               findCandidates(entry, i_block, m_lines[index])) {
      m_modes[index] = MODE_CANDIDATES;
      m_possible[index] = anyBit(m_lines[index]) ? 1U : 0U;
      ++o_stats.candidates;
    } else {
      // A pattern that needs atoms and has too many lines with them is not
      // tried again at once.
      if (usable && entry.plan.kind() == PLAN_PREFILTER) {
        m_skip[index] = SKIP_BLOCKS;
      }
      ++o_stats.regexes;
    }
  }
}

bool MessagePatterns::anyPossible() const {
  return std::ranges::any_of(m_possible,
                             [](const uint8_t i_one) { return i_one != 0U; });
}

Answer MessagePatterns::ask(const size_t i_pattern, const size_t i_line) const {
  switch (m_modes[i_pattern]) {
    case MODE_LITERALS:
      return testBit(m_lines[i_pattern], i_line) ? Answer::ANSWER_YES
                                                 : Answer::ANSWER_NO;
    case MODE_CANDIDATES:
      return testBit(m_lines[i_pattern], i_line) ? Answer::ANSWER_ASK
                                                 : Answer::ANSWER_NO;
    case MODE_REGEX:
      break;
  }
  return Answer::ANSWER_ASK;
}

Answer MessagePatterns::askAny(const size_t i_line) const {
  bool ask = false;
  for (size_t index = 0U; index < m_modes.size(); ++index) {
    switch (m_modes[index]) {
      case MODE_LITERALS:
        if (testBit(m_lines[index], i_line)) {
          return Answer::ANSWER_YES;
        }
        break;
      case MODE_CANDIDATES:
        ask = ask || testBit(m_lines[index], i_line);
        break;
      case MODE_REGEX:
        ask = true;
        break;
    }
  }
  return ask ? Answer::ANSWER_ASK : Answer::ANSWER_NO;
}

}  // namespace iv::logcat
