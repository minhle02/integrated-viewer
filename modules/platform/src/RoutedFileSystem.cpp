#include "iv/platform/RoutedFileSystem.h"

#include "iv/base/PathText.h"

namespace iv::platform {
namespace {

base::Error noVolume(const ports::FileRef& i_file) {
  return {base::ERROR_CODE_NOT_FOUND,
          "this app has no such files: " + base::PathText::utf8(i_file.path)};
}

}  // namespace

void RoutedFileSystem::route(const ports::VolumeId i_volume,
                             ports::FileSystem& i_target) {
  m_targets.at(i_volume) = &i_target;
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
RoutedFileSystem::open(const ports::FileRef& i_file) {
  ports::FileSystem* const target = m_targets.at(i_file.volume);
  if (target == nullptr) {
    return std::unexpected(noVolume(i_file));
  }
  return target->open(i_file);
}

std::expected<std::string, base::Error> RoutedFileSystem::identity(
    const ports::FileRef& i_file) {
  ports::FileSystem* const target = m_targets.at(i_file.volume);
  if (target == nullptr) {
    return std::unexpected(noVolume(i_file));
  }
  return target->identity(i_file);
}

}  // namespace iv::platform
