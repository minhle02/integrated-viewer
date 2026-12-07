#include "RowReader.h"

#include <algorithm>
#include <exception>
#include <iterator>
#include <memory>
#include <utility>

#include "BlockProcessor.h"
#include "iv/base/Log.h"

namespace iv::logcat {

namespace {

// How many decoded blocks are kept.
constexpr size_t KEPT_BLOCKS = 2U;

}  // namespace

RowReader::RowReader(ports::FileSystem& i_files,
                     std::vector<std::filesystem::path> i_paths,
                     std::shared_ptr<const CacheFolders> i_caches)
    : m_files(i_files),
      m_paths(std::move(i_paths)),
      m_caches(std::move(i_caches)) {}

std::expected<const DecodedBlock*, base::Error> RowReader::decoded(
    const FilteredBlock& i_block) {
  const uint32_t file = i_block.position.fileIndex;
  for (const Decoded& kept : m_decoded) {
    if (kept.fileIndex == file && kept.record == i_block.packed) {
      return &kept.block;
    }
  }
  const BlockRecord& record = *i_block.packed;
  auto pack = m_caches->at(file)->read(ports::CACHE_FILE_PACK);
  if (!pack) {
    return std::unexpected(std::move(pack.error()));
  }
  m_frames.resize(static_cast<size_t>(record.packBytes()));
  if (auto read =
          BlockProcessor::readExactly(**pack, record.packOffset, m_frames);
      !read) {
    return std::unexpected(std::move(read.error()));
  }
  Decoded next{i_block.packed, file, {}};
  if (m_decoded.size() == KEPT_BLOCKS) {
    next.block = std::move(m_decoded.front().block);  // its buffers are reused
    m_decoded.erase(m_decoded.begin());
  }
  if (auto done = m_codec.decode(m_frames, record, DECODE_ALL, next.block);
      !done) {
    return std::unexpected(std::move(done.error()));
  }
  m_decoded.push_back(std::move(next));
  return &m_decoded.back().block;
}

RowBatch RowReader::read(const std::span<const RowLocation> i_locations) {
  RowBatch batch;
  batch.rows.reserve(i_locations.size());

  std::unique_ptr<ports::ByteSource> source;
  std::optional<uint32_t> openFile;  // the file source reads
  std::vector<uint64_t> lines;
  size_t next = 0U;
  while (next < i_locations.size()) {
    // The rows of one block are read together.
    const std::shared_ptr<const FilteredBlock>& block = i_locations[next].block;
    lines.clear();
    while (next < i_locations.size() && i_locations[next].block == block) {
      lines.push_back(i_locations[next].line);
      ++next;
    }

    const uint32_t file = block->position.fileIndex;
    const auto failed = [&batch, file](base::Error i_error) {
      batch.error = FileError{file, std::move(i_error)};
    };
    try {
      if (block->packed) {
        auto found = decoded(*block);
        if (!found) {
          failed(std::move(found.error()));
          break;
        }
        std::vector<Row> rows = BlockProcessor::rowsOf(**found, *block, lines);
        if (rows.size() != lines.size()) {
          failed({base::ERROR_CODE_IO, "the cache has changed"});
          break;
        }
        std::ranges::move(rows, std::back_inserter(batch.rows));
        continue;
      }
      if (openFile != file) {
        auto opened = m_files.open(m_paths.at(file));
        if (!opened) {
          failed(std::move(opened.error()));
          break;
        }
        source = std::move(*opened);
        openFile = file;
      }
      auto rows = BlockProcessor::readRows(*source, *block, lines);
      if (!rows) {
        failed(std::move(rows.error()));
        break;
      }
      // Every line asked for was there when it was loaded.
      if (rows->size() != lines.size()) {
        failed({base::ERROR_CODE_IO, "file has changed since it was loaded"});
        break;
      }
      std::ranges::move(*rows, std::back_inserter(batch.rows));
    } catch (const std::exception& error) {
      IV_LOG_ERROR("reading rows from file {} failed: {}", file, error.what());
      failed({base::ERROR_CODE_UNKNOWN, error.what()});
      break;
    }
  }
  return batch;
}

}  // namespace iv::logcat
