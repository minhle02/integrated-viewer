// The decoder in XzDecoder.js: XZ Embedded, built as a small WebAssembly module
// of its own, with no threads and no Emscripten runtime. The pages fetch .xz
// files in place of their apps' .wasm and .data, and browsers cannot unpack xz.
//
// The page has the whole file before it unpacks it. So the decoder runs in its
// single-call mode: it writes straight into a buffer of the unpacked size, and
// needs no dictionary of its own. The dictionary of xz's strongest level is 64
// MiB.

#include <cstddef>
#include <cstdint>

#include "xz.h"

namespace {

// The xz format: https://tukaani.org/xz/xz-file-format.txt
// The end of a stream: CRC32, Backward Size, Stream Flags, then "YZ".
constexpr size_t FOOTER_SIZE = 12U;
constexpr size_t BACKWARD_SIZE_OFFSET = 4U;
constexpr uint8_t FOOTER_MAGIC_0 = 'Y';
constexpr uint8_t FOOTER_MAGIC_1 = 'Z';
// The first byte of the index, which tells it from a block.
constexpr uint8_t INDEX_INDICATOR = 0x00U;
// A number in the index takes at most 9 bytes, 7 bits in each.
constexpr size_t NUMBER_MAX_BYTES = 9U;
constexpr uint8_t NUMBER_MORE = 0x80U;
constexpr uint8_t NUMBER_BITS = 0x7FU;
constexpr uint32_t NUMBER_SHIFT = 7U;
// What one file may unpack to: more than this module's memory can hold with
// the packed file, which is in it too.
constexpr uint64_t MAX_UNPACKED_SIZE = 1ULL << 30U;

// Reads a number of the index at *o_position, and moves past it. False if the
// number does not end before i_end.
bool readNumber(const uint8_t* const i_data, const size_t i_end,
                size_t* const o_position, uint64_t* const o_value) {
  uint64_t value = 0U;
  for (size_t count = 0U; count < NUMBER_MAX_BYTES && *o_position < i_end;
       ++count) {
    const uint8_t byte = i_data[(*o_position)++];
    value |= static_cast<uint64_t>(byte & NUMBER_BITS)
             << (count * NUMBER_SHIFT);
    if ((byte & NUMBER_MORE) == 0U) {
      *o_value = value;
      return true;
    }
  }
  return false;
}

}  // namespace

extern "C" {

// The size that the .xz file of i_size bytes at i_data unpacks to, as the index
// at its end says. -1 if it has no index that this reads: a file of more than
// one stream has none. Unpacking checks the index against the blocks.
int32_t ivXzUnpackedSize(const uint8_t* const i_data, const size_t i_size) {
  if (i_size < FOOTER_SIZE) {
    return -1;
  }
  const uint8_t* const footer = i_data + (i_size - FOOTER_SIZE);
  if (footer[FOOTER_SIZE - 2U] != FOOTER_MAGIC_0 ||
      footer[FOOTER_SIZE - 1U] != FOOTER_MAGIC_1) {
    return -1;
  }
  // Stored as the size in 4-byte units, less one.
  const uint32_t stored =
      static_cast<uint32_t>(footer[BACKWARD_SIZE_OFFSET]) |
      (static_cast<uint32_t>(footer[BACKWARD_SIZE_OFFSET + 1U]) << 8U) |
      (static_cast<uint32_t>(footer[BACKWARD_SIZE_OFFSET + 2U]) << 16U) |
      (static_cast<uint32_t>(footer[BACKWARD_SIZE_OFFSET + 3U]) << 24U);
  const uint64_t indexSize = (static_cast<uint64_t>(stored) + 1U) * 4U;
  if (indexSize > i_size - FOOTER_SIZE) {
    return -1;
  }
  const size_t end = i_size - FOOTER_SIZE;
  size_t position = end - static_cast<size_t>(indexSize);
  if (i_data[position++] != INDEX_INDICATOR) {
    return -1;
  }
  uint64_t records = 0U;
  if (!readNumber(i_data, end, &position, &records)) {
    return -1;
  }
  uint64_t total = 0U;
  for (uint64_t record = 0U; record < records; ++record) {
    uint64_t unpadded = 0U;
    uint64_t unpacked = 0U;
    if (!readNumber(i_data, end, &position, &unpadded) ||
        !readNumber(i_data, end, &position, &unpacked) ||
        unpacked > MAX_UNPACKED_SIZE - total) {
      return -1;
    }
    total += unpacked;
  }
  return static_cast<int32_t>(total);
}

// Unpacks the .xz file of i_size bytes at i_data into the i_outSize bytes at
// o_out, which must be the size that ivXzUnpackedSize gave. Returns XZ
// Embedded's xz_ret: XZ_STREAM_END once the whole file is unpacked and checked.
int32_t ivXzUnpack(const uint8_t* const i_data, const size_t i_size,
                   uint8_t* const o_out, const size_t i_outSize) {
  xz_crc32_init();
  xz_crc64_init();
  struct xz_dec* const decoder = xz_dec_init(XZ_SINGLE, 0U);
  if (decoder == nullptr) {
    return XZ_MEM_ERROR;
  }
  struct xz_buf buffer = {i_data, 0U, i_size, o_out, 0U, i_outSize};
  enum xz_ret result = xz_dec_run(decoder, &buffer);
  xz_dec_end(decoder);
  if (result == XZ_STREAM_END &&
      (buffer.in_pos != i_size || buffer.out_pos != i_outSize)) {
    result = XZ_DATA_ERROR;
  }
  return static_cast<int32_t>(result);
}

}  // extern "C"
