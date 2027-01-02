#include "iv/plugin/helper/HelperProcessesUpdate.h"

#include <span>
#include <utility>

#include "iv/mvu/Overloaded.h"

namespace iv::plugin {
namespace {

using Outs = std::vector<HelperProcessesUpdate::Out>;

// Each puts its output in place, so that no variant is moved: GCC 14 warns
// about the alternatives that a moved variant does not hold.
template <class Effect>
void effect(Outs& o_out, Effect&& i_effect) {
  o_out.emplace_back(std::in_place_type<io::Effect>,
                     std::forward<Effect>(i_effect));
}

template <class News>
void tell(Outs& o_out, News&& i_news) {
  o_out.emplace_back(std::in_place_type<HelperProcessesNews>,
                     std::forward<News>(i_news));
}

// Gives what waits to the channel: the bytes, then the end of the input. With
// nothing to write, the app may give the next bytes at once.
void sendInput(const uint32_t i_helper, HelperWork& o_work, Outs& o_out) {
  if (!o_work.input.empty()) {
    const auto bytes = std::as_bytes(std::span(o_work.input));
    effect(o_out, io::Send{i_helper,
                           std::vector<std::byte>(bytes.begin(), bytes.end())});
    o_work.input.clear();
    o_work.writing = true;
  }
  if (o_work.inputEnds) {
    effect(o_out, io::CloseInput{i_helper});
    o_work.inputEnds = false;
  }
  if (!o_work.writing) {
    tell(o_out, HelperSent{i_helper});
  }
}

io::ServeService mirrorsFrom(const std::optional<uint32_t> i_helper) {
  return {std::string(ports::HelperService::MIRROR), i_helper};
}

// Gives the helper to the reactor, once it runs and nothing waits to be
// written to it.
void serveWhenWritten(const uint32_t i_helper, HelperWork& o_work,
                      Outs& o_out) {
  if (!o_work.open || o_work.writing || !o_work.input.empty()) {
    return;
  }
  if (std::exchange(o_work.serveAdb, false)) {
    effect(o_out, io::ServeAdb{i_helper});
  }
  if (std::exchange(o_work.serveMirrors, false)) {
    effect(o_out, mirrorsFrom(i_helper));
  }
}

void onChannel(HelperProcessesState& o_state, ports::IoEvent&& i_event,
               Outs& o_out) {
  const uint32_t helper = std::visit(
      [](const auto& i_one) -> uint32_t { return i_one.channel.local; },
      i_event);
  const auto found = o_state.helpers.find(helper);
  if (found == o_state.helpers.end()) {
    return;  // of a helper that the app closed
  }
  HelperWork& work = found->second;
  std::visit(
      mvu::Overloaded{
          [&](const ports::Opened&) {
            work.open = true;
            tell(o_out, HelperOpened{helper});
            if (!work.input.empty() || work.inputEnds) {
              sendInput(helper, work, o_out);
            }
            serveWhenWritten(helper, work, o_out);
          },
          [&](ports::Received& i_received) {
            if (i_received.sourceStatus) {
              tell(o_out, HelperAdbStatus{helper, i_received.bytes.front() !=
                                                      std::byte{0}});
              return;
            }
            tell(o_out, HelperOutput{helper, i_received.errors,
                                     std::move(i_received.bytes)});
          },
          [&](const ports::Sent&) {
            if (!work.writing) {
              return;
            }
            work.writing = false;
            sendInput(helper, work, o_out);
            serveWhenWritten(helper, work, o_out);
          },
          [&](ports::Closed& i_closed) {
            std::optional<std::string> error;
            if (i_closed.error) {
              error = std::move(i_closed.error->message);
            }
            tell(o_out,
                 HelperEnded{helper, i_closed.exitCode, std::move(error)});
            o_state.helpers.erase(found);
          },
      },
      i_event);
}

}  // namespace

mvu::Step<HelperProcessesState, HelperProcessesUpdate::Out>
HelperProcessesUpdate::apply(State i_state, Msg&& i_msg) {
  Outs out;
  std::visit(mvu::Overloaded{
                 [&](ports::IoEvent& i_event) {
                   onChannel(i_state, std::move(i_event), out);
                 },
                 [&](const io::TimerFired&) {},
                 [&](const HelperUseAdb& i_use) {
                   effect(out, io::UseAdb{i_use.remote});
                 },
                 [&](const HelperServeAdb& i_serve) {
                   const auto found = i_state.helpers.find(i_serve.helper);
                   if (found == i_state.helpers.end()) {
                     return;
                   }
                   found->second.serveAdb = true;
                   serveWhenWritten(i_serve.helper, found->second, out);
                 },
                 [&](const HelperServeMirrors& i_serve) {
                   const auto found = i_state.helpers.find(i_serve.helper);
                   if (found == i_state.helpers.end()) {
                     return;
                   }
                   found->second.serveMirrors = true;
                   serveWhenWritten(i_serve.helper, found->second, out);
                 },
                 [&](const HelperDropMirrors&) {
                   for (auto& [helper, work] : i_state.helpers) {
                     work.serveMirrors = false;
                   }
                   effect(out, mirrorsFrom(std::nullopt));
                 },
                 [&](HelperStart& i_start) {
                   if (!i_state.helpers.try_emplace(i_start.helper).second) {
                     return;
                   }
                   ports::Process process = std::move(i_start.process);
                   process.separateErrors = true;
                   process.ownGroup = true;
                   effect(out, io::Open{i_start.helper, std::move(process)});
                 },
                 [&](HelperWrite& i_write) {
                   const auto found = i_state.helpers.find(i_write.helper);
                   if (found == i_state.helpers.end()) {
                     return;
                   }
                   HelperWork& work = found->second;
                   work.input += i_write.bytes;
                   work.inputEnds = work.inputEnds || i_write.inputEnds;
                   if (work.open && !work.writing) {
                     sendInput(i_write.helper, work, out);
                   }
                 },
                 [&](const HelperFill& i_fill) {
                   if (!i_state.helpers.contains(i_fill.helper)) {
                     return;
                   }
                   if (i_fill.full) {
                     effect(out, io::PauseRead{i_fill.helper});
                   } else {
                     effect(out, io::ResumeRead{i_fill.helper});
                   }
                 },
                 [&](const HelperClose& i_close) {
                   if (i_state.helpers.erase(i_close.helper) > 0U) {
                     effect(out, io::Close{i_close.helper});
                   }
                 },
             },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::plugin
