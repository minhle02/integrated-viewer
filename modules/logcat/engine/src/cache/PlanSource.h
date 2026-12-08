#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "BlockReader.h"
#include "UnitSource.h"
#include "cache/BlockRecord.h"
#include "iv/ports/ByteSource.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// How a file is read: the blocks of its cache first, then its text from where
// they end. A file without a cache is all text, which is the plan a file has
// until it is given another.
struct FilePlan {
  // The blocks to read from the cache, in order.
  std::vector<std::shared_ptr<const BlockRecord>> records;
  // The cache, if there are records.
  std::shared_ptr<ports::CacheFolder> folder;
  // Another engine writes the cache: more records will come, and are waited
  // for, until it is sealed.
  bool following = false;
  // After the records, the rest of the file as text.
  bool textAfter = true;
  // The cache is written here: its text blocks end at a change of date, as
  // the cache needs, and if its text gives no block, it gives an end unit.
  bool splitDates = false;
};

// Reads a list of files one after another, each by its plan. A unit never
// holds parts of two files.
//
// A file whose cache is written here, and whose text gives no block at all,
// gives an end unit: one of no bytes, at the file's end, so that its cache is
// sealed. It is an empty file, or one whose cache held all of it already.
class PlanSource final : public UnitSource {
 public:
  // i_files must outlive the reader. i_blockSize must not be 0.
  PlanSource(ports::FileSystem& i_files,
             std::vector<std::filesystem::path> i_paths,
             const size_t i_blockSize);
  PlanSource(const PlanSource&) = delete;
  PlanSource& operator=(const PlanSource&) = delete;

  // Before the file is reached.
  void setPlan(uint32_t i_file, FilePlan i_plan);

  // A followed file has more records, and is sealed or not.
  void follow(uint32_t i_file,
              std::vector<std::shared_ptr<const BlockRecord>> i_records,
              bool i_sealed);

  // A followed file goes on as text from where its records end, its blocks
  // ending at date changes: its writer has gone, and this engine took over.
  void resume(uint32_t i_file);

  /**
   * @brief Reads the next unit, opening each file when it is reached.
   *
   * @param[out] o_buffer Holds the unit's bytes afterwards.
   *
   * @return The unit, or `std::nullopt` after the last file, or while a
   *         followed file waits for more (isWaiting says which). Files without
   *         any bytes are passed over, but for their end unit. An error means
   * one file cannot be opened or read: the next call goes on with the file
   * after it.
   */
  std::expected<std::optional<Unit>, FileError> next(
      std::vector<std::byte>& o_buffer) override;

  bool isWaiting() const override { return m_waiting; }

 private:
  struct FileState {
    FilePlan plan;
    size_t nextRecord = 0U;
    bool gaveText = false;  // a block of its text
  };

  std::expected<std::optional<Unit>, FileError> nextPacked(
      FileState& o_file, std::vector<std::byte>& o_buffer);

  // Where the file's text starts: where its records end, as far as they are
  // known.
  static uint64_t textStart(const FileState& i_file);

  // Leaves the current file for the next one.
  void closeFile();

  ports::FileSystem& m_files;
  std::vector<std::filesystem::path> m_paths;
  std::vector<FileState> m_states;  // one per path
  size_t m_blockSize;
  size_t m_index = 0U;  // the current file
  bool m_waiting = false;
  std::unique_ptr<ports::ByteSource> m_pack;  // of the current file's cache
  std::unique_ptr<ports::ByteSource> m_source;
  std::optional<BlockReader> m_reader;  // reads m_source, while a file is open
};

}  // namespace iv::logcat
