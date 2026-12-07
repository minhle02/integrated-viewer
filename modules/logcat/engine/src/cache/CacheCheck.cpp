#include "cache/CacheCheck.h"

#include <utility>

#include "cache/CacheIdentity.h"
#include "iv/base/Log.h"

namespace iv::logcat {
namespace {

// Keeps the records whose blocks are all in a pack of this size, and that
// follow one another: those after one that is not are not trusted.
void keepWhole(std::vector<BlockRecord>& o_records, const uint64_t i_packSize) {
  uint64_t packEnd = 0U;
  uint64_t sourceEnd = o_records.empty() ? 0U : o_records.front().sourceOffset;
  for (size_t index = 0U; index < o_records.size(); ++index) {
    const BlockRecord& record = o_records[index];
    if (record.packOffset != packEnd || record.sourceOffset != sourceEnd ||
        record.packEnd() > i_packSize) {
      o_records.resize(index);
      return;
    }
    packEnd = record.packEnd();
    sourceEnd = record.sourceEnd();
  }
}

}  // namespace

FileCheck CacheCheck::run(ports::FileSystem& i_files,
                          ports::CacheStore& i_caches,
                          const std::filesystem::path& i_path) {
  FileCheck check;
  auto identity = CacheIdentity::of(i_files, i_path);
  auto info = i_files.info(i_path);
  if (!identity || !info) {
    return check;  // reading it as text says what is wrong
  }
  check.identity = std::move(*identity);
  check.fileSize = info->size;
  std::unique_ptr<ports::CacheFolder> folder =
      i_caches.open(i_path, check.identity);
  if (!folder) {
    return check;
  }
  i_caches.removeOthers(i_path, check.identity);

  std::unique_ptr<ports::WriterLock> lock = folder->tryLock();
  JournalRead journal;
  auto source = folder->read(ports::CACHE_FILE_JOURNAL);
  auto pack = folder->read(ports::CACHE_FILE_PACK);
  if (!source || !pack || !Journal::read(**source, journal)) {
    IV_LOG_WARNING("cannot read the cache of {}", i_path.string());
    return check;
  }
  const bool ours = !journal.foreign && journal.identity == check.identity;
  std::vector<BlockRecord> records =
      ours ? journal.records : std::vector<BlockRecord>{};
  const size_t recorded = records.size();
  keepWhole(records, (*pack)->size());
  const bool whole = records.size() == recorded &&
                     (records.empty() ? 0U : records.back().sourceEnd()) ==
                         journal.sealedSourceSize;
  check.folder = std::move(folder);

  if (ours && journal.sealed && whole) {
    check.state = CACHE_STATE_SEALED;
    check.records = std::move(records);
    return check;
  }
  if (!lock) {
    // Another engine writes it. One of another format is not followed; one
    // whose writer has not written its header yet is.
    const bool started = !journal.foreign && !journal.identity;
    if (!ours && !started) {
      check.folder.reset();
      return check;
    }
    check.state = CACHE_STATE_FOLLOWED;
    check.records = std::move(records);
    check.journal = std::move(journal);
    return check;
  }

  // No one writes it: this engine does, from where it is good.
  auto writer =
      records.empty()
          ? CacheWriter::create(std::move(lock), *check.folder, check.identity)
          : CacheWriter::resume(std::move(lock), *check.folder, check.identity,
                                records);
  if (!writer) {
    IV_LOG_WARNING("cannot write the cache of {}: {}", i_path.string(),
                   writer.error().message);
    check.folder.reset();
    return check;
  }
  check.state = records.empty() ? CACHE_STATE_BUILT : CACHE_STATE_RESUMED;
  const uint64_t cachedEnd = records.empty() ? 0U : records.back().sourceEnd();
  // Nothing is left to read as text: it is sealed now.
  if (cachedEnd == check.fileSize && (*writer)->seal(check.fileSize)) {
    check.state = CACHE_STATE_SEALED;
    check.records = std::move(records);
    return check;
  }
  check.records = std::move(records);
  check.writer = std::move(*writer);
  return check;
}

}  // namespace iv::logcat
