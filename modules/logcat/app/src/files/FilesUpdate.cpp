#include "iv/logcat/app/files/FilesUpdate.h"

#include <algorithm>
#include <filesystem>
#include <utility>
#include <variant>
#include <vector>

namespace iv::logcat {
namespace {

using Outs = std::vector<FilesOut>;

// Forgets how the last load went.
void clearLoad(FilesState& o_state) {
  o_state.checking.reset();
  o_state.progress.reset();
  o_state.problems.clear();
}

// Loads the files, in this order.
void load(std::vector<ports::FileRef> i_files, FilesState& o_state,
          Outs& o_out) {
  o_state.open = std::move(i_files);
  o_state.ordering.reset();
  o_state.phase = FilesLoading{};
  clearLoad(o_state);
  // The engine checks the caches first.
  o_state.checking = FilesCheck{0U, static_cast<uint32_t>(o_state.open.size())};
  o_out.emplace_back(FilesOpenWanted{o_state.open});
}

// One function for each message. A message without one stops the build.

void on(const FilesBrowsePressed&, FilesState&, Outs& o_out) {
  o_out.emplace_back(FilesBrowseWanted{});
}

// By name and not by folder. Names are compared as written, so "log10" comes
// before "log2".
void on(const FilesChosen& i_msg, FilesState& o_state, Outs&) {
  if (i_msg.files.empty()) {
    return;
  }
  std::vector<ports::FileRef> sorted = i_msg.files;
  std::ranges::sort(
      sorted, [](const ports::FileRef& i_left, const ports::FileRef& i_right) {
        return std::pair(i_left.path.filename(), i_left) <
               std::pair(i_right.path.filename(), i_right);
      });
  o_state.ordering = std::move(sorted);
}

void on(const FilesArrangePressed&, FilesState& o_state, Outs&) {
  if (!o_state.ordering && !o_state.open.empty()) {
    o_state.ordering = o_state.open;
  }
}

void on(const FilesMoved& i_msg, FilesState& o_state, Outs&) {
  if (!o_state.ordering || i_msg.index >= o_state.ordering->size()) {
    return;
  }
  std::vector<ports::FileRef>& paths = *o_state.ordering;
  if (i_msg.step == FILE_STEP_UP && i_msg.index > 0U) {
    std::swap(paths[i_msg.index], paths[i_msg.index - 1U]);
  } else if (i_msg.step == FILE_STEP_DOWN && i_msg.index + 1U < paths.size()) {
    std::swap(paths[i_msg.index], paths[i_msg.index + 1U]);
  }
}

void on(const FilesRemoved& i_msg, FilesState& o_state, Outs&) {
  if (!o_state.ordering || i_msg.index >= o_state.ordering->size()) {
    return;
  }
  o_state.ordering->erase(o_state.ordering->begin() +
                          static_cast<std::ptrdiff_t>(i_msg.index));
  if (o_state.ordering->empty()) {
    o_state.ordering.reset();
  }
}

void on(const FilesOpenPressed&, FilesState& o_state, Outs& o_out) {
  if (o_state.ordering) {
    load(std::move(*o_state.ordering), o_state, o_out);
  }
}

void on(const FilesGiven& i_msg, FilesState& o_state, Outs& o_out) {
  if (!i_msg.files.empty()) {
    load(i_msg.files, o_state, o_out);
  }
}

void on(const FilesCancelPressed&, FilesState& o_state, Outs&) {
  o_state.ordering.reset();
}

void on(const FilesClosePressed&, FilesState& o_state, Outs& o_out) {
  if (o_state.open.empty()) {
    return;
  }
  o_state.open.clear();
  o_state.ordering.reset();
  o_state.phase = FilesClosed{};
  clearLoad(o_state);
  o_out.emplace_back(FilesCloseWanted{});
}

// Nothing is asked of the engine: starting the stream closes them there.
void on(const FilesReplaced&, FilesState& o_state, Outs&) {
  o_state.open.clear();
  o_state.ordering.reset();
  o_state.phase = FilesClosed{};
  clearLoad(o_state);
}

void on(const FilesCheckProgressed& i_msg, FilesState& o_state, Outs&) {
  if (o_state.checking) {
    o_state.checking =
        FilesCheck{i_msg.checking.fileIndex, i_msg.checking.fileCount};
  }
}

void on(const FilesChecked&, FilesState& o_state, Outs&) {
  o_state.checking.reset();
}

// The load has begun, so the check is over.
void on(const FilesProgressed& i_msg, FilesState& o_state, Outs&) {
  if (std::holds_alternative<FilesLoading>(o_state.phase)) {
    o_state.checking.reset();
    o_state.progress = i_msg.progress;
  }
}

void on(const FilesFinished&, FilesState& o_state, Outs&) {
  if (std::holds_alternative<FilesLoading>(o_state.phase)) {
    o_state.checking.reset();
    o_state.phase = FilesLoaded{};
  }
}

// Also after the load: reading rows can find that a file is gone.
void on(const FilesErrored& i_msg, FilesState& o_state, Outs&) {
  if (std::holds_alternative<FilesClosed>(o_state.phase)) {
    return;
  }
  if (!i_msg.file) {
    o_state.checking.reset();
    o_state.phase = FilesFailed{i_msg.error};
  } else if (!std::ranges::contains(o_state.problems, *i_msg.file,
                                    &FileProblem::file)) {
    o_state.problems.push_back({*i_msg.file, i_msg.error});
  }
}

}  // namespace

mvu::Step<FilesState, FilesOut> FilesUpdate::apply(FilesState i_state,
                                                   const FilesMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
