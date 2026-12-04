#include "iv/platform/DiskTempFileStore.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <string_view>
#include <system_error>
#include <utility>

namespace iv::platform {
namespace {

constexpr std::string_view SUFFIX = ".log";
// How many names are tried before giving up.
constexpr uint32_t NAME_TRIES = 100U;

base::Error ioError(const std::string& i_what, const std::error_code& i_why) {
  return {base::ERROR_CODE_IO, std::format("{}: {}", i_what, i_why.message())};
}

struct FileCloser {
  void operator()(std::FILE* const i_file) const { std::fclose(i_file); }
};
using FileHandle = std::unique_ptr<std::FILE, FileCloser>;

// An open file of the store, which is deleted again if left empty.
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
          ioError("cannot write " + m_path.string(),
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
DiskTempFileStore::open(const std::filesystem::path& i_path) {
  return m_files.open(i_path);
}

std::expected<std::unique_ptr<ports::TempFile>, base::Error>
DiskTempFileStore::create() {
  std::error_code status;
  std::filesystem::create_directories(m_folder, status);
  if (status) {
    return std::unexpected(
        ioError("cannot make the folder " + m_folder.string(), status));
  }
  int64_t time = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     std::chrono::system_clock::now().time_since_epoch())
                     .count();
  std::filesystem::path path;
  for (uint32_t attempt = 0U; attempt < NAME_TRIES; ++attempt, ++time) {
    path = m_folder / std::format("{}-{}{}", m_prefix, time, SUFFIX);
    // "x": fails if there is such a file, which is then left as it is.
    FileHandle file(std::fopen(path.string().c_str(), "wbx"));
    if (file) {
      return std::make_unique<DiskTempFile>(std::move(path), std::move(file));
    }
    if (errno != EEXIST) {
      break;
    }
  }
  return std::unexpected(
      ioError("cannot make " + path.string(),
              std::error_code(errno, std::generic_category())));
}

std::expected<void, base::Error> DiskTempFileStore::removeOlderThan(
    const std::chrono::system_clock::time_point i_limit) {
  std::error_code status;
  if (!std::filesystem::exists(m_folder, status)) {
    return {};
  }
  std::filesystem::directory_iterator entry(m_folder, status);
  if (status) {
    return std::unexpected(
        ioError("cannot read the folder " + m_folder.string(), status));
  }
  // A file's times have a clock of their own, so ages are compared.
  const auto limitAge = std::chrono::system_clock::now() - i_limit;
  const auto now = std::filesystem::file_time_type::clock::now();
  std::expected<void, base::Error> result;
  for (const std::filesystem::directory_iterator end; entry != end;
       entry.increment(status)) {
    if (status) {
      return std::unexpected(
          ioError("cannot read the folder " + m_folder.string(), status));
    }
    std::error_code failure;
    if (!isOwnName(entry->path().filename().string()) ||
        entry->is_symlink(failure) || !entry->is_regular_file(failure)) {
      continue;
    }
    const auto written = entry->last_write_time(failure);
    if (failure || now - written <= limitAge) {
      continue;
    }
    std::filesystem::remove(entry->path(), failure);
    if (failure) {
      // The others are still tried.
      result = std::unexpected(
          ioError("cannot delete " + entry->path().string(), failure));
    }
  }
  return result;
}

bool DiskTempFileStore::isOwnName(const std::string& i_name) const {
  const std::string_view name = i_name;
  const std::string start = m_prefix + "-";
  if (!name.starts_with(start) || !name.ends_with(SUFFIX) ||
      name.size() <= start.size() + SUFFIX.size()) {
    return false;
  }
  const std::string_view digits =
      name.substr(start.size(), name.size() - start.size() - SUFFIX.size());
  return std::ranges::all_of(digits, [](const char i_character) {
    return i_character >= '0' && i_character <= '9';
  });
}

}  // namespace iv::platform
