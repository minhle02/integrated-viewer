#include "Shake.h"

#include <span>
#include <utility>

#include "iv/base/ReadResult.h"

namespace iv::device {
namespace {

constexpr size_t READ_SIZE = 4096U;

}  // namespace

std::expected<std::vector<std::byte>, base::Error> Shake::run(
    adb::Stream& o_stream, adb::Handshake& o_handshake,
    const std::chrono::milliseconds i_timeout) {
  const auto deadline = std::chrono::steady_clock::now() + i_timeout;
  std::vector<std::byte> buffer(READ_SIZE);
  std::vector<std::byte> rest;
  while (!o_handshake.isDone()) {
    if (!o_handshake.request().empty()) {
      if (auto written = o_stream.write(o_handshake.request()); !written) {
        return std::unexpected(std::move(written.error()));
      }
      o_handshake.requestSent();
    }
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "the adb server did not answer"});
    }
    const auto result = o_stream.read(buffer, left);
    if (!result) {
      return std::unexpected(result.error());
    }
    if (result->state == base::READ_STATE_END) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "the adb server closed the connection"});
    }
    if (result->state == base::READ_STATE_TIMEOUT) {
      continue;  // the deadline is checked above
    }
    std::span<const std::byte> bytes =
        std::span<const std::byte>(buffer).first(result->size);
    while (!bytes.empty() && !o_handshake.isDone()) {
      const auto used = o_handshake.feed(bytes);
      if (!used) {
        return std::unexpected(used.error());
      }
      bytes = bytes.subspan(*used);
      if (!o_handshake.request().empty()) {
        if (auto written = o_stream.write(o_handshake.request()); !written) {
          return std::unexpected(std::move(written.error()));
        }
        o_handshake.requestSent();
      }
    }
    rest.assign(bytes.begin(), bytes.end());
  }
  return rest;
}

}  // namespace iv::device
