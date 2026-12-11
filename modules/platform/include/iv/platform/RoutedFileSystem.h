#pragma once

#include <array>
#include <expected>
#include <memory>
#include <string>

#include "iv/ports/FileSystem.h"

namespace iv::platform {

// A FileSystem that sends each file to the file system of its volume. It is
// how a platform says what is behind each volume.
class RoutedFileSystem final : public ports::FileSystem {
 public:
  // Sends the files of i_volume to i_target, which must outlive this object.
  // Call it before the file system is used: it is not safe to call while others
  // open files.
  void route(const ports::VolumeId i_volume, ports::FileSystem& i_target);

  // A file of a volume with no route is not found.
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override;
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override;

 private:
  std::array<ports::FileSystem*, ports::VOLUME_ID_MAX> m_targets{};
};

}  // namespace iv::platform
