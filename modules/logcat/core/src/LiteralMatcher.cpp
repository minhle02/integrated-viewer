#include "iv/logcat/core/LiteralMatcher.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace iv::logcat {
namespace {

constexpr size_t NONE = static_cast<size_t>(-1);

bool isLetter(const uint8_t i_byte) {
  return (i_byte >= 'a' && i_byte <= 'z') || (i_byte >= 'A' && i_byte <= 'Z');
}

uint8_t lowerOf(const uint8_t i_byte) {
  return i_byte >= 'A' && i_byte <= 'Z' ? static_cast<uint8_t>(i_byte + 32U)
                                        : i_byte;
}

bool isWordByte(const uint8_t i_byte) {
  return (i_byte >= '0' && i_byte <= '9') || isLetter(i_byte) || i_byte == '_';
}

// How common a byte is in the text of logs, from 0 for the rarest to 255, so
// that the literal is searched for by the byte that will be found least often.
// It is a guess by kinds of byte; it changes only how fast, not what is found.
constexpr std::array<uint8_t, 256> makeCommonness() {
  std::array<uint8_t, 256> table{};
  for (size_t byte = 0U; byte < 256U; ++byte) {
    uint8_t score = 12U;  // control bytes, and the bytes of UTF-8
    const auto letter = static_cast<char>(byte);
    if (byte >= 0x80U) {
      score = 20U;
    } else if (letter == ' ') {
      score = 255U;
    } else if (letter >= 'a' && letter <= 'z') {
      score = 200U;
    } else if (letter >= '0' && letter <= '9') {
      score = 180U;
    } else if (letter >= 'A' && letter <= 'Z') {
      score = 90U;
    } else if (letter == ':' || letter == '.' || letter == '-' ||
               letter == '_' || letter == '/' || letter == '=' ||
               letter == ',' || letter == '(' || letter == ')') {
      score = 130U;
    } else if (byte >= 0x21U && byte < 0x7FU) {
      score = 40U;  // the other punctuation
    }
    table[byte] = score;
  }
  // The commonest letters.
  for (const char common : {'e', 't', 'a', 'o', 'i', 'n', 's', 'r'}) {
    table[static_cast<uint8_t>(common)] = 240U;
  }
  for (const char rare : {'q', 'z', 'x', 'j', 'k', 'v', 'w', 'y'}) {
    table[static_cast<uint8_t>(rare)] = 110U;
  }
  return table;
}
constexpr std::array<uint8_t, 256> COMMONNESS = makeCommonness();

// How common a byte is when either of its cases is found.
uint8_t commonnessOf(const uint8_t i_byte, const bool i_caseless) {
  if (i_caseless && isLetter(i_byte)) {
    const uint8_t lower = lowerOf(i_byte);
    return std::max(COMMONNESS[lower], COMMONNESS[lower - 32U]);
  }
  return COMMONNESS[i_byte];
}

// The first place in the i_size bytes where a byte is the lower-case letter
// i_lower, or its upper-case, or NONE. Eight bytes at a time: the bytes are
// folded with an or of 0x20, which gives a letter's lower case and makes no
// other byte one, then compared with the letter by the test for a zero byte.
size_t findFolded(const char* const i_text, const size_t i_size,
                  const uint8_t i_lower) {
  constexpr uint64_t ONES = 0x0101010101010101ULL;
  constexpr uint64_t HIGHS = 0x8080808080808080ULL;
  const uint64_t wanted = ONES * i_lower;
  size_t at = 0U;
  for (; at + 8U <= i_size; at += 8U) {
    uint64_t word = 0U;
    std::memcpy(&word, i_text + at, 8U);
    const uint64_t zeros = (word | (ONES * 0x20U)) ^ wanted;
    if (((zeros - ONES) & ~zeros & HIGHS) != 0U) {
      break;  // there is one in these eight: find it below
    }
  }
  for (; at < i_size; ++at) {
    if (lowerOf(static_cast<uint8_t>(i_text[at])) == i_lower &&
        (static_cast<uint8_t>(i_text[at]) | 0x20U) == i_lower) {
      return at;
    }
  }
  return NONE;
}

}  // namespace

LiteralMatcher::Probe LiteralMatcher::probeAt(const PlanLiteral& i_literal,
                                              const size_t i_at) {
  Probe probe;
  probe.at = i_at;
  probe.byte = static_cast<uint8_t>(i_literal.bytes[i_at]);
  probe.fold = i_literal.caseless && isLetter(probe.byte);
  if (probe.fold) {
    probe.byte = lowerOf(probe.byte);
  }
  return probe;
}

LiteralMatcher::LiteralMatcher(const std::span<const PlanLiteral> i_literals) {
  m_literals.reserve(i_literals.size());
  for (const PlanLiteral& literal : i_literals) {
    Prepared prepared;
    prepared.literal = literal;
    prepared.never =
        literal.bytes.empty() || literal.bytes.find('\n') != std::string::npos;
    // The byte searched for is the least common, and the last of those that
    // are: a text of repeated bytes is passed over by the later ones.
    uint8_t least = 255U;
    for (size_t at = 0U; at < literal.bytes.size(); ++at) {
      const auto byte = static_cast<uint8_t>(literal.bytes[at]);
      const uint8_t score = commonnessOf(byte, literal.caseless);
      if (score <= least) {
        least = score;
        prepared.probe = probeAt(literal, at);
      }
    }
    m_literals.push_back(std::move(prepared));
  }
}

size_t LiteralMatcher::findBegin(const Prepared& i_literal,
                                 const Probe& i_probe,
                                 const std::string_view i_text,
                                 const size_t i_from) {
  const PlanLiteral& literal = i_literal.literal;
  const size_t size = literal.bytes.size();
  if (i_literal.never || i_text.size() < size) {
    return NONE;
  }
  const size_t last = i_text.size() - size;  // the last place it can begin
  size_t begin = i_from;
  while (begin <= last) {
    // Look for the rare byte where it would be if the literal began from
    // begin on, as far as it can.
    const char* const window = i_text.data() + begin + i_probe.at;
    const size_t count = last - begin + 1U;
    size_t found = NONE;
    if (i_probe.fold) {
      found = findFolded(window, count, i_probe.byte);
    } else if (const void* const hit =
                   std::memchr(window, i_probe.byte, count)) {
      found = static_cast<size_t>(static_cast<const char*>(hit) - window);
    }
    if (found == NONE) {
      return NONE;
    }
    begin += found;
    // The rest of the literal, and its boundaries.
    const char* const at = i_text.data() + begin;
    bool same = true;
    if (literal.caseless) {
      // Only letters fold, so "@" is not "`" though they differ by 0x20.
      for (size_t index = 0U; index < size && same; ++index) {
        same = lowerOf(static_cast<uint8_t>(at[index])) ==
               lowerOf(static_cast<uint8_t>(literal.bytes[index]));
      }
    } else {
      same = std::memcmp(at, literal.bytes.data(), size) == 0;
    }
    if (same) {
      const auto isWordAt = [&i_text](const size_t i_at) {
        return i_at < i_text.size() &&
               isWordByte(static_cast<uint8_t>(i_text[i_at]));
      };
      const bool before = begin > 0U && isWordAt(begin - 1U);
      const bool after = isWordAt(begin + size);
      if ((!literal.boundaryBefore || before != isWordAt(begin)) &&
          (!literal.boundaryAfter || isWordAt(begin + size - 1U) != after)) {
        return begin;
      }
    }
    ++begin;
  }
  return NONE;
}

LiteralMatcher::Scan::Scan(const LiteralMatcher& i_matcher,
                           const std::string_view i_text)
    : m_matcher(&i_matcher),
      m_text(i_text),
      m_from(i_matcher.m_literals.size(), 0U),
      m_begin(i_matcher.m_literals.size(), NONE),
      m_known(i_matcher.m_literals.size(), false) {
  m_probes.reserve(i_matcher.m_literals.size());
  for (const Prepared& prepared : i_matcher.m_literals) {
    m_probes.push_back(prepared.probe);
  }
  if (i_text.size() < SAMPLE_FROM) {
    return;
  }
  // How often each byte is in a few places of the text: its start, middle and
  // end are enough to tell the bytes that are common here from the rare.
  std::array<uint32_t, 256> counts{};
  for (size_t part = 0U; part < SAMPLE_PARTS; ++part) {
    const size_t at =
        (i_text.size() - SAMPLE_PART) * part / (SAMPLE_PARTS - 1U);
    for (size_t index = 0U; index < SAMPLE_PART; ++index) {
      ++counts[static_cast<uint8_t>(i_text[at + index])];
    }
  }
  for (size_t literal = 0U; literal < m_probes.size(); ++literal) {
    const Prepared& prepared = i_matcher.m_literals[literal];
    if (prepared.never) {
      continue;
    }
    // A byte found in either case counts both, and a letter that is folded is
    // searched for more slowly than another byte, which counts for something.
    const std::string& bytes = prepared.literal.bytes;
    uint64_t least = ~uint64_t{0};
    for (size_t at = 0U; at < bytes.size(); ++at) {
      const auto byte = static_cast<uint8_t>(bytes[at]);
      uint64_t cost = counts[byte];
      if (prepared.literal.caseless && isLetter(byte)) {
        cost = counts[lowerOf(byte)] + counts[lowerOf(byte) - 32U];
        cost += cost / 4U;
      }
      if (cost <= least) {
        least = cost;
        m_probes[literal] = probeAt(prepared.literal, at);
      }
    }
  }
}

void LiteralMatcher::Scan::find(const size_t i_literal) {
  if (!m_known[i_literal]) {
    m_begin[i_literal] =
        findBegin(m_matcher->m_literals[i_literal], m_probes[i_literal], m_text,
                  m_from[i_literal]);
    m_known[i_literal] = true;
  }
}

std::optional<LiteralHit> LiteralMatcher::Scan::next() {
  size_t best = NONE;
  for (size_t literal = 0U; literal < m_begin.size(); ++literal) {
    find(literal);
    if (m_begin[literal] != NONE &&
        (best == NONE || m_begin[literal] < m_begin[best])) {
      best = literal;
    }
  }
  if (best == NONE) {
    return std::nullopt;
  }
  const size_t begin = m_begin[best];
  const LiteralHit hit{
      begin, begin + m_matcher->m_literals[best].literal.bytes.size(), best};
  m_from[best] = begin + 1U;
  m_known[best] = false;
  return hit;
}

void LiteralMatcher::Scan::skipLiteralTo(const size_t i_literal,
                                         const size_t i_offset) {
  if (m_from[i_literal] < i_offset) {
    m_from[i_literal] = i_offset;
  }
  // A hit known to begin before the offset is no longer wanted.
  if (m_known[i_literal] && m_begin[i_literal] != NONE &&
      m_begin[i_literal] < i_offset) {
    m_known[i_literal] = false;
  }
}

void LiteralMatcher::Scan::skipTo(const size_t i_offset) {
  for (size_t literal = 0U; literal < m_begin.size(); ++literal) {
    skipLiteralTo(literal, i_offset);
  }
}

bool LiteralMatcher::contains(const std::string_view i_text) const {
  // A short text, which is looked at often, is searched for each literal with
  // nothing to allocate; a long one is sampled first, as a scan does.
  if (i_text.size() >= Scan::SAMPLE_FROM) {
    Scan scanning = scan(i_text);
    return scanning.next().has_value();
  }
  return std::ranges::any_of(m_literals, [i_text](const Prepared& i_literal) {
    return findBegin(i_literal, i_literal.probe, i_text, 0U) != NONE;
  });
}

}  // namespace iv::logcat
