#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ports/KvBackend.h"

namespace iv::platform {

// The sections of one profile as files of one folder: <folder>/<section>.toml.
// A save writes a file of its own name, then renames it over the section, so a
// failed save leaves the old file. Not for the web. The UI thread calls it, and
// each call waits for the disk.
class DiskKvBackend final : public ports::KvBackend {
 public:
  // The folder is made at the first save.
  explicit DiskKvBackend(std::filesystem::path i_folder);

  std::vector<std::string> list() override;
  std::expected<std::optional<std::string>, base::Error> load(
      std::string_view i_section) override;
  std::expected<void, base::Error> save(
      const ports::KvSection& i_section) override;
  // Renames <section>.toml to <section>.bad, and replaces an older one.
  void setAside(std::string_view i_section) override;

 private:
  std::filesystem::path pathOf(std::string_view i_section,
                               std::string_view i_extension) const;

  std::filesystem::path m_folder;
};

}  // namespace iv::platform
