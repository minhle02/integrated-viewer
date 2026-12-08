#include "cache/PlanSource.h"

#include <cassert>
#include <span>
#include <utility>

#include "BlockProcessor.h"

namespace iv::logcat {

PlanSource::PlanSource(ports::FileSystem& i_files,
                       std::vector<std::filesystem::path> i_paths,
                       const size_t i_blockSize)
    : m_files(i_files),
      m_paths(std::move(i_paths)),
      m_states(m_paths.size()),
      m_blockSize(i_blockSize) {
  assert(i_blockSize > 0U);
}

void PlanSource::setPlan(const uint32_t i_file, FilePlan i_plan) {
  m_states.at(i_file) = FileState{std::move(i_plan), 0U};
}

void PlanSource::follow(
    const uint32_t i_file,
    std::vector<std::shared_ptr<const BlockRecord>> i_records,
    const bool i_sealed) {
  FilePlan& plan = m_states.at(i_file).plan;
  for (auto& record : i_records) {
    plan.records.push_back(std::move(record));
  }
  if (i_sealed) {
    plan.following = false;
  }
}

void PlanSource::resume(const uint32_t i_file) {
  FilePlan& plan = m_states.at(i_file).plan;
  plan.following = false;
  plan.textAfter = true;
  plan.splitDates = true;
}

std::expected<std::optional<Unit>, FileError> PlanSource::next(
    std::vector<std::byte>& o_buffer) {
  m_waiting = false;
  while (m_index < m_paths.size()) {
    const auto fileIndex = static_cast<uint32_t>(m_index);
    FileState& file = m_states[m_index];
    if (file.nextRecord < file.plan.records.size()) {
      return nextPacked(file, o_buffer);
    }
    if (file.plan.following) {
      m_waiting = true;
      return std::nullopt;
    }
    if (file.plan.textAfter) {
      if (!m_reader) {
        auto source = m_files.open(m_paths[m_index]);
        if (!source) {
          closeFile();
          return std::unexpected(
              FileError{fileIndex, std::move(source.error())});
        }
        m_source = std::move(*source);
        m_reader.emplace(*m_source, m_blockSize, textStart(file),
                         file.plan.splitDates);
      }
      auto block = m_reader->next(o_buffer);
      if (!block) {
        closeFile();
        return std::unexpected(FileError{fileIndex, std::move(block.error())});
      }
      const uint64_t size = m_source->size();
      if (*block) {
        file.gaveText = true;
        return Unit{
            .fileIndex = fileIndex,
            .fileSize = size,
            .offset = (*block)->offset,
            .bytes = (*block)->bytes,
            .packed = nullptr,
            .endsFile = (*block)->offset + (*block)->bytes.size() == size};
      }
      if (file.plan.splitDates && !file.gaveText && textStart(file) == size) {
        closeFile();
        return Unit{.fileIndex = fileIndex,
                    .fileSize = size,
                    .offset = size,
                    .bytes = std::span(o_buffer).first(0U),
                    .packed = nullptr,
                    .endsFile = true};
      }
    }
    closeFile();  // this file has no more
  }
  return std::nullopt;
}

std::expected<std::optional<Unit>, FileError> PlanSource::nextPacked(
    FileState& o_file, std::vector<std::byte>& o_buffer) {
  const auto fileIndex = static_cast<uint32_t>(m_index);
  const std::shared_ptr<const BlockRecord> record =
      o_file.plan.records[o_file.nextRecord];
  // A cache being written grows: it is opened again to see the new blocks.
  if (!m_pack || m_pack->size() < record->packEnd()) {
    auto pack = o_file.plan.folder->read(ports::CACHE_FILE_PACK);
    if (!pack) {
      closeFile();
      return std::unexpected(FileError{fileIndex, std::move(pack.error())});
    }
    m_pack = std::move(*pack);
  }
  o_buffer.resize(static_cast<size_t>(record->packBytes()));
  auto read =
      m_pack->size() < record->packEnd()
          ? std::expected<void, base::Error>(std::unexpected(base::Error{
                base::ERROR_CODE_IO, "the cache is shorter than its journal"}))
          : BlockProcessor::readExactly(*m_pack, record->packOffset, o_buffer);
  if (!read) {
    closeFile();
    return std::unexpected(FileError{fileIndex, std::move(read.error())});
  }
  ++o_file.nextRecord;
  // The file is not opened for its cache: it is as long as its cache knows.
  return Unit{.fileIndex = fileIndex,
              .fileSize = textStart(o_file),
              .offset = record->sourceOffset,
              .bytes = o_buffer,
              .packed = record,
              .endsFile = false};
}

uint64_t PlanSource::textStart(const FileState& i_file) {
  const auto& records = i_file.plan.records;
  return records.empty() ? 0U : records.back()->sourceEnd();
}

void PlanSource::closeFile() {
  m_reader.reset();  // before the source it reads
  m_source.reset();
  m_pack.reset();
  ++m_index;
}

}  // namespace iv::logcat
