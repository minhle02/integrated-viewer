#include "iv/platform/ConcatToTemp.h"

#include <cstddef>
#include <memory>
#include <span>
#include <utility>

namespace iv::platform {
namespace {

constexpr size_t PIECE = size_t{1} << 20;

}  // namespace

std::expected<ConcatToTemp::Result, base::Error> ConcatToTemp::run(
    ports::FileSystem& o_files,
    const std::vector<std::filesystem::path>& i_sources,
    ports::TempFileStore& o_target) {
  if (i_sources.empty()) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "there is nothing to save"});
  }
  auto made = o_target.create();
  if (!made) {
    return std::unexpected(std::move(made.error()));
  }
  std::unique_ptr<ports::TempFile> file = std::move(*made);
  const std::filesystem::path path = file->path();
  const auto fail = [&](base::Error i_error) {
    file.reset();
    // Nothing was kept of it, if nothing was written; else it is removed.
    static_cast<void>(o_target.remove(path));
    return std::unexpected(std::move(i_error));
  };

  std::vector<std::byte> piece(PIECE);
  uint64_t total = 0U;
  for (const std::filesystem::path& source : i_sources) {
    auto opened = o_files.open(source);
    if (!opened) {
      return fail(std::move(opened.error()));
    }
    const uint64_t size = (*opened)->size();
    for (uint64_t offset = 0U; offset < size;) {
      const auto count = (*opened)->read(offset, piece);
      if (!count) {
        return fail(std::move(count.error()));
      }
      if (*count == 0U) {
        break;  // shorter than it said
      }
      if (auto appended =
              file->append(std::span<const std::byte>(piece).first(*count));
          !appended) {
        return fail(std::move(appended.error()));
      }
      offset += *count;
      total += *count;
    }
  }
  file.reset();  // closed, so that others can read it
  return Result{path, total};
}

}  // namespace iv::platform
