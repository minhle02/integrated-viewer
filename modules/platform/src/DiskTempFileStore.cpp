#include "iv/platform/DiskTempFileStore.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/TempFileName.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace iv::platform {
namespace {

// How many names are tried before giving up.
constexpr uint32_t NAME_TRIES = 100U;

base::Error ioError(const std::string& i_what, const std::error_code& i_why) {
  IV_LOG_ERROR("{}: {}", i_what, i_why.message());
  return {base::ERROR_CODE_IO, std::format("{}: {}", i_what, i_why.message())};
}

struct FileCloser {
  void operator()(std::FILE* const i_file) const { std::fclose(i_file); }
};
using FileHandle = std::unique_ptr<std::FILE, FileCloser>;

#if defined(_WIN32)
// The byte that a writer locks, far past the end of any file, so that the lock
// stops no reader.
constexpr DWORD WRITER_BYTE_HIGH = DWORD{1} << 30U;  // offset 2^62

// Locks the writer's byte of an open file. i_wait false: fails at once if
// another holds it.
bool lockWriterByte(const HANDLE i_handle, const bool i_wait) {
  OVERLAPPED where{};
  where.OffsetHigh = WRITER_BYTE_HIGH;
  const DWORD flags =
      LOCKFILE_EXCLUSIVE_LOCK | (i_wait ? 0U : LOCKFILE_FAIL_IMMEDIATELY);
  return ::LockFileEx(i_handle, flags, 0U, 1U, 0U, &where) != FALSE;
}
#endif

// An open file of the store, which is deleted again if left empty. It holds
// the writer's lock for as long as it is open: flock on macOS and Linux, a
// lock on one byte far past the end on Windows. Closing the file lets it go.
class DiskTempFile final : public ports::TempFile {
 public:
  DiskTempFile(std::filesystem::path i_path, FileHandle i_file)
      : m_path(std::move(i_path)), m_file(std::move(i_file)) {}
  DiskTempFile(const DiskTempFile&) = delete;
  DiskTempFile& operator=(const DiskTempFile&) = delete;
  ~DiskTempFile() override {
    m_file.reset();
    if (m_isEmpty) {
      std::error_code ignored;
      std::filesystem::remove(m_path, ignored);
    }
  }

  const std::filesystem::path& path() const override { return m_path; }

  std::expected<void, base::Error> append(
      const std::span<const std::byte> i_bytes) override {
    if (i_bytes.empty()) {
      return {};
    }
    // Whatever part gets written is kept.
    m_isEmpty = false;
    // Flushed, so that a reader opened next sees the bytes.
    if (std::fwrite(i_bytes.data(), 1U, i_bytes.size(), m_file.get()) !=
            i_bytes.size() ||
        std::fflush(m_file.get()) != 0) {
      return std::unexpected(
          ioError("cannot write " + base::PathText::utf8(m_path),
                  std::error_code(errno, std::generic_category())));
    }
    return {};
  }

 private:
  std::filesystem::path m_path;
  FileHandle m_file;
  bool m_isEmpty = true;
};

}  // namespace

DiskTempFileStore::DiskTempFileStore(std::filesystem::path i_folder,
                                     std::string i_prefix)
    : m_folder(std::move(i_folder)), m_prefix(std::move(i_prefix)) {}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
DiskTempFileStore::open(const ports::FileRef& i_file) {
  return m_files.open(i_file);
}

std::expected<std::unique_ptr<ports::TempFile>, base::Error>
DiskTempFileStore::create() {
  std::error_code status;
  std::filesystem::create_directories(m_folder, status);
  if (status) {
    return std::unexpected(ioError(
        "cannot make the folder " + base::PathText::utf8(m_folder), status));
  }
  int64_t time = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     std::chrono::system_clock::now().time_since_epoch())
                     .count();
  std::filesystem::path path;
  for (uint32_t attempt = 0U; attempt < NAME_TRIES; ++attempt, ++time) {
    path = m_folder / TempFileName::make(m_prefix, time);
#if defined(_WIN32)
    // CreateFileW with CREATE_NEW: the real primitive for exclusive creation
    // on Windows, used directly instead of fopen's own "x" modifier, which
    // crashes outright in this cross-compiled CRT for reasons not otherwise
    // chased down.
    const HANDLE handle =
        ::CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                      CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
      if (::GetLastError() == ERROR_FILE_EXISTS) {
        continue;
      }
      return std::unexpected(
          ioError("cannot make " + base::PathText::utf8(path),
                  std::error_code(static_cast<int>(::GetLastError()),
                                  std::system_category())));
    }
    if (!lockWriterByte(handle, true)) {
      IV_LOG_WARNING("cannot lock {}: error {}", base::PathText::utf8(path),
                     ::GetLastError());
    }
    const int descriptor =
        ::_open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_BINARY);
    FileHandle file(descriptor != -1 ? ::_fdopen(descriptor, "wb") : nullptr);
    if (!file) {
      ::CloseHandle(handle);  // _open_osfhandle did not take ownership of it
      return std::unexpected(
          ioError("cannot make " + base::PathText::utf8(path),
                  std::error_code(errno, std::generic_category())));
    }
#else
    // "x": fails if there is such a file, which is then left as it is. "e"
    // (glibc): closed in a program that this one starts, which would hold its
    // lock otherwise. macOS starts programs with POSIX_SPAWN_CLOEXEC_DEFAULT.
#ifdef __linux__
    FileHandle file(std::fopen(path.c_str(), "wbxe"));
#else
    FileHandle file(std::fopen(path.c_str(), "wbx"));
#endif
    if (!file) {
      if (errno == EEXIST) {
        continue;
      }
      return std::unexpected(
          ioError("cannot make " + base::PathText::utf8(path),
                  std::error_code(errno, std::generic_category())));
    }
    // A new file, which no one else can hold yet: this does not wait.
    if (::flock(::fileno(file.get()), LOCK_EX | LOCK_NB) != 0) {
      IV_LOG_WARNING("cannot lock {}: {}", base::PathText::utf8(path),
                     std::error_code(errno, std::generic_category()).message());
    }
#endif
    IV_LOG_DEBUG("created temp file {}", base::PathText::utf8(path));
    return std::make_unique<DiskTempFile>(std::move(path), std::move(file));
  }
  return std::unexpected(ioError("cannot make " + base::PathText::utf8(path),
                                 std::make_error_code(std::errc::file_exists)));
}

std::expected<std::vector<ports::StoredFile>, base::Error>
DiskTempFileStore::list() {
  std::error_code status;
  if (!std::filesystem::exists(m_folder, status)) {
    return std::vector<ports::StoredFile>{};
  }
  std::filesystem::directory_iterator entry(m_folder, status);
  if (status) {
    return std::unexpected(ioError(
        "cannot read the folder " + base::PathText::utf8(m_folder), status));
  }
  // A file's times have a clock of their own, so ages are compared.
  const auto now = std::filesystem::file_time_type::clock::now();
  const auto systemNow = std::chrono::system_clock::now();
  std::vector<ports::StoredFile> files;
  for (const std::filesystem::directory_iterator end; entry != end;
       entry.increment(status)) {
    if (status) {
      return std::unexpected(ioError(
          "cannot read the folder " + base::PathText::utf8(m_folder), status));
    }
    std::error_code failure;
    if (!TempFileName::isOwn(m_prefix,
                             base::PathText::utf8(entry->path().filename())) ||
        entry->is_symlink(failure) || !entry->is_regular_file(failure)) {
      continue;
    }
    // The file itself is asked, not the entry: on Windows the folder's entry
    // keeps an old size and time while a writer holds the file open.
    const uint64_t size = std::filesystem::file_size(entry->path(), failure);
    const auto written =
        std::filesystem::last_write_time(entry->path(), failure);
    if (failure) {
      continue;
    }
    files.push_back(
        {entry->path().filename(), size,
         systemNow +
             std::chrono::duration_cast<std::chrono::system_clock::duration>(
                 written - now)});
  }
  return files;
}

std::expected<ports::RemoveOutcome, base::Error> DiskTempFileStore::remove(
    const std::filesystem::path& i_path) {
  const std::string name = base::PathText::utf8(i_path.filename());
  // The folder spelled as the caller spells it: "./a" is "a".
  const auto plain = [](const std::filesystem::path& i_folder) {
    const std::filesystem::path folder = i_folder.lexically_normal();
    return folder.has_filename() ? folder : folder.parent_path();
  };
  if (plain(i_path.parent_path()) != plain(m_folder) ||
      !TempFileName::isOwn(m_prefix, name)) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_INVALID_ARGUMENT,
        "not a file of this store: " + base::PathText::utf8(i_path)});
  }
  const std::filesystem::path path = m_folder / i_path.filename();
  std::error_code status;
  const auto kind = std::filesystem::symlink_status(path, status);
  if (kind.type() == std::filesystem::file_type::not_found) {
    return ports::REMOVE_OUTCOME_GONE;
  }
  if (status || kind.type() != std::filesystem::file_type::regular) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                    "not a plain file: " + base::PathText::utf8(path)});
  }
  std::filesystem::remove(path, status);
  if (status) {
#if defined(_WIN32)
    if (status.value() == ERROR_SHARING_VIOLATION) {
      return ports::REMOVE_OUTCOME_IN_USE;
    }
#endif
    return std::unexpected(
        ioError("cannot delete " + base::PathText::utf8(path), status));
  }
  // The cache made of it as it arrived goes with it. A cache that cannot be
  // removed is left, as the cleanup leaves it.
  std::error_code ignored;
  std::filesystem::remove_all(DiskCacheStore::cachesOf(path), ignored);
  return ports::REMOVE_OUTCOME_REMOVED;
}

std::expected<bool, base::Error> DiskTempFileStore::isWritten(
    const ports::FileRef& i_file) {
  const std::filesystem::path& path = i_file.path;
  const std::string text = base::PathText::utf8(path);
#if defined(_WIN32)
  // Shared every way, so that the check itself stops no one.
  const HANDLE handle =
      ::CreateFileW(path.c_str(), GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return std::unexpected(
        ioError("cannot open " + text,
                std::error_code(static_cast<int>(::GetLastError()),
                                std::system_category())));
  }
  const bool free = lockWriterByte(handle, false);
  const DWORD why = ::GetLastError();
  ::CloseHandle(handle);  // lets the lock go, if it was had
  if (free) {
    return false;
  }
  if (why == ERROR_LOCK_VIOLATION || why == ERROR_IO_PENDING) {
    return true;
  }
  return std::unexpected(
      ioError("cannot check " + text,
              std::error_code(static_cast<int>(why), std::system_category())));
#else
  const int descriptor = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (descriptor < 0) {
    return std::unexpected(
        ioError("cannot open " + text,
                std::error_code(errno, std::generic_category())));
  }
  // Its own open file, so a writer in this process holds it against this too.
  const bool free = ::flock(descriptor, LOCK_EX | LOCK_NB) == 0;
  const int why = errno;
  ::close(descriptor);  // lets the lock go, if it was had
  if (free) {
    return false;
  }
  if (why == EWOULDBLOCK) {
    return true;
  }
  return std::unexpected(ioError(
      "cannot check " + text, std::error_code(why, std::generic_category())));
#endif
}

std::expected<void, base::Error> DiskTempFileStore::removeOlderThan(
    const std::chrono::system_clock::time_point i_limit) {
  std::error_code status;
  if (!std::filesystem::exists(m_folder, status)) {
    return {};
  }
  std::filesystem::directory_iterator entry(m_folder, status);
  if (status) {
    return std::unexpected(ioError(
        "cannot read the folder " + base::PathText::utf8(m_folder), status));
  }
  // A file's times have a clock of their own, so ages are compared.
  const auto limitAge = std::chrono::system_clock::now() - i_limit;
  const auto now = std::filesystem::file_time_type::clock::now();
  std::expected<void, base::Error> result;
  for (const std::filesystem::directory_iterator end; entry != end;
       entry.increment(status)) {
    if (status) {
      return std::unexpected(ioError(
          "cannot read the folder " + base::PathText::utf8(m_folder), status));
    }
    std::error_code failure;
    if (!TempFileName::isOwn(m_prefix,
                             base::PathText::utf8(entry->path().filename())) ||
        entry->is_symlink(failure) || !entry->is_regular_file(failure)) {
      continue;
    }
    // The file itself is asked, as in list().
    const auto written =
        std::filesystem::last_write_time(entry->path(), failure);
    if (failure || now - written <= limitAge) {
      continue;
    }
    std::filesystem::remove(entry->path(), failure);
    if (!failure) {
      // The cache made of it as it arrived goes with it.
      std::error_code ignored;
      std::filesystem::remove_all(DiskCacheStore::cachesOf(entry->path()),
                                  ignored);
    }
    if (failure) {
      // The others are still tried.
      result = std::unexpected(ioError(
          "cannot delete " + base::PathText::utf8(entry->path()), failure));
    }
  }
  return result;
}

}  // namespace iv::platform
