#include "iv/adb/SyncPush.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <string>

namespace iv::adb {
namespace {

constexpr size_t HEADER_SIZE = 8U;  // 4 letters, and a number of 32 bits

void addHeader(std::vector<std::byte>& o_out, const std::string_view i_id,
               const uint32_t i_value) {
  for (const char letter : i_id) {
    o_out.push_back(static_cast<std::byte>(letter));
  }
  // Little-endian, as the service has it.
  for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
    o_out.push_back(static_cast<std::byte>((i_value >> shift) & 0xFFU));
  }
}

uint32_t number(const std::span<const std::byte> i_bytes) {
  uint32_t value = 0U;
  for (size_t index = 0U; index < 4U; ++index) {
    value |= static_cast<uint32_t>(i_bytes[index]) << (8U * index);
  }
  return value;
}

}  // namespace

std::vector<std::byte> SyncPush::encode(
    const std::string_view i_remotePath, const uint32_t i_mode,
    const std::span<const std::byte> i_bytes, const uint32_t i_modified) {
  std::vector<std::byte> out;
  out.reserve(i_bytes.size() + i_remotePath.size() + 16U + HEADER_SIZE * 3U +
              (i_bytes.size() / MAX_DATA + 1U) * HEADER_SIZE);
  addSend(out, i_remotePath, i_mode);
  for (size_t offset = 0U; offset < i_bytes.size(); offset += MAX_DATA) {
    addData(out, i_bytes.subspan(offset,
                                 std::min(MAX_DATA, i_bytes.size() - offset)));
  }
  addDone(out, i_modified);
  return out;
}

void SyncPush::addSend(std::vector<std::byte>& o_out,
                       const std::string_view i_remotePath,
                       const uint32_t i_mode) {
  // The mode is in decimal, as the device's own tool writes it.
  const std::string target = std::format("{},{}", i_remotePath, i_mode);
  addHeader(o_out, "SEND", static_cast<uint32_t>(target.size()));
  for (const char letter : target) {
    o_out.push_back(static_cast<std::byte>(letter));
  }
}

void SyncPush::addData(std::vector<std::byte>& o_out,
                       const std::span<const std::byte> i_piece) {
  addHeader(o_out, "DATA", static_cast<uint32_t>(i_piece.size()));
  o_out.insert(o_out.end(), i_piece.begin(), i_piece.end());
}

void SyncPush::addDone(std::vector<std::byte>& o_out,
                       const uint32_t i_modified) {
  addHeader(o_out, "DONE", i_modified);
}

std::optional<std::expected<void, base::Error>> SyncPush::reply(
    const std::span<const std::byte> i_bytes) {
  if (i_bytes.size() < HEADER_SIZE) {
    return std::nullopt;
  }
  const std::string_view id(reinterpret_cast<const char*>(i_bytes.data()), 4U);
  if (id == "OKAY") {
    return std::expected<void, base::Error>();
  }
  if (id != "FAIL") {
    return std::unexpected(
        base::Error{base::ERROR_CODE_IO,
                    "the device's answer to the copy is not understood"});
  }
  const size_t size = number(i_bytes.subspan(4U));
  if (i_bytes.size() < HEADER_SIZE + size) {
    return std::nullopt;
  }
  const std::string reason(
      reinterpret_cast<const char*>(i_bytes.data() + HEADER_SIZE), size);
  return std::unexpected(base::Error{base::ERROR_CODE_IO,
                                     "the device refused the file: " + reason});
}

}  // namespace iv::adb
