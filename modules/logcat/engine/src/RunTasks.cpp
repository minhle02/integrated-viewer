#include "RunTasks.h"

#include <cassert>
#include <optional>
#include <span>
#include <utility>

#include "BlockProcessor.h"
#include "cache/CacheCheck.h"
#include "iv/base/Log.h"

namespace iv::logcat {

CheckTask::CheckTask(std::shared_ptr<Looper> i_looper,
                     std::shared_ptr<Run> i_run, ports::FileSystem& i_files,
                     ports::CacheStore& i_caches, ports::FileRef i_file,
                     const uint32_t i_fileIndex)
    : RunTask(std::move(i_looper), std::move(i_run)),
      m_files(i_files),
      m_caches(i_caches),
      m_ref(std::move(i_file)),
      m_fileIndex(i_fileIndex) {}

ports::TaskPriority CheckTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult CheckTask::work() {
  return FileChecked{owner(), m_fileIndex,
                     CacheCheck::run(m_files, m_caches, m_ref)};
}

ReadTask::ReadTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
                   std::unique_ptr<UnitSource> i_reader, ReadBuffer i_buffer)
    : RunTask(std::move(i_looper), std::move(i_run)),
      m_reader(std::move(i_reader)),
      m_buffer(std::move(i_buffer)) {}

ports::TaskPriority ReadTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult ReadTask::work() {
  auto result = m_reader->next(m_buffer.bytes);
  if (!result) {
    return ReadFailed{owner(), std::move(m_reader), std::move(m_buffer),
                      std::move(result.error())};
  }
  const std::optional<Unit>& next = *result;
  if (!next) {
    return ReadDone{owner(), std::move(m_reader), std::move(m_buffer)};
  }
  assert(next->bytes.data() == m_buffer.bytes.data());
  return UnitRead{owner(),
                  std::move(m_reader),
                  std::move(m_buffer),
                  next->bytes.size(),
                  next->fileIndex,
                  next->fileSize,
                  next->offset,
                  next->packed,
                  next->endsFile,
                  next->tail};
}

BuildTask::BuildTask(std::shared_ptr<Looper> i_looper, const uint64_t i_number,
                     const uint64_t i_index, UnitRead i_unit,
                     std::shared_ptr<const LayerSet> i_layers,
                     const bool i_encode)
    : RunTask(std::move(i_looper), i_unit.owner),
      m_number(i_number),
      m_index(i_index),
      m_unit(std::move(i_unit)),
      m_layers(std::move(i_layers)),
      m_encode(i_encode) {}

ports::TaskPriority BuildTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult BuildTask::work() {
  ReadBuffer& buffer = m_unit.buffer;
  // The block is read whether a layer may let it through or not.
  LayerRules rules = BlockProcessor::rulesOf(*m_layers, m_index, nullptr);
  const auto compiled =
      BlockProcessor::compile(*m_layers, LAYER_TIME, buffer, rules);
  if (!compiled) {
    return LoadFailed{owner(), compiled.error().error};
  }
  const std::span<const std::byte> bytes =
      std::span<const std::byte>(buffer.bytes).first(m_unit.byteCount);
  LayeredBlock indexed = BlockProcessor::index(
      BlockPosition{m_unit.fileIndex, m_unit.offset, 0U}, bytes);
  // Every line is parsed once, for the layers, for its time and for the cache.
  BlockProcessor::parse(bytes, buffer.parsed, buffer.lengths);
  const std::span<const LogLine> lines(buffer.parsed);
  indexed.times = std::make_shared<const BlockTimes>(BlockTimes::of(lines));
  LayeredBlock block = BlockProcessor::evaluate(indexed, lines, LAYER_TIME,
                                                rules, m_layers->versions);
  if (!m_encode) {
    return BlockParsed{owner(),         m_number,         std::move(buffer),
                       m_unit.fileSize, std::move(block), std::nullopt,
                       m_unit.endsFile, m_unit.tail};
  }
  auto encoded =
      buffer.codec.encode(buffer.parsed, buffer.lengths, m_unit.offset);
  // A block that cannot be encoded is still shown: the cache of its file
  // stops before it.
  std::optional<EncodedBlock> kept;
  if (encoded) {
    kept = std::move(*encoded);
  } else {
    IV_LOG_WARNING("cannot encode a block of file {}: {}", m_unit.fileIndex,
                   encoded.error().message);
  }
  return BlockParsed{owner(),         m_number,         std::move(buffer),
                     m_unit.fileSize, std::move(block), std::move(kept),
                     m_unit.endsFile, m_unit.tail};
}

DecodeTask::DecodeTask(std::shared_ptr<Looper> i_looper,
                       const uint64_t i_number, const uint64_t i_index,
                       UnitRead i_unit,
                       std::shared_ptr<const LayerSet> i_layers)
    : RunTask(std::move(i_looper), i_unit.owner),
      m_number(i_number),
      m_index(i_index),
      m_unit(std::move(i_unit)),
      m_layers(std::move(i_layers)) {}

ports::TaskPriority DecodeTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult DecodeTask::work() {
  ReadBuffer& buffer = m_unit.buffer;
  const BlockRecord& record = *m_unit.packed;
  // A layer that no line of the block may pass is not compiled nor evaluated.
  const BlockTimes times = LayeredBlocks::timesOf(record);
  LayerRules rules =
      BlockProcessor::rulesOf(*m_layers, m_index, &record.summary, &times);
  const auto compiled =
      BlockProcessor::compile(*m_layers, LAYER_TIME, buffer, rules);
  if (!compiled) {
    return LoadFailed{owner(), compiled.error().error};
  }
  // The lengths index the block, and the columns the filters read are decoded:
  // no line is built for the rest.
  ColumnParts parts = BlockProcessor::columnPartsFor(*m_layers, LAYER_TIME);
  parts.lengths = true;
  const auto decoded = buffer.codec.decodeColumns(
      std::span<const std::byte>(buffer.bytes).first(m_unit.byteCount), record,
      parts, buffer.columns);
  if (!decoded) {
    return LoadFailed{owner(), decoded.error()};
  }
  LayeredBlock indexed = BlockProcessor::index(
      BlockPosition{m_unit.fileIndex, record.sourceOffset, 0U},
      std::span<const uint32_t>(buffer.columns.lengths));
  indexed.packed = m_unit.packed;
  auto block = BlockProcessor::evaluate(indexed, buffer.columns, LAYER_TIME,
                                        rules, m_layers->versions);
  if (!block) {
    return LoadFailed{owner(), std::move(block.error())};
  }
  return BlockParsed{owner(),
                     m_number,
                     std::move(buffer),
                     m_unit.fileSize,
                     std::move(*block),
                     std::nullopt,
                     false};
}

WriteTask::WriteTask(std::shared_ptr<Looper> i_looper,
                     std::shared_ptr<Run> i_run,
                     std::unique_ptr<CacheWriter> i_writer,
                     const uint64_t i_number, const uint32_t i_fileIndex,
                     EncodedBlock i_block,
                     const std::optional<uint64_t> i_sealAt)
    : RunTask(std::move(i_looper), std::move(i_run)),
      m_writer(std::move(i_writer)),
      m_number(i_number),
      m_fileIndex(i_fileIndex),
      m_block(std::move(i_block)),
      m_sealAt(i_sealAt) {}

ports::TaskPriority WriteTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult WriteTask::work() {
  auto record = m_writer->write(m_block);
  bool sealed = false;
  if (record && m_sealAt) {
    if (auto done = m_writer->seal(*m_sealAt); !done) {
      record = std::unexpected(std::move(done.error()));
    } else {
      sealed = true;
    }
  }
  return BlockWritten{owner(),           m_number,
                      m_fileIndex,       std::move(m_writer),
                      std::move(record), sealed};
}

RecheckReadTask::RecheckReadTask(std::shared_ptr<Looper> i_looper,
                                 std::shared_ptr<Run> i_run,
                                 std::unique_ptr<BlockRereader> i_reader,
                                 ReadBuffer i_buffer, const size_t i_index,
                                 std::shared_ptr<const LayeredBlock> i_block,
                                 std::shared_ptr<const LayerSet> i_layers)
    : RecheckBase(std::move(i_looper), std::move(i_run)),
      m_reader(std::move(i_reader)),
      m_buffer(std::move(i_buffer)),
      m_index(i_index),
      m_block(std::move(i_block)),
      m_layers(std::move(i_layers)) {}

ports::TaskPriority RecheckReadTask::priority() const {
  return ports::TASK_PRIORITY_NORMAL;
}

WorkerResult RecheckReadTask::work() {
  // The same part as RecheckTask decodes, from the same layers.
  const DecodePart part = BlockProcessor::partFor(
      *m_layers, LayeredBlocks::firstStale(*m_block, *m_layers));
  auto read = m_reader->read(*m_block, part, m_buffer.bytes);
  if (!read) {
    return RecheckReadFailed{owner(),
                             std::move(m_reader),
                             std::move(m_buffer),
                             m_index,
                             std::move(m_block),
                             std::move(m_layers),
                             std::move(read.error())};
  }
  return RecheckRead{owner(), std::move(m_reader), std::move(m_buffer),
                     m_index, std::move(m_block),  std::move(m_layers)};
}

RecheckTask::RecheckTask(std::shared_ptr<Looper> i_looper, RecheckRead i_read)
    : RecheckBase(std::move(i_looper), i_read.owner),
      m_read(std::move(i_read)) {}

ports::TaskPriority RecheckTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult RecheckTask::work() {
  const LayerSet& layers = *m_read.layers;
  const LayeredBlock& block = *m_read.block;
  ReadBuffer& buffer = m_read.buffer;
  const Layer from = LayeredBlocks::firstStale(block, layers);
  const BlockTimes times = LayeredBlocks::timesOf(block);
  LayerRules rules = BlockProcessor::rulesOf(
      layers, m_read.index, LayeredBlocks::summaryOf(block), &times);
  const auto compiled = BlockProcessor::compile(layers, from, buffer, rules);
  if (!compiled) {
    return RecheckFailed{owner(), compiled.error().error};
  }
  if (!block.packed) {
    LayeredBlock rechecked = BlockProcessor::evaluate(
        block, std::span<const std::byte>(buffer.bytes), from, rules,
        layers.versions);
    return BlockRechecked{owner(), std::move(buffer), m_read.index,
                          std::move(m_read.layers), std::move(rechecked)};
  }
  // A block of the cache: filters look at its columns, and a line is built
  // only for one that a pattern on the whole row asks about. The frames read
  // are those of partFor, which are those these columns come from.
  const auto decoded = buffer.codec.decodeColumns(
      buffer.bytes, *block.packed, BlockProcessor::columnPartsFor(layers, from),
      buffer.columns);
  if (!decoded) {
    return RecheckFailed{owner(), decoded.error()};
  }
  auto rechecked = BlockProcessor::evaluate(block, buffer.columns, from, rules,
                                            layers.versions);
  if (!rechecked) {
    return RecheckFailed{owner(), std::move(rechecked.error())};
  }
  return BlockRechecked{owner(), std::move(buffer), m_read.index,
                        std::move(m_read.layers), std::move(*rechecked)};
}

ScanTask::ScanTask(std::shared_ptr<Looper> i_looper, std::shared_ptr<Run> i_run,
                   std::unique_ptr<BlockScanner> i_scanner,
                   std::shared_ptr<const LayeredBlock> i_block,
                   const size_t i_maxRows)
    : EngineTask(std::move(i_looper), std::move(i_run)),
      m_scanner(std::move(i_scanner)),
      m_block(std::move(i_block)),
      m_maxRows(i_maxRows) {}

ports::TaskPriority ScanTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

WorkerResult ScanTask::work() {
  auto scan = m_scanner->scan(*m_block, m_maxRows);
  return BlockScanned{owner(), std::move(m_scanner), std::move(scan)};
}

}  // namespace iv::logcat
