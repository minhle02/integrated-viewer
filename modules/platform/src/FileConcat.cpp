#include "iv/platform/FileConcat.h"

#include <format>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "iv/base/PathText.h"

namespace iv::platform {
namespace {

constexpr size_t PIECE = size_t{1U} << 20U;

base::Error error(const base::ErrorCode i_code, const std::string& i_what,
                  const std::filesystem::path& i_path) {
  return {i_code, std::format("{}: {}", i_what, base::PathText::utf8(i_path))};
}

// Whether the two paths are one file, which may not be there yet.
bool sameFile(const std::filesystem::path& i_left,
              const std::filesystem::path& i_right) {
  std::error_code why;
  if (std::filesystem::equivalent(i_left, i_right, why) && !why) {
    return true;
  }
  return i_left.lexically_normal() == i_right.lexically_normal();
}

}  // namespace

std::expected<uint64_t, base::Error> FileConcat::write(
    const std::vector<std::filesystem::path>& i_sources,
    const std::filesystem::path& i_destination) {
  if (i_sources.empty()) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "there is nothing to save"});
  }
  for (const std::filesystem::path& source : i_sources) {
    std::error_code why;
    if (!std::filesystem::is_regular_file(source, why)) {
      return std::unexpected(
          error(base::ERROR_CODE_NOT_FOUND, "cannot read", source));
    }
    if (sameFile(source, i_destination)) {
      return std::unexpected(error(base::ERROR_CODE_INVALID_ARGUMENT,
                                   "cannot save over a file being saved",
                                   i_destination));
    }
  }

  std::filesystem::path part = i_destination;
  part += ".part";
  const auto fail = [&part](base::Error i_error) {
    std::error_code ignored;
    std::filesystem::remove(part, ignored);
    return std::unexpected(std::move(i_error));
  };

  std::ofstream out(part, std::ios::binary | std::ios::trunc);
  if (!out) {
    return fail(error(base::ERROR_CODE_IO, "cannot write", part));
  }
  std::vector<char> piece(PIECE);
  uint64_t total = 0U;
  for (const std::filesystem::path& source : i_sources) {
    std::ifstream in(source, std::ios::binary);
    if (!in) {
      return fail(error(base::ERROR_CODE_IO, "cannot read", source));
    }
    while (in) {
      in.read(piece.data(), static_cast<std::streamsize>(piece.size()));
      const std::streamsize count = in.gcount();
      if (count <= 0) {
        break;
      }
      out.write(piece.data(), count);
      if (!out) {
        return fail(error(base::ERROR_CODE_IO, "cannot write", part));
      }
      total += static_cast<uint64_t>(count);
    }
    if (in.bad()) {
      return fail(error(base::ERROR_CODE_IO, "cannot read", source));
    }
  }
  out.close();
  if (!out) {
    return fail(error(base::ERROR_CODE_IO, "cannot write", part));
  }
  std::error_code why;
  std::filesystem::rename(part, i_destination, why);
  if (why) {
    return fail(base::Error{
        base::ERROR_CODE_IO,
        std::format("cannot replace {}: {}",
                    base::PathText::utf8(i_destination), why.message())});
  }
  return total;
}

}  // namespace iv::platform
