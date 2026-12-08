#include "iv/logcat/app/save/SaveUpdate.h"

#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/PathText.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<SaveOut>;

// What the file starts as: the name of the one file, or a name for several.
std::string suggestedNameOf(const std::vector<std::filesystem::path>& i_files) {
  if (i_files.size() == 1U && i_files.front().has_filename()) {
    return base::PathText::utf8(i_files.front().filename());
  }
  return "combined.log";
}

// One function for each message. A message without one stops the build.

void on(const SaveAvailable& i_msg, SaveState& o_state, Outs&) {
  o_state.available = i_msg.available;
}

void on(const SavePressed& i_msg, SaveState& o_state, Outs& o_out) {
  if (!o_state.available || SaveUpdate::isBusy(o_state) ||
      i_msg.sources.empty()) {
    return;
  }
  o_state.phase = SaveChoosing{i_msg.sources};
  o_out.emplace_back(SaveChooseWanted{suggestedNameOf(i_msg.sources)});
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
  SaveWriting writing{choosing->sources, *i_msg.destination};
  o_out.emplace_back(SaveWriteWanted{writing.sources, writing.destination});
  o_state.phase = std::move(writing);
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

mvu::Step<SaveState, SaveOut> SaveUpdate::apply(SaveState i_state,
                                                const SaveMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
