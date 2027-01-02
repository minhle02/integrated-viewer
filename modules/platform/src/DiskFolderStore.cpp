#include "iv/platform/DiskFolderStore.h"

#include <cstdint>
#include <format>
#include <system_error>
#include <utility>

#include "iv/base/PathText.h"

namespace iv::platform {
namespace {

base::Error errorOf(const std::filesystem::path& i_path,
                    const std::error_code& i_why) {
  return {base::ERROR_CODE_IO,
          std::format("{}: {}", base::PathText::utf8(i_path), i_why.message())};
}

}  // namespace

DiskFolderStore::DiskFolderStore(std::filesystem::path i_root)
    : m_root(std::move(i_root)) {}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
DiskFolderStore::open(const ports::FileRef& i_file) {
  return m_files.open(i_file);
}

std::expected<std::string, base::Error> DiskFolderStore::identity(
    const ports::FileRef& i_file) {
  return m_files.identity(i_file);
}

std::expected<bool, base::Error> DiskFolderStore::makeFolder(
    const std::filesystem::path& i_folder) {
  const std::filesystem::path path = m_root / i_folder;
  std::error_code why;
  std::filesystem::create_directories(path.parent_path(), why);
  if (why) {
    return std::unexpected(errorOf(path.parent_path(), why));
  }
  const bool made = std::filesystem::create_directory(path, why);
  if (why) {
    return std::unexpected(errorOf(path, why));
  }
  return made;
}

std::expected<std::vector<std::filesystem::path>, base::Error>
DiskFolderStore::folders(const std::filesystem::path& i_folder) {
  return names(i_folder, std::filesystem::file_type::directory);
}

std::expected<std::vector<std::filesystem::path>, base::Error>
DiskFolderStore::files(const std::filesystem::path& i_folder) {
  return names(i_folder, std::filesystem::file_type::regular);
}

std::expected<std::vector<std::filesystem::path>, base::Error>
DiskFolderStore::names(const std::filesystem::path& i_folder,
                       const std::filesystem::file_type i_type) const {
  const std::filesystem::path path =
      i_folder.empty() ? m_root : m_root / i_folder;
  std::vector<std::filesystem::path> names;
  std::error_code why;
  std::filesystem::directory_iterator entry(path, why);
  for (const std::filesystem::directory_iterator end; !why && entry != end;
       entry.increment(why)) {
    std::error_code ignored;
    if (entry->status(ignored).type() == i_type) {
      names.push_back(entry->path().filename());
    }
  }
  if (why && why != std::errc::no_such_file_or_directory) {
    return std::unexpected(errorOf(path, why));
  }
  return names;
}

std::expected<ports::RemoveOutcome, base::Error> DiskFolderStore::removeFolder(
    const std::filesystem::path& i_folder) {
  const std::filesystem::path path = m_root / i_folder;
  std::error_code why;
  const uintmax_t removed = std::filesystem::remove_all(path, why);
  if (why == std::errc::permission_denied ||
      why == std::errc::device_or_resource_busy) {
    return ports::REMOVE_OUTCOME_IN_USE;
  }
  if (why) {
    return std::unexpected(errorOf(path, why));
  }
  return removed == 0U ? ports::REMOVE_OUTCOME_GONE
                       : ports::REMOVE_OUTCOME_REMOVED;
}

}  // namespace iv::platform
