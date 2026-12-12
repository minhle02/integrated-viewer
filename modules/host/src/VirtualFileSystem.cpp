#include "iv/host/VirtualFileSystem.h"

#include <utility>

namespace iv::host {
namespace {

base::Error notServed(const std::filesystem::path& i_name) {
  return {base::ERROR_CODE_NOT_FOUND,
          "not a file of the host: " + i_name.generic_string()};
}

}  // namespace

VirtualFileSystem::VirtualFileSystem(
    const std::optional<std::chrono::milliseconds> i_timeout)
    : m_timeout(i_timeout) {}

VirtualFileSystem::~VirtualFileSystem() = default;

std::shared_ptr<VirtualFileSystem::File> VirtualFileSystem::find(
    const std::filesystem::path& i_name) const {
  const auto found = m_files.find(i_name.lexically_normal());
  return found == m_files.end() ? nullptr : found->second;
}

void VirtualFileSystem::add(const std::filesystem::path& i_name,
                            ServedFile i_file) {
  auto file = std::make_shared<File>();
  file->served = std::move(i_file);
  std::shared_ptr<File> old;
  {
    const std::scoped_lock lock(m_mutex);
    std::shared_ptr<File>& slot = m_files[i_name.lexically_normal()];
    old = std::exchange(slot, std::move(file));
    if (old) {
      // An open that waits for what the name was before gives up.
      old->state = FILE_STATE_REMOVED;
    }
  }
  m_changed.notify_all();
}

bool VirtualFileSystem::settle(const std::filesystem::path& i_name,
                               const FileState i_state, base::Error i_why) {
  {
    const std::scoped_lock lock(m_mutex);
    const std::shared_ptr<File> file = find(i_name);
    if (!file) {
      return false;
    }
    file->state = i_state;
    file->why = std::move(i_why);
    if (i_state == FILE_STATE_REMOVED) {
      m_files.erase(i_name.lexically_normal());
    }
  }
  m_changed.notify_all();
  return true;
}

bool VirtualFileSystem::complete(const std::filesystem::path& i_name) {
  return settle(i_name, FILE_STATE_COMPLETE, {});
}

bool VirtualFileSystem::fail(const std::filesystem::path& i_name,
                             base::Error i_why) {
  return settle(i_name, FILE_STATE_FAILED, std::move(i_why));
}

bool VirtualFileSystem::remove(const std::filesystem::path& i_name) {
  return settle(i_name, FILE_STATE_REMOVED, {});
}

void VirtualFileSystem::onOpen(OnOpen i_onOpen) {
  auto onOpen = std::make_shared<const OnOpen>(std::move(i_onOpen));
  const std::scoped_lock lock(m_mutex);
  m_onOpen = std::move(onOpen);
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
VirtualFileSystem::open(const std::filesystem::path& i_name) {
  return open(i_name, std::stop_token());
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
VirtualFileSystem::open(const std::filesystem::path& i_name,
                        const std::stop_token& i_stop) {
  std::shared_ptr<File> file;
  std::shared_ptr<const OnOpen> onOpen;
  {
    const std::scoped_lock lock(m_mutex);
    file = find(i_name);
    // Only a file still on its way is told of: the engine opens one again to
    // read its rows.
    if (file && file->state == FILE_STATE_COMING) {
      onOpen = m_onOpen;
    }
  }
  if (!file) {
    return std::unexpected(notServed(i_name));
  }
  // Without the lock: the host may complete the file from inside it.
  if (onOpen && *onOpen) {
    (*onOpen)(i_name);
  }

  std::unique_lock lock(m_mutex);
  const auto settled = [&file] { return file->state != FILE_STATE_COMING; };
  if (m_timeout) {
    m_changed.wait_for(lock, i_stop, *m_timeout, settled);
  } else {
    m_changed.wait(lock, i_stop, settled);
  }
  switch (file->state) {
    case FILE_STATE_COMPLETE:
      break;
    case FILE_STATE_FAILED:
      return std::unexpected(file->why);
    case FILE_STATE_REMOVED:
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND,
                      "the host no longer serves " + i_name.generic_string()});
    case FILE_STATE_COMING:
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO,
          i_stop.stop_requested()
              ? "the engine stopped waiting for " + i_name.generic_string()
              : i_name.generic_string() + " did not come in time"});
  }
  const std::filesystem::path diskPath = file->served.diskPath;
  lock.unlock();
  // The error of the disk names the path, which is the host's to know and not
  // a viewer's. The viewer is told the name it knows.
  auto opened = m_disk.open({ports::VOLUME_ID_FILES, diskPath});
  if (!opened) {
    return std::unexpected(
        base::Error{opened.error().code,
                    "cannot open the file " + i_name.generic_string()});
  }
  return opened;
}

std::expected<std::string, base::Error> VirtualFileSystem::identity(
    const std::filesystem::path& i_name) {
  const std::scoped_lock lock(m_mutex);
  const std::shared_ptr<File> file = find(i_name);
  if (!file) {
    return std::unexpected(notServed(i_name));
  }
  return file->served.identity;
}

}  // namespace iv::host
