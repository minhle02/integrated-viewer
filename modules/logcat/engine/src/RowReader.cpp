#include "iv/logcat/engine/RowReader.h"

#include <algorithm>
#include <exception>
#include <iterator>
#include <memory>
#include <utility>

#include "iv/base/Log.h"
#include "iv/logcat/engine/BlockProcessor.h"

namespace iv::logcat {

RowReader::RowReader(ports::FileSystem& i_files,
                     std::vector<std::filesystem::path> i_paths,
                     std::shared_ptr<const FilterSet> i_filterSet)
    : m_files(i_files),
      m_paths(std::move(i_paths)),
      m_filterSet(std::move(i_filterSet)) {}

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
      if (!m_filters) {
        // The load compiled the same set before it had any row to give.
        auto compiled = FilterEvaluator::create(*m_filterSet);
        if (!compiled) {
          failed(std::move(compiled.error().error));
          break;
        }
        m_filters.emplace(std::move(*compiled));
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
      auto rows = BlockProcessor::readRows(*source, *block, lines, *m_filters);
      if (!rows) {
        failed(std::move(rows.error()));
        break;
      }
      // Every line asked for parsed when it was loaded.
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
