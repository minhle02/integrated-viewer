#pragma once

#include <cstdint>
#include <filesystem>

namespace iv::ports {

// A place files come from. The platform decides what is behind each: an app
// that has no such files has none of the volume.
enum VolumeId : uint8_t {
  VOLUME_ID_FILES = 0,  // the user's own: on disk, or picked in a browser
  VOLUME_ID_CAPTURES,   // the logs the app wrote from streams
  VOLUME_ID_HOST,       // those a remote host serves
  VOLUME_ID_TEMP,       // those the plugins' helpers made
  VOLUME_ID_MAX,
};

// One file, never a folder. Only the platform reads the path: all others pass
// it on.
struct FileRef {
  VolumeId volume = VOLUME_ID_FILES;
  // What the volume calls the file: no two of its files are called the same.
  std::filesystem::path path;

  auto operator<=>(const FileRef&) const = default;
};

}  // namespace iv::ports
