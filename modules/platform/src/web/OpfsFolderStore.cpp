#include "iv/platform/OpfsFolderStore.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <utility>

#include "BrowserCall.h"
#include "OpfsCalls.h"
#include "OpfsListed.h"
#include "iv/base/PathText.h"

namespace iv::platform {
namespace {

// What ivWebOpfsMakeFolder answers for one that is there.
constexpr double OPFS_MAKE_TAKEN = -1.0;

base::Error notFound(const std::filesystem::path& i_path) {
  return {base::ERROR_CODE_NOT_FOUND,
          "not a file: " + base::PathText::utf8(i_path)};
}

std::vector<std::filesystem::path> namesOf(
    const std::vector<OpfsListed>& i_listed) {
  std::vector<std::filesystem::path> names;
  names.reserve(i_listed.size());
  for (const OpfsListed& each : i_listed) {
    names.push_back(base::PathText::fromUtf8(each.name));
  }
  return names;
}

}  // namespace

OpfsFolderStore::OpfsFolderStore(std::string i_root,
                                 OpfsTempFileStore& i_worker)
    : m_root(std::move(i_root)), m_worker(i_worker.worker()) {}

bool OpfsFolderStore::isUnder(const std::filesystem::path& i_path) const {
  return i_path.has_filename() && i_path.parent_path() != i_path &&
         i_path.begin()->string() == m_root &&
         std::ranges::find(i_path, std::filesystem::path("..")) == i_path.end();
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
OpfsFolderStore::open(const ports::FileRef& i_file) {
  const std::filesystem::path& path = i_file.path;
  if (!isUnder(path)) {
    return std::unexpected(notFound(path));
  }
  const std::string folder = base::PathText::utf8(path.parent_path());
  const std::string name = base::PathText::utf8(path.filename());
  const auto size = BrowserCall::make(
      m_worker.queue, m_worker.thread,
      [&folder, &name](const BrowserCall::Answer& i_answer) {
        ivWebOpfsSize(folder.c_str(), name.c_str(), i_answer.context,
                      i_answer.value, i_answer.error);
      });
  if (!size) {
    return std::unexpected(size.error());
  }
  if (*size == OPFS_SIZE_NO_FILE) {
    return std::unexpected(notFound(path));
  }
  return std::make_unique<OpfsByteSource>(folder, name,
                                          static_cast<uint64_t>(*size),
                                          m_worker.queue, m_worker.thread);
}

std::expected<std::string, base::Error> OpfsFolderStore::identity(
    const ports::FileRef& i_file) {
  const std::filesystem::path& path = i_file.path;
  if (!isUnder(path)) {
    return std::unexpected(notFound(path));
  }
  const std::string folder = base::PathText::utf8(path.parent_path());
  const std::string name = base::PathText::utf8(path.filename());
  std::vector<OpfsListed> files;
  const auto listed = BrowserCall::make(
      m_worker.queue, m_worker.thread,
      [&folder, &files](const BrowserCall::Answer& i_answer) {
        ivWebOpfsList(folder.c_str(), &files, i_answer.context, i_answer.value,
                      i_answer.error);
      });
  if (!listed) {
    return std::unexpected(listed.error());
  }
  const auto found = std::ranges::find(files, name, &OpfsListed::name);
  if (found == files.end()) {
    return std::unexpected(notFound(path));
  }
  // A cache has the identity as the name of its folder: no "/". The name of
  // the file is left out, as it may be long.
  std::string text = folder;
  std::ranges::replace(text, '/', '-');
  return std::format("{}-{:.0f}-{:.0f}", text, found->sizeBytes,
                     found->writtenMs);
}

std::expected<bool, base::Error> OpfsFolderStore::makeFolder(
    const std::filesystem::path& i_folder) {
  const std::filesystem::path path = std::filesystem::path(m_root) / i_folder;
  const std::string parent = base::PathText::utf8(path.parent_path());
  const std::string name = base::PathText::utf8(path.filename());
  const auto made = BrowserCall::make(
      m_worker.queue, m_worker.thread,
      [&parent, &name](const BrowserCall::Answer& i_answer) {
        ivWebOpfsMakeFolder(parent.c_str(), name.c_str(), i_answer.context,
                            i_answer.value, i_answer.error);
      });
  if (!made) {
    return std::unexpected(made.error());
  }
  return *made != OPFS_MAKE_TAKEN;
}

std::expected<std::vector<std::filesystem::path>, base::Error>
OpfsFolderStore::folders(const std::filesystem::path& i_folder) {
  const std::string folder =
      base::PathText::utf8(std::filesystem::path(m_root) / i_folder);
  std::vector<OpfsListed> listed;
  const auto answer = BrowserCall::make(
      m_worker.queue, m_worker.thread,
      [&folder, &listed](const BrowserCall::Answer& i_answer) {
        ivWebOpfsListFolders(folder.c_str(), &listed, i_answer.context,
                             i_answer.value, i_answer.error);
      });
  if (!answer) {
    return std::unexpected(answer.error());
  }
  return namesOf(listed);
}

std::expected<std::vector<std::filesystem::path>, base::Error>
OpfsFolderStore::files(const std::filesystem::path& i_folder) {
  const std::string folder =
      base::PathText::utf8(std::filesystem::path(m_root) / i_folder);
  std::vector<OpfsListed> listed;
  const auto answer = BrowserCall::make(
      m_worker.queue, m_worker.thread,
      [&folder, &listed](const BrowserCall::Answer& i_answer) {
        ivWebOpfsList(folder.c_str(), &listed, i_answer.context, i_answer.value,
                      i_answer.error);
      });
  if (!answer) {
    return std::unexpected(answer.error());
  }
  return namesOf(listed);
}

std::expected<ports::RemoveOutcome, base::Error> OpfsFolderStore::removeFolder(
    const std::filesystem::path& i_folder) {
  const std::filesystem::path path = std::filesystem::path(m_root) / i_folder;
  const std::string parent = base::PathText::utf8(path.parent_path());
  const std::string name = base::PathText::utf8(path.filename());
  const auto answer = BrowserCall::make(
      m_worker.queue, m_worker.thread,
      [&parent, &name](const BrowserCall::Answer& i_answer) {
        ivWebOpfsRemove(parent.c_str(), name.c_str(), 1, i_answer.context,
                        i_answer.value, i_answer.error);
      });
  if (!answer) {
    return std::unexpected(answer.error());
  }
  if (*answer == OPFS_REMOVE_HELD) {
    return ports::REMOVE_OUTCOME_IN_USE;
  }
  return *answer == OPFS_REMOVE_ABSENT ? ports::REMOVE_OUTCOME_GONE
                                       : ports::REMOVE_OUTCOME_REMOVED;
}

}  // namespace iv::platform
