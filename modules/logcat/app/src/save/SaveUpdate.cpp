#include "iv/logcat/app/save/SaveUpdate.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/PathText.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<SaveOut>;

// What the file starts as: the name of the one file, or a name for several.
std::string suggestedNameOf(const VolumeFiles& i_files) {
  if (i_files.paths.size() == 1U && i_files.paths.front().has_filename()) {
    return base::PathText::utf8(i_files.paths.front().filename());
  }
  return "combined.log";
}

// Has the files written to the destination.
void write(VolumeFiles i_files, std::filesystem::path i_destination,
           SaveState& o_state, Outs& o_out) {
  o_out.emplace_back(SaveWriteWanted{i_files, i_destination});
  o_state.phase =
      SaveWriting{std::move(i_files), std::move(i_destination), {}, {}};
}

// One function for each message. A message without one stops the build.

void on(const SaveStarted& i_msg, SaveState& o_state, Outs&) {
  o_state.volumes = i_msg.volumes;
}

void on(const SavePressed& i_msg, SaveState& o_state, Outs& o_out) {
  const SaveKind kind = SaveUpdate::kindOf(o_state, i_msg.files.volume);
  if (kind == SAVE_KIND_NONE || SaveUpdate::isBusy(o_state) ||
      i_msg.files.paths.empty()) {
    return;
  }
  const std::string name = suggestedNameOf(i_msg.files);
  if (kind == SAVE_KIND_FILE) {
    o_state.phase = SaveChoosing{i_msg.files};
    o_out.emplace_back(SaveChooseWanted{name});
  } else {
    // A download has no destination to ask for, only a name.
    write(i_msg.files, std::u8string(name.begin(), name.end()), o_state, o_out);
  }
}

void on(const SaveDestinationChosen& i_msg, SaveState& o_state, Outs& o_out) {
  const auto* const choosing = std::get_if<SaveChoosing>(&o_state.phase);
  if (choosing == nullptr) {
    return;
  }
  if (!i_msg.destination) {
    o_state.phase = SaveIdle{};  // given up
    return;
  }
  // Copied: the choosing phase goes as the writing one takes its place.
  const VolumeFiles files = choosing->files;
  write(files, *i_msg.destination, o_state, o_out);
}

void on(const SaveFinished& i_msg, SaveState& o_state, Outs&) {
  const auto* const writing = std::get_if<SaveWriting>(&o_state.phase);
  if (writing == nullptr) {
    return;
  }
  if (i_msg.written) {
    o_state.phase = SaveSaved{*i_msg.written, writing->destination};
  } else {
    o_state.phase = SaveFailed{i_msg.written.error()};
  }
}

void on(const SaveSourcePressed& i_msg, SaveState& o_state, Outs& o_out) {
  if (!SaveUpdate::isBusy(o_state) && !i_msg.files.files.empty()) {
    o_state.phase = SaveWriting{.source = i_msg.files.source};
    o_out.emplace_back(SaveSourceWanted{i_msg.files});
  }
}

void on(const SourceSaveChanged& i_msg, SaveState& o_state, Outs&) {
  auto* const writing = std::get_if<SaveWriting>(&o_state.phase);
  if (writing == nullptr) {
    return;
  }
  std::visit(mvu::Overloaded{
                 [writing](const SourceSaving& i_saving) {
                   writing->done = i_saving.done;
                 },
                 [&o_state](const SourceSaved& i_saved) {
                   o_state.phase =
                       SaveSaved{0U, base::PathText::fromUtf8(i_saved.name)};
                 },
                 [&o_state](const SourceNotSaved& i_failed) {
                   o_state.phase = SaveFailed{i_failed.why};
                 },
                 [&o_state](const SourceSaveCancelled&) {
                   o_state.phase = SaveIdle{};
                 },
             },
             i_msg.to);
}

void on(const SaveDismissed&, SaveState& o_state, Outs&) {
  if (!SaveUpdate::isBusy(o_state)) {
    o_state.phase = SaveIdle{};
  }
}

}  // namespace

bool SaveUpdate::isBusy(const SaveState& i_state) {
  return std::holds_alternative<SaveChoosing>(i_state.phase) ||
         std::holds_alternative<SaveWriting>(i_state.phase);
}

bool SaveUpdate::isSaving(const SaveState& i_state, const uint64_t i_source) {
  const auto* const writing = std::get_if<SaveWriting>(&i_state.phase);
  return writing != nullptr && writing->source == i_source;
}

SaveKind SaveUpdate::kindOf(const SaveState& i_state,
                            const ports::VolumeId i_volume) {
  const auto found =
      std::ranges::find(i_state.volumes, i_volume, &VolumeSpec::id);
  return found == i_state.volumes.end() ? SAVE_KIND_NONE : found->save;
}

bool SaveUpdate::savesAny(const SaveState& i_state) {
  return std::ranges::any_of(i_state.volumes, [](const VolumeSpec& i_volume) {
    return i_volume.save != SAVE_KIND_NONE;
  });
}

mvu::Step<SaveState, SaveOut> SaveUpdate::apply(SaveState i_state,
                                                const SaveMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
