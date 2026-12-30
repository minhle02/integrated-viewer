#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "BlockRereader.h"
#include "LayeredBlock.h"
#include "ReadBuffer.h"
#include "cache/CacheFolders.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// The requests that read all of a log once.
using ScanRequest = std::variant<CountLinesByTag, FindLines>;

// The lines of one tag and one ID in a block.
struct TagIdLines {
  uint32_t tag = 0U;  // a number into the tags of the block
  uint32_t id = 0U;
  uint64_t lines = 0U;
};

// What a scan takes from one block.
struct BlockScan {
  // Of CountLinesByTag: the tags of the block, and each pair of a tag and an
  // ID once.
  std::vector<std::string> tags;
  std::vector<TagIdLines> pairs;
  // Of FindLines. Their line numbers across files are not set.
  std::vector<Row> rows;
};

// Reads blocks of a load for a scan, one after another, and does its work on
// them. One thread at a time may use it.
class BlockScanner {
 public:
  // i_refs is the list the blocks were loaded from. i_files must outlive the
  // scanner.
  BlockScanner(ports::FileSystem& i_files, std::vector<ports::FileRef> i_refs,
               std::shared_ptr<const CacheFolders> i_caches);

  // What the blocks after this are scanned for. Fails if a pattern is wrong.
  std::expected<void, base::Error> begin(const ScanRequest& i_request);

  // Reads the block and scans it. It finds i_maxRows lines at most.
  std::expected<BlockScan, base::Error> scan(const LayeredBlock& i_block,
                                             const size_t i_maxRows);

 private:
  // The conditions of FindLines.
  struct Search {
    std::vector<Filter> filters;  // one
    FilterEvaluator evaluator;
  };

  std::expected<BlockScan, base::Error> count(const LayeredBlock& i_block);
  std::expected<BlockScan, base::Error> find(Search& o_search,
                                             const LayeredBlock& i_block,
                                             const size_t i_maxRows);
  std::expected<BlockScan, base::Error> findInText(Search& o_search,
                                                   const LayeredBlock& i_block,
                                                   const size_t i_maxRows);

  // Reads the frames that i_parts needs of a block of the cache, and decodes
  // them into the columns of the buffer.
  std::expected<void, base::Error> decode(const LayeredBlock& i_block,
                                          const ColumnParts& i_parts);
  // Reads a block of text, and parses its lines into the buffer.
  std::expected<void, base::Error> parse(const LayeredBlock& i_block);

  BlockRereader m_reader;
  ReadBuffer m_buffer;
  TagCountId m_countId = TAG_COUNT_ID_PID;
  std::optional<Search> m_search;  // none: the scan counts
};

}  // namespace iv::logcat
