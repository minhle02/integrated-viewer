#include "FetchAssetSource.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>

#include "iv/platform/BrowserAsset.h"

namespace iv::scrcpy {
namespace {

// Bytes that malloc gave, which it frees.
class FetchedBytes final : public base::ByteSource {
 public:
  FetchedBytes(std::byte* const i_bytes, const size_t i_size)
      : m_bytes(i_bytes), m_size(i_size) {}
  FetchedBytes(const FetchedBytes&) = delete;
  FetchedBytes& operator=(const FetchedBytes&) = delete;
  ~FetchedBytes() override { std::free(m_bytes); }

  uint64_t size() const override { return m_size; }
  size_t read(const uint64_t i_offset,
              const std::span<std::byte> o_buffer) const override {
    if (i_offset >= m_size) {
      return 0U;
    }
    const size_t count =
        std::min(o_buffer.size(), m_size - static_cast<size_t>(i_offset));
    std::memcpy(o_buffer.data(), m_bytes + i_offset, count);
    return count;
  }

 private:
  std::byte* m_bytes;
  size_t m_size;
};

// A fetch of the page. Each look at its status asks the page, until it ends.
class FetchJob final : public plugin::AssetJob {
 public:
  explicit FetchJob(const uint32_t i_id) : m_id(i_id) {}
  FetchJob(const FetchJob&) = delete;
  FetchJob& operator=(const FetchJob&) = delete;
  ~FetchJob() override {
    if (m_status == plugin::ASSET_STATUS_LOADING) {
      platform::BrowserAsset::drop(m_id);
    }
  }

  plugin::AssetStatus status() const override {
    if (m_status == plugin::ASSET_STATUS_LOADING) {
      const platform::BrowserAsset::Poll poll =
          platform::BrowserAsset::poll(m_id);
      switch (poll.state) {
        case platform::FETCH_STATE_LOADING:
          break;
        case platform::FETCH_STATE_READY:
          m_data = std::make_shared<FetchedBytes>(poll.bytes, poll.size);
          m_status = plugin::ASSET_STATUS_READY;
          break;
        case platform::FETCH_STATE_NOT_FOUND:
          m_status = plugin::ASSET_STATUS_NOT_FOUND;
          break;
        case platform::FETCH_STATE_FAILED:
        case platform::FETCH_STATE_MAX:
          m_status = plugin::ASSET_STATUS_FAILED;
          break;
      }
    }
    return m_status;
  }
  std::shared_ptr<const base::ByteSource> data() const override {
    return m_data;
  }

 private:
  uint32_t m_id;
  // A look at the status takes what came: the job is the same, as Lua sees it.
  mutable plugin::AssetStatus m_status = plugin::ASSET_STATUS_LOADING;
  mutable std::shared_ptr<const base::ByteSource> m_data;
};

}  // namespace

std::shared_ptr<plugin::AssetJob> FetchAssetSource::open(
    const std::filesystem::path& i_folder, const std::string& i_path) {
  const uint32_t id =
      platform::BrowserAsset::start(i_folder.generic_string(), i_path);
  if (id == 0U) {
    return m_folders.open(i_folder, i_path);
  }
  return std::make_shared<FetchJob>(id);
}

}  // namespace iv::scrcpy
