#include "cache/FileCache.h"

#include <cassert>
#include <utility>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"

namespace iv::logcat {

FileCache::FileCache(CacheStatus i_status) : m_status(std::move(i_status)) {}

bool FileCache::isBuilding() const {
  return isIdle() || std::holds_alternative<CacheWriting>(m_status);
}

bool FileCache::isIdle() const {
  return std::holds_alternative<CacheIdle>(m_status);
}

void FileCache::found(FileCheck& o_check) {
  assert(std::holds_alternative<CacheUnchecked>(m_status));
  if (o_check.writer) {
    m_status = CacheIdle{std::move(o_check.writer)};
  } else if (o_check.state == CACHE_STATE_SEALED) {
    m_status = CacheSealed{};
  } else if (o_check.state == CACHE_STATE_FOLLOWED) {
    m_status =
        CacheFollowing{std::move(o_check.identity), std::move(o_check.records)};
  } else {
    m_status = CacheText{};
  }
}

std::unique_ptr<CacheWriter> FileCache::startWrite() {
  std::unique_ptr<CacheWriter> writer =
      std::move(std::get<CacheIdle>(m_status).writer);
  m_status = CacheWriting{};
  return writer;
}

void FileCache::written(std::unique_ptr<CacheWriter> i_writer,
                        const bool i_sealed) {
  assert(std::holds_alternative<CacheWriting>(m_status));
  if (i_sealed) {
    m_status = CacheSealed{};
  } else {
    m_status = CacheIdle{std::move(i_writer)};
  }
}

void FileCache::writeFailed() {
  assert(std::holds_alternative<CacheWriting>(m_status));
  m_status = CacheText{};
}

void FileCache::seal(const uint64_t i_size,
                     const std::filesystem::path& i_path) {
  const CacheIdle* const idle = std::get_if<CacheIdle>(&m_status);
  if (idle == nullptr) {
    return;
  }
  if (auto sealed = idle->writer->seal(i_size); !sealed) {
    IV_LOG_WARNING("cannot seal the cache of {}: {}",
                   base::PathText::utf8(i_path), sealed.error().message);
    m_status = CacheText{};
    return;
  }
  m_status = CacheSealed{};
}

void FileCache::giveUp() {
  assert(!std::holds_alternative<CacheWriting>(m_status));
  if (isIdle()) {
    m_status = CacheText{};
  }
}

void FileCache::grew(const std::vector<BlockRecord>& i_records,
                     const bool i_sealed) {
  CacheFollowing* const following = std::get_if<CacheFollowing>(&m_status);
  if (following == nullptr) {
    return;
  }
  following->records.insert(following->records.end(), i_records.begin(),
                            i_records.end());
  if (i_sealed) {
    m_status = CacheSealed{};
  }
}

void FileCache::takeOver(std::shared_ptr<ports::WriterLock> i_lock,
                         ports::CacheFolder& i_folder,
                         const std::filesystem::path& i_path) {
  const CacheFollowing following =
      std::move(std::get<CacheFollowing>(m_status));
  auto writer =
      following.records.empty()
          ? CacheWriter::create(std::move(i_lock), i_folder, following.identity)
          : CacheWriter::resume(std::move(i_lock), i_folder, following.identity,
                                following.records);
  if (!writer) {
    // The rest is read as text, and not kept.
    IV_LOG_WARNING("cannot go on with the cache of {}: {}",
                   base::PathText::utf8(i_path), writer.error().message);
    m_status = CacheText{};
    return;
  }
  m_status = CacheIdle{std::move(*writer)};
}

}  // namespace iv::logcat
