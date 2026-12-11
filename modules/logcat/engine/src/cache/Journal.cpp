#include "Journal.h"

#include <array>
#include <span>

#include "Bytes.h"

namespace iv::logcat {
namespace {

enum RecordKind : uint8_t {
  RECORD_KIND_HEADER = 1,
  RECORD_KIND_BLOCK = 2,
  RECORD_KIND_SEALED = 3,
};

constexpr uint32_t MAGIC = 0x434C5649U;  // "IVLC"
// No record comes near this: a longer one is taken for bytes that are not a
// record.
constexpr uint32_t MOST_RECORD_BYTES = 1U << 16U;
// Length, then checksum.
constexpr size_t FRAMING_BYTES = 8U;
// How much is read at once.
constexpr size_t READ_SIZE = size_t{1} << 16U;

constexpr std::array<uint32_t, 256> crcTable() {
  std::array<uint32_t, 256> table{};
  for (uint32_t index = 0U; index < 256U; ++index) {
    uint32_t value = index;
    for (int bit = 0; bit < 8; ++bit) {
      value = (value & 1U) != 0U ? (value >> 1U) ^ 0xEDB88320U : value >> 1U;
    }
    table.at(index) = value;
  }
  return table;
}

constexpr std::array<uint32_t, 256> CRC_TABLE = crcTable();

uint32_t crc32(const std::span<const std::byte> i_bytes) {
  uint32_t crc = 0xFFFFFFFFU;
  for (const std::byte byte : i_bytes) {
    crc =
        CRC_TABLE.at((crc ^ static_cast<uint8_t>(byte)) & 0xFFU) ^ (crc >> 8U);
  }
  return crc ^ 0xFFFFFFFFU;
}

// A record around a payload.
std::vector<std::byte> framed(const RecordKind i_kind,
                              const std::vector<std::byte>& i_payload) {
  std::vector<std::byte> body;
  ByteWriter bodyOut(body);
  bodyOut.u8(i_kind);
  bodyOut.bytes(i_payload);
  std::vector<std::byte> out;
  ByteWriter recordOut(out);
  recordOut.u32(static_cast<uint32_t>(body.size()));
  recordOut.bytes(body);
  recordOut.u32(crc32(body));
  return out;
}

std::optional<BlockRecord> blockOf(ByteReader& io_in) {
  BlockRecord record;
  record.packOffset = io_in.u64();
  for (uint32_t& size : record.frameSizes) {
    size = io_in.u32();
  }
  record.sourceOffset = io_in.u64();
  record.sourceBytes = io_in.u64();
  record.lineCount = io_in.u32();
  record.summary.levels = io_in.u8();
  record.firstMs = static_cast<int32_t>(io_in.u32());
  record.lastMs = static_cast<int32_t>(io_in.u32());
  record.tagBloom = io_in.u64();
  record.date = std::string(io_in.text());
  if (io_in.failed() || !io_in.atEnd()) {
    return std::nullopt;
  }
  return record;
}

}  // namespace

std::expected<void, base::Error> Journal::read(ports::ByteSource& i_source,
                                               JournalRead& io_read) {
  if (io_read.sealed || io_read.foreign) {
    return {};
  }
  // What is left of the source, read whole: a journal is small, about 80 bytes
  // a block of 1 MB.
  std::vector<std::byte> bytes;
  const uint64_t size = i_source.size();
  while (io_read.goodBytes + bytes.size() < size) {
    const size_t start = bytes.size();
    bytes.resize(start + READ_SIZE);
    const auto count = i_source.read(io_read.goodBytes + start,
                                     std::span(bytes).subspan(start));
    if (!count) {
      return std::unexpected(count.error());
    }
    bytes.resize(start + *count);
    if (*count == 0U) {
      break;
    }
  }

  std::span<const std::byte> rest(bytes);
  while (rest.size() >= FRAMING_BYTES) {
    ByteReader framing(rest);
    const uint32_t length = framing.u32();
    if (length == 0U || length > MOST_RECORD_BYTES ||
        rest.size() < FRAMING_BYTES + length) {
      break;  // torn, or not a record
    }
    const std::span<const std::byte> body = rest.subspan(4U, length);
    ByteReader check(rest.subspan(4U + length, 4U));
    if (check.u32() != crc32(body)) {
      break;
    }
    ByteReader in(body);
    const auto kind = static_cast<RecordKind>(in.u8());
    const bool first = io_read.goodBytes == 0U;
    if (first != (kind == RECORD_KIND_HEADER)) {
      io_read.foreign = true;
      return {};
    }
    if (kind == RECORD_KIND_HEADER) {
      const uint32_t magic = in.u32();
      const uint32_t format = in.u32();
      const std::string_view identity = in.text();
      if (in.failed() || magic != MAGIC || format != FORMAT) {
        io_read.foreign = true;
        return {};
      }
      io_read.identity = std::string(identity);
    } else if (kind == RECORD_KIND_BLOCK) {
      std::optional<BlockRecord> record = blockOf(in);
      if (!record) {
        break;
      }
      io_read.records.push_back(std::move(*record));
    } else if (kind == RECORD_KIND_SEALED) {
      io_read.sealedSourceSize = in.u64();
      io_read.sealed = !in.failed();
    } else {
      break;
    }
    io_read.goodBytes += FRAMING_BYTES + length;
    rest = rest.subspan(FRAMING_BYTES + length);
    if (io_read.sealed) {
      break;
    }
  }
  return {};
}

std::vector<std::byte> Journal::header(const std::string_view i_identity,
                                       const uint32_t i_format) {
  std::vector<std::byte> payload;
  ByteWriter out(payload);
  out.u32(MAGIC);
  out.u32(i_format);
  out.text(i_identity);
  return framed(RECORD_KIND_HEADER, payload);
}

std::vector<std::byte> Journal::record(const BlockRecord& i_record) {
  std::vector<std::byte> payload;
  ByteWriter out(payload);
  out.u64(i_record.packOffset);
  for (const uint32_t size : i_record.frameSizes) {
    out.u32(size);
  }
  out.u64(i_record.sourceOffset);
  out.u64(i_record.sourceBytes);
  out.u32(i_record.lineCount);
  out.u8(i_record.summary.levels);
  out.u32(static_cast<uint32_t>(i_record.firstMs));
  out.u32(static_cast<uint32_t>(i_record.lastMs));
  out.u64(i_record.tagBloom);
  out.text(i_record.date);
  return framed(RECORD_KIND_BLOCK, payload);
}

std::vector<std::byte> Journal::sealed(const uint64_t i_sourceSize) {
  std::vector<std::byte> payload;
  ByteWriter out(payload);
  out.u64(i_sourceSize);
  return framed(RECORD_KIND_SEALED, payload);
}

}  // namespace iv::logcat
