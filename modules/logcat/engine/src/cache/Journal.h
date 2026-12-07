#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "BlockRecord.h"
#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

namespace iv::logcat {

// What a journal holds, read so far.
struct JournalRead {
  // The identity in its header, if it has one of this format.
  std::optional<std::string> identity;
  // Its header is of another format, or it is not a journal: nothing of it
  // is trusted.
  bool foreign = false;
  std::vector<BlockRecord> records;  // in block order
  bool sealed = false;               // its writer finished it
  uint64_t sealedSourceSize = 0U;    // the size of the source it covers then
  // Where its good records end: a read goes on from here, and a writer that
  // takes it over cuts it here.
  uint64_t goodBytes = 0U;
};

// The journal of a cache: a header, a record for each block written to the
// pack, in order, then a sealed record once the source is all in the pack.
// Each record is
//
//   [u32 length][u8 kind][payload][u32 crc32 of kind and payload]
//
// where the length counts the kind and the payload. A record is trusted only
// if it is whole and its checksum is right, so a writer that dies part way
// through one leaves a journal whose good part is still read.
class Journal {
 public:
  // Changes whenever what is written changes: a journal of another format is
  // not read, and its cache is built again.
  static constexpr uint32_t FORMAT = 1U;

  // Reads on from io_read.goodBytes, to the first record that is not whole or
  // not right, or the sealed one. Fails only if the source cannot be read.
  static std::expected<void, base::Error> read(ports::ByteSource& i_source,
                                               JournalRead& io_read);

  // The format is only ever another one in tests.
  static std::vector<std::byte> header(std::string_view i_identity,
                                       uint32_t i_format = FORMAT);
  static std::vector<std::byte> record(const BlockRecord& i_record);
  static std::vector<std::byte> sealed(uint64_t i_sourceSize);
};

}  // namespace iv::logcat
