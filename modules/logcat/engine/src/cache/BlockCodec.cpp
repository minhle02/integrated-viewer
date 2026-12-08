#include "BlockCodec.h"

#include <zstd.h>

#include <algorithm>
#include <format>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "Bytes.h"

namespace iv::logcat {
namespace {

constexpr int ZSTD_LEVEL = 3;
// No frame of a block of 1 MB comes near this. A bigger size is taken for
// bytes that are not a block, rather than tried.
constexpr uint64_t MOST_RAW_BYTES = uint64_t{1} << 28U;
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";
constexpr size_t CLOCK_SIZE = 12U;  // HH:MM:SS.mmm

// How a block's meta frame says its clocks are kept.
enum BlockFlag : uint8_t {
  BLOCK_FLAG_CLOCK_TEXT = 1U,  // as written, not as ms
};

base::Error notABlock(const std::string_view i_why) {
  return {base::ERROR_CODE_IO,
          std::format("the cache holds a damaged block: {}", i_why)};
}

// "HH:MM:SS.mmm" in ms of the day, if it is written so, with minutes and
// seconds below 60, so that it is written back the same.
std::optional<int64_t> msOf(const std::string_view i_clock) {
  if (i_clock.size() != CLOCK_SIZE || i_clock[2] != ':' || i_clock[5] != ':' ||
      i_clock[8] != '.') {
    return std::nullopt;
  }
  int64_t parts[4] = {};
  const size_t starts[4] = {0U, 3U, 6U, 9U};
  const size_t sizes[4] = {2U, 2U, 2U, 3U};
  for (size_t part = 0U; part < 4U; ++part) {
    for (size_t at = starts[part]; at < starts[part] + sizes[part]; ++at) {
      const char digit = i_clock[at];
      if (digit < '0' || digit > '9') {
        return std::nullopt;
      }
      parts[part] = parts[part] * 10 + (digit - '0');
    }
  }
  if (parts[1] >= 60 || parts[2] >= 60) {
    return std::nullopt;
  }
  return ((parts[0] * 60 + parts[1]) * 60 + parts[2]) * 1000 + parts[3];
}

// Writes "HH:MM:SS.mmm" at o_out.
void writeClock(const int64_t i_ms, char* const o_out) {
  const auto put = [o_out](const size_t i_at, int64_t i_value,
                           const size_t i_digits) {
    for (size_t digit = i_digits; digit > 0U; --digit) {
      o_out[i_at + digit - 1U] = static_cast<char>('0' + i_value % 10);
      i_value /= 10;
    }
  };
  put(0U, i_ms / 3'600'000 % 100, 2U);
  o_out[2] = ':';
  put(3U, i_ms / 60'000 % 60, 2U);
  o_out[5] = ':';
  put(6U, i_ms / 1000 % 60, 2U);
  o_out[8] = '.';
  put(9U, i_ms % 1000, 3U);
}

// The number of a text in a dictionary, added if it is new.
uint32_t numberOf(std::unordered_map<std::string_view, uint32_t>& o_numbers,
                  std::vector<std::string_view>& o_texts,
                  const std::string_view i_text) {
  const auto [found, added] =
      o_numbers.try_emplace(i_text, static_cast<uint32_t>(o_texts.size()));
  if (added) {
    o_texts.push_back(i_text);
  }
  return found->second;
}

uint64_t hashOf(const std::string_view i_text) {
  uint64_t hash = 14'695'981'039'346'656'037ULL;  // FNV-1a
  for (const char letter : i_text) {
    hash ^= static_cast<uint8_t>(letter);
    hash *= 1'099'511'628'211ULL;
  }
  return hash;
}

std::string_view asText(const std::span<const std::byte> i_bytes) {
  return {reinterpret_cast<const char*>(i_bytes.data()), i_bytes.size()};
}

}  // namespace

struct BlockCodec::Zstd {
  Zstd() : compress(ZSTD_createCCtx()), decompress(ZSTD_createDCtx()) {
    ZSTD_CCtx_setParameter(compress, ZSTD_c_compressionLevel, ZSTD_LEVEL);
    // A damaged frame is then found when it is read.
    ZSTD_CCtx_setParameter(compress, ZSTD_c_checksumFlag, 1);
  }
  Zstd(const Zstd&) = delete;
  Zstd& operator=(const Zstd&) = delete;
  ~Zstd() {
    ZSTD_freeCCtx(compress);
    ZSTD_freeDCtx(decompress);
  }

  ZSTD_CCtx* compress;
  ZSTD_DCtx* decompress;
};

BlockCodec::BlockCodec() = default;
BlockCodec::BlockCodec(BlockCodec&& i_other) noexcept = default;
BlockCodec& BlockCodec::operator=(BlockCodec&& i_other) noexcept = default;
BlockCodec::~BlockCodec() = default;

std::expected<EncodedBlock, base::Error> BlockCodec::encode(
    const std::span<const LogLine> i_lines,
    const std::span<const uint32_t> i_lengths, const uint64_t i_sourceOffset) {
  if (i_lines.size() != i_lengths.size()) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "a length for each line is needed"});
  }
  EncodedBlock encoded;
  BlockRecord& record = encoded.record;
  record.sourceOffset = i_sourceOffset;
  record.lineCount = static_cast<uint32_t>(i_lines.size());

  // The dictionaries, the date, and whether the clocks can be kept as ms.
  std::unordered_map<std::string_view, uint32_t> pidNumbers;
  std::unordered_map<std::string_view, uint32_t> tidNumbers;
  std::unordered_map<std::string_view, uint32_t> tagNumbers;
  std::vector<std::string_view> pids;
  std::vector<std::string_view> tids;
  std::vector<std::string_view> tags;
  std::string_view date;
  bool clocksAsMs = true;
  for (const LogLine& line : i_lines) {
    record.levels = static_cast<uint8_t>(record.levels | (1U << line.level));
    if (line.level == LOG_LEVEL_UNKNOWN) {
      continue;
    }
    if (date.data() == nullptr) {
      date = line.date;
    } else if (line.date != date) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                      std::format("a block holds one date, not {} and {}", date,
                                  line.date)});
    }
    clocksAsMs = clocksAsMs && msOf(line.clockTime).has_value();
  }
  record.date = std::string(date);

  auto& [meta, columns, messages] = m_raw;
  meta.clear();
  columns.clear();
  messages.clear();
  ByteWriter columnOut(columns);
  for (const LogLine& line : i_lines) {
    columnOut.u8(static_cast<uint8_t>(line.level));
  }
  const auto numbers =
      [&](std::unordered_map<std::string_view, uint32_t>& o_map,
          std::vector<std::string_view>& o_texts,
          std::string_view LogLine::* i_field) {
        for (const LogLine& line : i_lines) {
          columnOut.varint(line.level == LOG_LEVEL_UNKNOWN
                               ? 0U
                               : numberOf(o_map, o_texts, line.*i_field));
        }
      };
  numbers(pidNumbers, pids, &LogLine::pid);
  numbers(tidNumbers, tids, &LogLine::tid);
  numbers(tagNumbers, tags, &LogLine::tag);
  int64_t before = 0;
  for (const LogLine& line : i_lines) {
    if (line.level == LOG_LEVEL_UNKNOWN) {
      if (clocksAsMs) {
        columnOut.signedVarint(0);
      } else {
        columnOut.text({});
      }
      continue;
    }
    if (!clocksAsMs) {
      columnOut.text(line.clockTime);
      continue;
    }
    const int64_t ms = *msOf(line.clockTime);
    columnOut.signedVarint(ms - before);
    before = ms;
    if (record.firstMs < 0) {
      record.firstMs = static_cast<int32_t>(ms);
    }
    record.lastMs = static_cast<int32_t>(ms);
  }
  for (const uint32_t length : i_lengths) {
    columnOut.varint(length);
    record.sourceBytes += length;
  }

  ByteWriter metaOut(meta);
  metaOut.varint(i_lines.size());
  metaOut.varint(i_sourceOffset);
  metaOut.u8(clocksAsMs ? 0U : BLOCK_FLAG_CLOCK_TEXT);
  metaOut.text(date);
  for (const auto* const dictionary : {&pids, &tids, &tags}) {
    metaOut.varint(dictionary->size());
    for (const std::string_view text : *dictionary) {
      metaOut.text(text);
    }
  }
  for (const std::string_view tag : tags) {
    const uint64_t hash = hashOf(tag);
    record.tagBloom |=
        (uint64_t{1} << (hash & 63U)) | (uint64_t{1} << ((hash >> 6U) & 63U));
  }

  ByteWriter messageOut(messages);
  for (size_t index = 0U; index < i_lines.size(); ++index) {
    if (index > 0U) {
      messageOut.u8('\n');
    }
    messageOut.bytes(std::as_bytes(std::span(i_lines[index].message)));
  }

  for (uint8_t frame = 0U; frame < BLOCK_FRAME_MAX; ++frame) {
    const size_t start = encoded.bytes.size();
    std::vector<std::byte> compressed;
    if (auto done = compress(m_raw.at(frame), compressed); !done) {
      return std::unexpected(std::move(done.error()));
    }
    encoded.bytes.insert(encoded.bytes.end(), compressed.begin(),
                         compressed.end());
    record.frameSizes.at(frame) =
        static_cast<uint32_t>(encoded.bytes.size() - start);
  }
  return encoded;
}

uint64_t BlockCodec::bytesFor(const BlockRecord& i_record,
                              const DecodePart i_part) {
  if (i_part == DECODE_ALL) {
    return i_record.packBytes();
  }
  return uint64_t{i_record.frameSizes[BLOCK_FRAME_META]} +
         i_record.frameSizes[BLOCK_FRAME_COLUMNS];
}

std::expected<void, base::Error> BlockCodec::decode(
    const std::span<const std::byte> i_frames, const BlockRecord& i_record,
    const DecodePart i_part, DecodedBlock& o_block) {
  if (i_frames.size() < bytesFor(i_record, i_part) ||
      i_frames.size() > i_record.packBytes()) {
    return std::unexpected(notABlock("its size is not the one recorded"));
  }
  const uint8_t frameCount =
      i_part == DECODE_ALL ? BLOCK_FRAME_MAX : BLOCK_FRAME_MESSAGES;
  size_t at = 0U;
  for (uint8_t frame = 0U; frame < frameCount; ++frame) {
    const uint32_t size = i_record.frameSizes.at(frame);
    if (auto done =
            decompress(i_frames.subspan(at, size), o_block.raw.at(frame));
        !done) {
      return std::unexpected(std::move(done.error()));
    }
    at += size;
  }
  if (i_part != DECODE_ALL) {
    o_block.raw[BLOCK_FRAME_MESSAGES].clear();
  }

  ByteReader meta(o_block.raw[BLOCK_FRAME_META]);
  const uint64_t count = meta.varint();
  o_block.sourceOffset = meta.varint();
  const uint8_t flags = meta.u8();
  const std::string_view date = meta.text();
  std::array<std::vector<std::string_view>, 3U> dictionaries;
  for (std::vector<std::string_view>& dictionary : dictionaries) {
    const uint64_t size = meta.varint();
    // Each text takes a byte at least.
    if (size > meta.left()) {
      return std::unexpected(notABlock("a dictionary is too long"));
    }
    dictionary.resize(static_cast<size_t>(size));
    for (std::string_view& text : dictionary) {
      text = meta.text();
    }
  }
  if (meta.failed() || count != i_record.lineCount) {
    return std::unexpected(notABlock("its meta frame is not right"));
  }

  ByteReader columns(o_block.raw[BLOCK_FRAME_COLUMNS]);
  const auto lineCount = static_cast<size_t>(count);
  if (columns.left() < lineCount) {
    return std::unexpected(notABlock("its columns are too short"));
  }
  o_block.lines.assign(lineCount, LogLine{});
  for (LogLine& line : o_block.lines) {
    const uint8_t level = columns.u8();
    line.level = level < LOG_LEVEL_MAX ? static_cast<LogLevel>(level)
                                       : LOG_LEVEL_UNKNOWN;
  }
  for (size_t field = 0U; field < dictionaries.size(); ++field) {
    std::string_view LogLine::* const member = field == 0U   ? &LogLine::pid
                                               : field == 1U ? &LogLine::tid
                                                             : &LogLine::tag;
    const std::vector<std::string_view>& dictionary = dictionaries.at(field);
    for (LogLine& line : o_block.lines) {
      const uint64_t number = columns.varint();
      if (line.level == LOG_LEVEL_UNKNOWN) {
        continue;
      }
      if (number >= dictionary.size()) {
        return std::unexpected(notABlock("a number is not in its dictionary"));
      }
      line.*member = dictionary[static_cast<size_t>(number)];
    }
  }
  if ((flags & BLOCK_FLAG_CLOCK_TEXT) != 0U) {
    for (LogLine& line : o_block.lines) {
      line.clockTime = columns.text();
    }
  } else {
    o_block.clocks.resize(lineCount * CLOCK_SIZE);
    int64_t ms = 0;
    for (size_t index = 0U; index < lineCount; ++index) {
      ms += columns.signedVarint();
      char* const clock = o_block.clocks.data() + index * CLOCK_SIZE;
      writeClock(ms < 0 ? 0 : ms, clock);
      o_block.lines[index].clockTime = {clock, CLOCK_SIZE};
    }
  }
  o_block.lengths.resize(lineCount);
  for (uint32_t& length : o_block.lengths) {
    length = static_cast<uint32_t>(columns.varint());
  }
  if (columns.failed()) {
    return std::unexpected(notABlock("its columns are not right"));
  }

  std::string_view messages = asText(o_block.raw[BLOCK_FRAME_MESSAGES]);
  for (LogLine& line : o_block.lines) {
    if (line.level == LOG_LEVEL_UNKNOWN) {
      line.clockTime = {};
    } else {
      line.date = date;
      line.levelText = LEVEL_LETTERS.substr(line.level, 1U);
    }
    if (i_part == DECODE_ALL) {
      const size_t end = std::min(messages.find('\n'), messages.size());
      line.message = messages.substr(0U, end);
      messages.remove_prefix(std::min(end + 1U, messages.size()));
    }
    if (line.level == LOG_LEVEL_UNKNOWN) {
      line.text = line.message;
    }
  }
  return {};
}

std::expected<void, base::Error> BlockCodec::compress(
    const std::span<const std::byte> i_raw, std::vector<std::byte>& o_out) {
  if (!m_zstd) {
    m_zstd = std::make_unique<Zstd>();
  }
  o_out.resize(ZSTD_compressBound(i_raw.size()));
  const size_t written = ZSTD_compress2(
      m_zstd->compress, o_out.data(), o_out.size(), i_raw.data(), i_raw.size());
  if (ZSTD_isError(written) != 0U) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO,
        std::format("cannot compress: {}", ZSTD_getErrorName(written))});
  }
  o_out.resize(written);
  return {};
}

std::expected<void, base::Error> BlockCodec::decompress(
    const std::span<const std::byte> i_frame, std::vector<std::byte>& o_raw) {
  if (!m_zstd) {
    m_zstd = std::make_unique<Zstd>();
  }
  const unsigned long long size =
      ZSTD_getFrameContentSize(i_frame.data(), i_frame.size());
  if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN ||
      size > MOST_RAW_BYTES) {
    return std::unexpected(notABlock("a frame is not zstd"));
  }
  o_raw.resize(static_cast<size_t>(size));
  const size_t read =
      ZSTD_decompressDCtx(m_zstd->decompress, o_raw.data(), o_raw.size(),
                          i_frame.data(), i_frame.size());
  if (ZSTD_isError(read) != 0U || read != o_raw.size()) {
    return std::unexpected(notABlock(ZSTD_isError(read) != 0U
                                         ? ZSTD_getErrorName(read)
                                         : "a frame is short"));
  }
  return {};
}

}  // namespace iv::logcat
