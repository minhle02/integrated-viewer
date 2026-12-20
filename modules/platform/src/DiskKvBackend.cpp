#include "iv/platform/DiskKvBackend.h"

#include <chrono>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"

namespace iv::platform {
namespace {

constexpr std::string_view SECTION_EXTENSION = ".toml";
constexpr std::string_view BAD_EXTENSION = ".bad";
constexpr std::string_view TEMP_EXTENSION = ".tmp";
// A section has at most 64 KB. A file far larger is not one of ours.
constexpr uintmax_t MOST_BYTES = uintmax_t{1} << 20U;

// A name that can be a file of the folder, and nothing else.
bool isFileName(const std::string_view i_section) {
  return !i_section.empty() && i_section.front() != '.' &&
         i_section.find_first_of("/\\:") == std::string_view::npos;
}

base::Error ioError(const std::string_view i_what,
                    const std::filesystem::path& i_path,
                    const std::error_code& i_code) {
  return base::Error{base::ERROR_CODE_IO,
                     std::format("cannot {} {}: {}", i_what, i_path.string(),
                                 i_code.message())};
}

}  // namespace

DiskKvBackend::DiskKvBackend(std::filesystem::path i_folder)
    : m_folder(std::move(i_folder)) {}

std::filesystem::path DiskKvBackend::pathOf(
    const std::string_view i_section,
    const std::string_view i_extension) const {
  return m_folder / (std::string(i_section) + std::string(i_extension));
}

std::vector<std::string> DiskKvBackend::list() {
  std::vector<std::string> names;
  std::error_code code;
  std::filesystem::directory_iterator entries(m_folder, code);
  for (; !code && entries != std::filesystem::directory_iterator();
       entries.increment(code)) {
    const std::filesystem::path& path = entries->path();
    if (path.extension().string() != SECTION_EXTENSION ||
        !entries->is_regular_file(code)) {
      continue;
    }
    names.push_back(path.stem().string());
  }
  return names;
}

std::expected<std::optional<std::string>, base::Error> DiskKvBackend::load(
    const std::string_view i_section) {
  if (!isFileName(i_section)) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                    std::format("bad name of a section: {}", i_section)});
  }
  const std::filesystem::path path = pathOf(i_section, SECTION_EXTENSION);
  std::error_code code;
  const uintmax_t size = std::filesystem::file_size(path, code);
  if (code == std::errc::no_such_file_or_directory) {
    return std::nullopt;
  }
  if (code) {
    return std::unexpected(ioError("read", path, code));
  }
  if (size > MOST_BYTES) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_IO,
                    std::format("{} is larger than a section", path.string())});
  }
  std::ifstream file(path, std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(file)),
                   std::istreambuf_iterator<char>());
  if (file.bad()) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO, std::format("cannot read {}", path.string())});
  }
  return text;
}

std::expected<void, base::Error> DiskKvBackend::save(
    const ports::KvSection& i_section) {
  if (!isFileName(i_section.name)) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                    std::format("bad name of a section: {}", i_section.name)});
  }
  std::error_code code;
  std::filesystem::create_directories(m_folder, code);
  if (code) {
    return std::unexpected(ioError("make the folder", m_folder, code));
  }
  // A name of its own, so that two programs that share the folder do not write
  // the same file.
  const std::filesystem::path temp = pathOf(
      i_section.name,
      std::format("{}.{}{}", SECTION_EXTENSION,
                  std::chrono::steady_clock::now().time_since_epoch().count(),
                  TEMP_EXTENSION));
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file.write(i_section.text.data(),
               static_cast<std::streamsize>(i_section.text.size()));
    file.close();
    if (!file) {
      std::filesystem::remove(temp, code);
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, std::format("cannot write {}", temp.string())});
    }
  }
  const std::filesystem::path path = pathOf(i_section.name, SECTION_EXTENSION);
  std::filesystem::rename(temp, path, code);
  if (code) {
    const std::error_code renameCode = code;
    std::filesystem::remove(temp, code);
    return std::unexpected(ioError("replace", path, renameCode));
  }
  return {};
}

void DiskKvBackend::setAside(const std::string_view i_section) {
  if (!isFileName(i_section)) {
    return;
  }
  std::error_code code;
  std::filesystem::rename(pathOf(i_section, SECTION_EXTENSION),
                          pathOf(i_section, BAD_EXTENSION), code);
  if (code && code != std::errc::no_such_file_or_directory) {
    IV_LOG_WARNING("cannot set aside the settings {}: {}", i_section,
                   code.message());
  }
}

}  // namespace iv::platform
