#include "JoinCopy.h"

#include <algorithm>
#include <ranges>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/logcat/capture/JoinFinder.h"

namespace iv::logcat {
namespace {

// How much of the other capture is read at once.
constexpr uint64_t COPY_PIECE = uint64_t{1} << 20U;

// A part of a file.
struct Piece {
  uint64_t offset = 0U;
  uint64_t length = 0U;
};

// The bytes of i_piece, or fewer at the end of the file.
std::expected<std::vector<std::byte>, base::Error> readAt(
    ports::ByteSource& o_source, const Piece i_piece) {
  std::vector<std::byte> bytes(static_cast<size_t>(i_piece.length));
  size_t filled = 0U;
  while (filled < bytes.size()) {
    const auto count = o_source.read(i_piece.offset + filled,
                                     std::span(bytes).subspan(filled));
    if (!count) {
      return std::unexpected(count.error());
    }
    if (*count == 0U) {
      break;
    }
    filled += *count;
  }
  bytes.resize(filled);
  return bytes;
}

}  // namespace

std::optional<uint64_t> JoinCopy::lookFor(
    ports::TempFileStore& o_store, const ports::FileRef& i_from,
    const std::span<const std::byte> i_line, uint64_t& o_seen) {
  if (i_line.size() >= COPY_PIECE) {
    return std::nullopt;  // no log has such lines
  }
  auto source = o_store.open(i_from);
  if (!source) {
    IV_LOG_DEBUG("cannot read {}: {}", base::PathText::utf8(i_from.path),
                 source.error().message);
    return std::nullopt;
  }
  const uint64_t size = (*source)->size();
  if (size < o_seen + 1U && o_seen > 0U) {
    return std::nullopt;  // nothing new
  }
  const uint64_t length = i_line.size();
  // One byte more before a piece, to see whether a line starts at its start.
  const auto lookIn = [&](const uint64_t i_start,
                          const uint64_t i_to) -> std::optional<uint64_t> {
    const uint64_t begin = i_start > 0U ? i_start - 1U : 0U;
    const auto piece = readAt(**source, {begin, i_to - begin});
    if (!piece) {
      return std::nullopt;
    }
    return JoinFinder::lastAt(i_line, *piece, begin);
  };
  std::optional<uint64_t> at;
  if (o_seen == 0U) {
    // At first from the end, piece by piece: the line is most likely there.
    // Each piece reaches into the one after it, for a line across the two.
    uint64_t end = size;
    while (!at && end > 0U) {
      const uint64_t start = end > COPY_PIECE ? end - COPY_PIECE : 0U;
      at = lookIn(start, end);
      // A piece is longer than a line, so this goes back each time.
      end = start > 0U ? start + length : 0U;
    }
  } else {
    // After that, only what came since, and the end of what was seen.
    at = lookIn(o_seen > length ? o_seen - length : 0U, size);
  }
  o_seen = size;
  return at;
}

std::expected<bool, base::Error> JoinCopy::copy(ports::TempFileStore& o_store,
                                                const ports::FileRef& i_from,
                                                std::optional<uint64_t> i_end,
                                                ports::TempFile& o_file,
                                                uint64_t& o_written) {
  auto source = o_store.open(i_from);
  if (!source) {
    IV_LOG_WARNING("cannot read {} to join it: {}",
                   base::PathText::utf8(i_from.path), source.error().message);
    return false;
  }
  uint64_t end = i_end.value_or((*source)->size());
  if (!i_end) {
    // Its whole lines: a line still on its way is left to the other window.
    while (end > 0U) {
      const uint64_t start = end > COPY_PIECE ? end - COPY_PIECE : 0U;
      const auto piece = readAt(**source, {start, end - start});
      if (!piece) {
        return false;
      }
      const auto last =
          std::ranges::find(std::views::reverse(*piece), std::byte{'\n'});
      if (last != std::views::reverse(*piece).end()) {
        end = start + static_cast<uint64_t>(piece->rend() - last);
        break;
      }
      end = start;
    }
  }
  // Whole even after a stop: the copy is the log the user asked for.
  for (uint64_t offset = 0U; offset < end;) {
    const auto piece =
        readAt(**source, {offset, std::min(COPY_PIECE, end - offset)});
    if (!piece || piece->empty()) {
      return false;
    }
    if (auto appended = o_file.append(*piece); !appended) {
      return std::unexpected(std::move(appended.error()));
    }
    o_written += piece->size();
    offset += piece->size();
  }
  return true;
}

}  // namespace iv::logcat
