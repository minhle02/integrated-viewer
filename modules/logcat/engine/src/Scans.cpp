#include "Scans.h"

#include <algorithm>
#include <iterator>
#include <tuple>
#include <utility>
#include <variant>

#include "RunTasks.h"

namespace iv::logcat {
namespace {

// An answer has at most so many pairs of a tag and an ID.
constexpr size_t MAX_PAIRS = 50000U;

// The lines of one tag and one ID.
struct Pair {
  const std::string* tag = nullptr;
  uint32_t id = 0U;
  uint64_t lines = 0U;
};

// The one with more lines first.
bool hasMoreLines(const Pair& i_one, const Pair& i_other) {
  return std::tie(i_other.lines, *i_one.tag, i_one.id) <
         std::tie(i_one.lines, *i_other.tag, i_other.id);
}

}  // namespace

Scans::Scans(RunContext& i_context, const BlockList& i_blocks,
             ports::FileSystem& i_files,
             const std::vector<ports::FileRef>& i_refs,
             std::shared_ptr<const CacheFolders> i_folders,
             ports::Executor& i_workers)
    : m_context(i_context),
      m_blocks(i_blocks),
      m_files(i_files),
      m_refs(i_refs),
      m_folders(std::move(i_folders)),
      m_workers(i_workers) {}

void Scans::add(const std::shared_ptr<Run>& i_owner, ScanRequest i_request) {
  if (m_refs.empty()) {
    answerError(ticketOf(i_request),
                {base::ERROR_CODE_NOT_FOUND, "no log is open"});
    return;
  }
  m_waiting.push_back(std::move(i_request));
  if (!m_active) {
    next(i_owner);
  }
}

void Scans::scanned(BlockScanned i_result) {
  m_scanner = std::move(i_result.scanner);
  if (!m_active) {
    return;  // it was cancelled
  }
  if (i_result.scan) {
    add(std::move(*i_result.scan), *m_active);
  } else {
    answerError(m_active->ticket, std::move(i_result.scan.error()));
    m_active.reset();
  }
  next(i_result.owner);
}

void Scans::failed(const ScanFailed& i_result) {
  if (!m_active) {
    return;
  }
  // The task did not bring its scanner back: the next scan makes another.
  answerError(m_active->ticket, i_result.error);
  m_active.reset();
  next(i_result.owner);
}

void Scans::cancel() {
  const base::Error closed{base::ERROR_CODE_NOT_FOUND, "the log was closed"};
  if (m_active) {
    answerError(m_active->ticket, closed);
    m_active.reset();
  }
  for (const ScanRequest& waiting : m_waiting) {
    answerError(ticketOf(waiting), closed);
  }
  m_waiting.clear();
}

void Scans::next(const std::shared_ptr<Run>& i_owner) {
  while (m_active || !m_waiting.empty()) {
    if (!m_active) {
      const ScanRequest request = std::move(m_waiting.front());
      m_waiting.pop_front();
      m_active = start(request);
    }
    if (!m_active) {
      continue;  // its request was wrong
    }
    Active& active = *m_active;
    if (!isComplete(active)) {
      // One more line than the limit says whether any is left out.
      const size_t maxRows =
          active.limit > 0U ? active.limit + 1U - active.rows.size() : 0U;
      m_workers.post(std::make_unique<ScanTask>(
          m_context.looper, i_owner, std::move(m_scanner),
          active.blocks[active.next], maxRows));
      ++active.next;
      return;
    }
    // Not active before the answer, which may ask for the next scan.
    Active done = std::move(active);
    m_active.reset();
    answer(std::move(done));
  }
  m_scanner.reset();  // nothing scans, so what it read with is not needed
}

std::optional<Scans::Active> Scans::start(const ScanRequest& i_request) {
  if (!m_scanner) {
    m_scanner = std::make_unique<BlockScanner>(m_files, m_refs, m_folders);
  }
  if (auto begun = m_scanner->begin(i_request); !begun) {
    answerError(ticketOf(i_request), std::move(begun.error()));
    return std::nullopt;
  }
  Active active;
  active.ticket = ticketOf(i_request);
  if (const auto* const find = std::get_if<FindLines>(&i_request)) {
    active.limit = find->limit;
  }
  active.lineCount = m_blocks.lineCount();
  active.blocks.reserve(m_blocks.size());
  for (size_t index = 0U; index < m_blocks.size(); ++index) {
    active.blocks.push_back(m_blocks.at(index));
  }
  return active;
}

void Scans::add(BlockScan i_scan, Active& o_active) {
  std::vector<IdLines*> tags(i_scan.tags.size(), nullptr);
  for (const TagIdLines& pair : i_scan.pairs) {
    IdLines*& ids = tags.at(pair.tag);
    if (ids == nullptr) {
      // A map keeps its values where they are when it grows.
      ids = &o_active.tags[i_scan.tags[pair.tag]];
    }
    (*ids)[pair.id] += pair.lines;
  }
  for (Row& row : i_scan.rows) {
    row.lineNumber = m_blocks.fileStart(row.id.segment) + row.id.line;
    o_active.rows.push_back(std::move(row));
  }
}

bool Scans::isComplete(const Active& i_active) {
  return i_active.next == i_active.blocks.size() ||
         (i_active.limit > 0U && i_active.rows.size() > i_active.limit);
}

void Scans::answer(Active i_active) {
  ScanDone done;
  done.run = m_context.number;
  done.ticket = i_active.ticket;
  done.lineCount = i_active.lineCount;
  putTags(i_active.tags, done);
  done.rows = std::move(i_active.rows);
  if (i_active.limit > 0U && done.rows.size() > i_active.limit) {
    done.rows.resize(i_active.limit);
    done.cut = true;
  }
  m_context.events.publish(std::move(done));
}

void Scans::answerError(const uint64_t i_ticket, base::Error i_error) {
  ScanDone done;
  done.run = m_context.number;
  done.ticket = i_ticket;
  done.error = std::move(i_error);
  m_context.events.publish(std::move(done));
}

uint64_t Scans::ticketOf(const ScanRequest& i_request) {
  return std::visit([](const auto& i_one) { return i_one.ticket; }, i_request);
}

void Scans::putTags(const std::unordered_map<std::string, IdLines>& i_tags,
                    ScanDone& o_done) {
  std::vector<Pair> pairs;
  std::unordered_map<std::string_view, uint64_t> totals;
  for (const auto& [tag, ids] : i_tags) {
    for (const auto& [id, lines] : ids) {
      pairs.push_back({&tag, id, lines});
      totals[tag] += lines;
    }
  }
  std::ranges::sort(pairs, hasMoreLines);
  if (pairs.size() > MAX_PAIRS) {
    pairs.resize(MAX_PAIRS);
    o_done.cut = true;
  }
  // The pairs come with the most lines first, so the IDs of a tag do too.
  std::unordered_map<std::string_view, size_t> places;
  for (const Pair& pair : pairs) {
    const auto [place, isNew] =
        places.try_emplace(*pair.tag, o_done.tags.size());
    if (isNew) {
      o_done.tags.push_back(TagCount{*pair.tag, totals[*pair.tag], {}, {}});
    }
    TagCount& tag = o_done.tags[place->second];
    tag.ids.push_back(pair.id);
    tag.idLines.push_back(pair.lines);
  }
  std::ranges::sort(o_done.tags,
                    [](const TagCount& i_one, const TagCount& i_other) {
                      return std::tie(i_other.lines, i_one.tag) <
                             std::tie(i_one.lines, i_other.tag);
                    });
}

}  // namespace iv::logcat
