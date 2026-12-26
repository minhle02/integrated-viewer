#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>

#include "iv/base/ByteSource.h"

namespace iv::plugin {

// The most assets that a plugin declares.
constexpr size_t MOST_ASSETS = 64U;
// The most Lua files that a plugin declares.
constexpr size_t MOST_FILES = 256U;

enum AssetStatus : uint8_t {
  ASSET_STATUS_LOADING = 0,  // on the web, while the page fetches it
  ASSET_STATUS_READY,
  ASSET_STATUS_NOT_FOUND,
  ASSET_STATUS_FAILED,
  ASSET_STATUS_MAX,
};

// The bytes of one declared file of a plugin, which come at once from a folder,
// or later from a fetch. Used on the UI thread; the data that it gives may be
// read on any thread.
class AssetJob {
 public:
  AssetJob() = default;
  AssetJob(const AssetJob&) = delete;
  AssetJob& operator=(const AssetJob&) = delete;
  virtual ~AssetJob() = default;

  virtual AssetStatus status() const = 0;
  // The bytes, once READY. None before, and after an error.
  virtual std::shared_ptr<const base::ByteSource> data() const = 0;
};

// Where the declared files of plugins come from. Used on the UI thread.
class AssetSource {
 public:
  AssetSource() = default;
  AssetSource(const AssetSource&) = delete;
  AssetSource& operator=(const AssetSource&) = delete;
  virtual ~AssetSource() = default;

  // i_path is a declared asset of the plugin in i_folder, as the manifest
  // checked it. Does not wait.
  virtual std::shared_ptr<AssetJob> open(const std::filesystem::path& i_folder,
                                         const std::string& i_path) = 0;
};

// An asset that is done at once: its bytes, or its error.
class DoneAsset final : public AssetJob {
 public:
  explicit DoneAsset(std::shared_ptr<const base::ByteSource> i_data)
      : m_status(ASSET_STATUS_READY), m_data(std::move(i_data)) {}
  explicit DoneAsset(const AssetStatus i_error) : m_status(i_error) {}

  AssetStatus status() const override { return m_status; }
  std::shared_ptr<const base::ByteSource> data() const override {
    return m_data;
  }

 private:
  AssetStatus m_status;
  std::shared_ptr<const base::ByteSource> m_data;
};

}  // namespace iv::plugin
