#include "iv/platform/DiskFolders.h"

#include <format>
#include <string>
#include <system_error>
#include <utility>

#include "iv/base/PathText.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace iv::platform {
namespace {

// The file a cache is locked by while it is written.
const std::filesystem::path& lockName() {
  static const std::filesystem::path NAME = "writer.lock";
  return NAME;
}

base::Error errorOf(const std::filesystem::path& i_path,
                    const std::error_code& i_why) {
  const bool missing = i_why == std::errc::no_such_file_or_directory;
  return {missing ? base::ERROR_CODE_NOT_FOUND : base::ERROR_CODE_IO,
          std::format("{}: {}", base::PathText::utf8(i_path), i_why.message())};
}

#if defined(_WIN32)
// The cache's lock is a handle opened without sharing: if this one cannot be,
// another holds it.
bool locked(const std::filesystem::path& i_lock) {
  const HANDLE handle = ::CreateFileW(i_lock.c_str(), GENERIC_READ, 0U, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                      nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return ::GetLastError() == ERROR_SHARING_VIOLATION;
  }
  ::CloseHandle(handle);
  return false;
}
#else
// The cache's lock is flock: taken and let go at once, if it is free.
bool locked(const std::filesystem::path& i_lock) {
  const int descriptor = ::open(i_lock.c_str(), O_RDONLY | O_CLOEXEC);
  if (descriptor < 0) {
    return false;
  }
  const bool held = ::flock(descriptor, LOCK_EX | LOCK_NB) != 0;
  ::close(descriptor);
  return held;
}
#endif

}  // namespace

std::expected<std::vector<DiskEntry>, base::Error> DiskFolders::list(
    const std::filesystem::path& i_folder) {
  std::error_code why;
  std::filesystem::directory_iterator it(
      i_folder, std::filesystem::directory_options::skip_permission_denied,
      why);
  if (why) {
    return std::unexpected(errorOf(i_folder, why));
  }
  std::vector<DiskEntry> entries;
  for (const std::filesystem::directory_iterator end; it != end;
       it.increment(why)) {
    if (why) {
      return std::unexpected(errorOf(i_folder, why));
    }
    std::error_code ignored;
    DiskEntry entry;
    entry.name = it->path().filename();
    entry.folder = it->is_directory(ignored);
    if (!entry.folder) {
      entry.size = it->is_regular_file(ignored) ? it->file_size(ignored) : 0U;
      if (ignored) {
        entry.size = 0U;
      }
    }
    entries.push_back(std::move(entry));
  }
  return entries;
}

std::expected<void, base::Error> DiskFolders::removeCaches(
    const std::filesystem::path& i_folder) {
  std::error_code why;
  for (std::filesystem::recursive_directory_iterator it(i_folder, why), end;
       !why && it != end; it.increment(why)) {
    if (it->path().filename() == lockName() && locked(it->path())) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "A window is using these caches."});
    }
  }
  if (why) {
    return std::unexpected(errorOf(i_folder, why));
  }
  std::filesystem::remove_all(i_folder, why);
  if (why) {
    return std::unexpected(errorOf(i_folder, why));
  }
  return {};
}

}  // namespace iv::platform
