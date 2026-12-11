#pragma once

#include <chrono>
#include <condition_variable>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>

#include "iv/base/Error.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/ByteSource.h"

namespace iv::host {

// The files a host serves, by name. The host adds each with its identity
// before it has the file, and says when the file is complete on disk. The
// engine knows a file's identity at once, so that a sealed cache is read
// without the file. Opening a file waits until it is complete. Any thread may
// call it.
//
// A name is a relative path, and names one file for all the engines of the
// host: caches are kept by name. A host that serves several tickets puts the
// ticket in the name, such as "T123/first.log".
// A file as the host serves it.
struct ServedFile {
  std::filesystem::path diskPath;  // where it is, or will be, whole
  std::string identity;            // unique to this version of it
};

// An engine reaches it as the files of the HOST volume, through HostEngine.
class VirtualFileSystem final {
 public:
  // Called with the name of a file an engine opens while the file is not
  // complete, on that engine's thread, before it waits. Two engines may both
  // ask for one file. It must not throw.
  using OnOpen = std::function<void(const std::filesystem::path& i_name)>;

  // Without a timeout, open waits until the file is complete, failed or
  // removed, however long that takes: a slow download is normal.
  explicit VirtualFileSystem(
      std::optional<std::chrono::milliseconds> i_timeout = std::nullopt);
  VirtualFileSystem(const VirtualFileSystem&) = delete;
  VirtualFileSystem& operator=(const VirtualFileSystem&) = delete;
  ~VirtualFileSystem();

  // Serves a file, not complete yet. Adding a name again starts it over.
  void add(const std::filesystem::path& i_name, ServedFile i_file);

  // The file is whole at its path on disk, and will not change. False if the
  // name is not served.
  bool complete(const std::filesystem::path& i_name);

  // The file cannot be had. An open of it, waiting or later, gives this error.
  bool fail(const std::filesystem::path& i_name, base::Error i_why);

  // No longer served. An open of it that waits gives an error.
  bool remove(const std::filesystem::path& i_name);

  void onOpen(OnOpen i_onOpen);

  // Waits until the file is complete, then opens it on disk.
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_name);

  // The same, but also gives up once i_stop is asked to stop: for an engine
  // that is going away.
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_name, const std::stop_token& i_stop);

  // The identity the host gave. Never waits.
  std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_name);

 private:
  enum FileState : uint8_t {
    FILE_STATE_COMING = 0,
    FILE_STATE_COMPLETE,
    FILE_STATE_FAILED,
    FILE_STATE_REMOVED,
  };

  struct File {
    ServedFile served;
    FileState state = FILE_STATE_COMING;
    base::Error why;  // if it failed
  };

  // The file of the name, which stays the same object until the name is
  // added again or removed. The caller holds m_mutex.
  std::shared_ptr<File> find(const std::filesystem::path& i_name) const;

  // Sets the state of the file of the name and wakes those who wait.
  bool settle(const std::filesystem::path& i_name, FileState i_state,
              base::Error i_why);

  std::optional<std::chrono::milliseconds> m_timeout;
  mutable std::mutex m_mutex;
  std::condition_variable_any m_changed;
  std::map<std::filesystem::path, std::shared_ptr<File>> m_files;
  std::shared_ptr<const OnOpen> m_onOpen;
  platform::StdFileSystem m_disk;
};

}  // namespace iv::host
