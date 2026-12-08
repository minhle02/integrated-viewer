#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "iv/ports/FileSystem.h"

namespace iv::platform {

// A FileSystem that sends each path to the one that knows it: the paths inside
// a folder go to the file system given for that folder, and all others to the
// fallback. A path is inside a folder if the folder's names are its first.
class RoutedFileSystem final : public ports::FileSystem {
 public:
  // i_fallback must outlive this object.
  explicit RoutedFileSystem(ports::FileSystem& i_fallback);

  // Sends the paths inside i_folder to i_target, which must outlive this
  // object. The first folder given that fits a path decides. Call it before
  // the file system is used: it is not safe to call while others open files.
  void route(std::filesystem::path i_folder, ports::FileSystem& i_target);

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override;
  std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_path) override;

 private:
  struct Route {
    std::filesystem::path folder;
    ports::FileSystem* target = nullptr;
  };

  ports::FileSystem& targetOf(const std::filesystem::path& i_path) const;

  ports::FileSystem& m_fallback;
  std::vector<Route> m_routes;
};

}  // namespace iv::platform
