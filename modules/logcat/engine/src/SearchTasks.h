#pragma once

// The tasks of a search, other than RowTask.

#include <cstddef>
#include <memory>

#include "EngineTask.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/FilteredBlock.h"
#include "iv/logcat/engine/ReadBuffer.h"
#include "iv/logcat/engine/SearchReader.h"
#include "iv/logcat/engine/WorkerResult.h"

namespace iv::logcat {

using SearchTask = EngineTask<Search, SearchFailed>;

// Reads one block again.
class SearchReadTask final : public SearchTask {
 public:
  // i_block is the block at position i_number of the search.
  SearchReadTask(std::shared_ptr<Looper> i_looper,
                 std::shared_ptr<Search> i_search,
                 std::unique_ptr<SearchReader> i_reader, SearchBuffer i_buffer,
                 const size_t i_number,
                 std::shared_ptr<const FilteredBlock> i_block);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  std::unique_ptr<SearchReader> m_reader;
  SearchBuffer m_buffer;
  size_t m_number;
  std::shared_ptr<const FilteredBlock> m_block;
};

// Searches one block that was read.
class MatchTask final : public SearchTask {
 public:
  // i_read is the result of the read. Its reader has been taken out.
  // i_pattern is compiled into the block's buffer if it has no matcher yet.
  MatchTask(std::shared_ptr<Looper> i_looper, SearchBlockRead i_read,
            std::shared_ptr<const FilteredBlock> i_block,
            std::shared_ptr<const TextMatch> i_pattern);

  ports::TaskPriority priority() const override;

 private:
  WorkerResult work() override;

  SearchBlockRead m_read;
  std::shared_ptr<const FilteredBlock> m_block;
  std::shared_ptr<const TextMatch> m_pattern;
};

}  // namespace iv::logcat
