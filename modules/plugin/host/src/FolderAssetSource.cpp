#include "iv/plugin/host/FolderAssetSource.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <span>
#include <system_error>
#include <utility>

namespace iv::plugin {
namespace {

// A file that stays open while a job holds it. Its size is the size at the
// open: a file that becomes shorter gives fewer bytes.
class FileData final : public base::ByteSource {
 public:
  FileData(std::ifstream i_file, const uint64_t i_size)
      : m_file(std::move(i_file)), m_size(i_size) {}

  uint64_t size() const override { return m_size; }

  size_t read(const uint64_t i_offset,
              const std::span<std::byte> o_buffer) const override {
    const std::lock_guard lock(m_mutex);
    m_file.clear();
    m_file.seekg(static_cast<std::streamoff>(i_offset));
    if (!m_file) {
      return 0U;
    }
    m_file.read(reinterpret_cast<char*>(o_buffer.data()),
                static_cast<std::streamsize>(o_buffer.size()));
    return static_cast<size_t>(m_file.gcount());
  }

 private:
  mutable std::mutex m_mutex;
  mutable std::ifstream m_file;
  uint64_t m_size;
};

// Whether i_path is i_folder or under it. Both are real paths.
bool isInside(const std::filesystem::path& i_path,
              const std::filesystem::path& i_folder) {
  const std::filesystem::path relative = i_path.lexically_relative(i_folder);
  return !relative.empty() && *relative.begin() != ".." &&
         !relative.is_absolute();
}

}  // namespace

std::shared_ptr<AssetJob> FolderAssetSource::open(
    const std::filesystem::path& i_folder, const std::string& i_path) {
  std::error_code error;
  const std::filesystem::path folder =
      std::filesystem::canonical(i_folder, error);
  if (error) {
    return std::make_shared<DoneAsset>(ASSET_STATUS_NOT_FOUND);
  }
  const std::filesystem::path path =
      std::filesystem::canonical(folder / std::filesystem::path(i_path), error);
  if (error || !isInside(path, folder) ||
      !std::filesystem::is_regular_file(path, error)) {
    return std::make_shared<DoneAsset>(ASSET_STATUS_NOT_FOUND);
  }
  const uint64_t size = std::filesystem::file_size(path, error);
  std::ifstream file(path, std::ios::binary);
  if (error || !file) {
    return std::make_shared<DoneAsset>(ASSET_STATUS_FAILED);
  }
  return std::make_shared<DoneAsset>(
      std::make_shared<FileData>(std::move(file), size));
}

}  // namespace iv::plugin
