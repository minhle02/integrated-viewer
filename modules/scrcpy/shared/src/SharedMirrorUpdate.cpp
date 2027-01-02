#include "iv/scrcpy/shared/SharedMirrorUpdate.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"
#include "iv/scrcpy/core/SpsReader.h"
#include "iv/scrcpy/mirror/DecodeTask.h"
#include "iv/scrcpy/shared/HelperMessages.h"

namespace iv::scrcpy {
namespace {

using Outs = std::vector<SharedMirrorUpdate::Out>;

constexpr const char* BAD_MESSAGE =
    "the helper of the mirror source sent a message that is not expected";

// Each puts its output in place, so that no variant is moved: GCC 14 warns
// about the alternatives that a moved variant does not hold.
template <class Effect>
void effect(Outs& o_out, Effect&& i_effect) {
  o_out.emplace_back(std::in_place_type<io::Effect>,
                     std::forward<Effect>(i_effect));
}

template <class News>
void tell(Outs& o_out, News&& i_news) {
  o_out.emplace_back(std::in_place_type<MirrorEvent>,
                     std::forward<News>(i_news));
}

base::Error ioError(std::string i_message) {
  return {base::ERROR_CODE_IO, std::move(i_message)};
}

// Opens the channel of a piece of work, and starts its limit.
SharedWork begin(SharedMirrorState& o_state,
                 const std::chrono::milliseconds i_limit, Outs& o_out) {
  const SharedWork work{
      .number = o_state.nextNumber, .opened = false, .lastTry = {}};
  o_state.nextNumber += SharedMirrorUpdate::WORK_NUMBERS;
  effect(o_out, io::Open{work.number, ports::MirrorHelper{}});
  effect(o_out, io::StartTimer{work.number, i_limit});
  return work;
}

void close(const SharedWork& i_work, Outs& o_out) {
  effect(o_out, io::Close{i_work.number});
  effect(o_out, io::CancelTimer{i_work.number});
  effect(o_out, io::CancelTimer{i_work.number + 1U});
}

// There is no helper now. The plugin may still connect, so it is tried again.
void tryLater(const SharedMirrorState& i_state, SharedWork& o_work,
              const std::optional<base::Error>& i_why, Outs& o_out) {
  o_work.lastTry = i_why ? i_why->message : std::string();
  effect(o_out, io::StartTimer{o_work.number + 1U, i_state.limits.retryPause});
}

// Why the limit of a piece of work is over.
std::string lateReason(const SharedWork& i_work, const std::string& i_what) {
  return i_work.opened || i_work.lastTry.empty() ? i_what : i_work.lastTry;
}

void leaseDecoder(SharedMirrorState& o_state, Outs& o_out) {
  std::optional<DecodeWork> work = o_state.video.lease();
  if (!work) {
    return;
  }
  const uint32_t run = work->run;
  effect(
      o_out,
      io::Submit{io::EXECUTOR_ROLE_CPU,
                 std::make_unique<DecodeTask<SharedMirrorMsg, SharedDecoded>>(
                     o_state.self, SharedDecoded{run, {}}, std::move(*work))});
}

// Ends the run, with Stopped as its last news.
void endRun(SharedMirrorState& o_state, std::optional<base::Error> i_error,
            Outs& o_out) {
  if (!o_state.run) {
    return;
  }
  close(o_state.run->work, o_out);
  const uint64_t ticket = o_state.run->request.ticket;
  if (i_error) {
    IV_LOG_WARNING("the shared mirror of device {} ended: {}",
                   o_state.run->request.serial, i_error->message);
  }
  o_state.run.reset();
  o_state.video.end();
  leaseDecoder(o_state, o_out);
  tell(o_out, Stopped{ticket, std::move(i_error)});
}

void failRun(SharedMirrorState& o_state, std::string i_reason, Outs& o_out) {
  endRun(o_state, ioError(std::move(i_reason)), o_out);
}

void endListing(SharedMirrorState& o_state, std::vector<Display> i_displays,
                std::optional<base::Error> i_error, Outs& o_out) {
  if (!o_state.listing) {
    return;
  }
  close(o_state.listing->work, o_out);
  const uint64_t ticket = o_state.listing->ticket;
  if (i_error) {
    IV_LOG_WARNING("the displays are not known: {}", i_error->message);
  }
  o_state.listing.reset();
  // The app takes the first one by default.
  std::ranges::stable_partition(i_displays, &Display::isBuiltIn);
  tell(o_out,
       DisplaysListed{ticket, std::move(i_displays), std::move(i_error)});
}

void onPacket(SharedMirrorState& o_state, HelperPacket&& i_packet,
              Outs& o_out) {
  SharedRun& run = *o_state.run;
  if (!run.started) {
    failRun(o_state, "the shared mirror sent video before its size", o_out);
    return;
  }
  if (i_packet.isKeyFrame) {
    if (auto sps = SpsReader::read(i_packet.bytes)) {
      run.codec = std::move(sps->codec);
    } else if (run.codec.empty()) {
      failRun(o_state, "the first key frame of the shared mirror has no SPS",
              o_out);
      return;
    }
  }
  o_state.video.push({.bytes = std::move(i_packet.bytes),
                      .pts = i_packet.pts,
                      .isKeyFrame = i_packet.isKeyFrame,
                      .codec = run.codec,
                      .width = run.width,
                      .height = run.height});
  if (!o_state.video.trim()) {
    effect(o_out, io::Send{run.work.number, HelperMessages::requestKeyFrame()});
  }
  leaseDecoder(o_state, o_out);
}

void onRunMessage(SharedMirrorState& o_state, HelperMessage&& i_message,
                  Outs& o_out) {
  SharedRun& run = *o_state.run;
  const auto hasSize = [&](const uint32_t i_width, const uint32_t i_height) {
    if (i_width == 0U || i_height == 0U) {
      failRun(o_state, "the shared mirror gave no video size", o_out);
      return false;
    }
    run.width = i_width;
    run.height = i_height;
    return true;
  };
  std::visit(
      mvu::Overloaded{
          [&](HelperStarted& i_started) {
            if (run.started || !hasSize(i_started.width, i_started.height)) {
              return;
            }
            run.started = true;
            effect(o_out, io::CancelTimer{run.work.number});
            tell(o_out,
                 Started{run.request.ticket, std::move(i_started.deviceName),
                         run.width, run.height});
          },
          [&](const HelperSized& i_sized) {
            if (run.started && hasSize(i_sized.width, i_sized.height)) {
              tell(o_out,
                   VideoSized{run.request.ticket, run.width, run.height});
            }
          },
          [&](HelperPacket& i_packet) {
            onPacket(o_state, std::move(i_packet), o_out);
          },
          [&](HelperFailed& i_failed) {
            failRun(o_state, std::move(i_failed.reason), o_out);
          },
          [&](const HelperDisplays&) { failRun(o_state, BAD_MESSAGE, o_out); },
      },
      i_message);
}

void onRun(SharedMirrorState& o_state, ports::IoEvent&& i_event, Outs& o_out) {
  SharedRun& run = *o_state.run;
  std::visit(
      mvu::Overloaded{
          [&](const ports::Opened&) {
            run.work.opened = true;
            effect(o_out,
                   io::Send{run.work.number,
                            HelperMessages::openMirror(run.request.serial,
                                                       run.request.displayId)});
          },
          [&](const ports::Received& i_received) {
            auto message = HelperMessages::read(i_received.bytes);
            if (!message) {
              failRun(o_state, BAD_MESSAGE, o_out);
              return;
            }
            onRunMessage(o_state, std::move(*message), o_out);
          },
          [&](const ports::Sent&) {},
          [&](ports::Closed& i_closed) {
            if (!run.work.opened) {
              tryLater(o_state, run.work, i_closed.error, o_out);
              return;
            }
            endRun(o_state,
                   i_closed.error
                       ? std::move(i_closed.error)
                       : std::optional(ioError("the shared mirror ended")),
                   o_out);
          },
      },
      i_event);
}

void onListing(SharedMirrorState& o_state, ports::IoEvent&& i_event,
               Outs& o_out) {
  SharedListing& listing = *o_state.listing;
  std::visit(
      mvu::Overloaded{
          [&](const ports::Opened&) {
            listing.work.opened = true;
            effect(o_out,
                   io::Send{listing.work.number,
                            HelperMessages::listDisplays(listing.serial)});
          },
          [&](const ports::Received& i_received) {
            auto message = HelperMessages::read(i_received.bytes);
            if (message && std::holds_alternative<HelperDisplays>(*message)) {
              endListing(o_state,
                         std::move(std::get<HelperDisplays>(*message).displays),
                         std::nullopt, o_out);
            } else if (message &&
                       std::holds_alternative<HelperFailed>(*message)) {
              endListing(
                  o_state, {},
                  ioError(std::move(std::get<HelperFailed>(*message).reason)),
                  o_out);
            } else {
              endListing(o_state, {}, ioError(BAD_MESSAGE), o_out);
            }
          },
          [&](const ports::Sent&) {},
          [&](ports::Closed& i_closed) {
            if (!listing.work.opened) {
              tryLater(o_state, listing.work, i_closed.error, o_out);
              return;
            }
            endListing(o_state, {},
                       i_closed.error
                           ? std::move(i_closed.error)
                           : std::optional(ioError("the connection ended")),
                       o_out);
          },
      },
      i_event);
}

bool isOf(const SharedWork& i_work, const uint32_t i_number) {
  return i_number >= i_work.number &&
         i_number < i_work.number + SharedMirrorUpdate::WORK_NUMBERS;
}

void onTimer(SharedMirrorState& o_state, const uint32_t i_timer, Outs& o_out) {
  const auto retry = [&o_out](const SharedWork& i_work) {
    effect(o_out, io::Open{i_work.number, ports::MirrorHelper{}});
  };
  if (o_state.run && isOf(o_state.run->work, i_timer)) {
    const SharedWork& work = o_state.run->work;
    if (i_timer != work.number) {
      retry(work);
    } else if (!o_state.run->started) {
      failRun(o_state,
              lateReason(work, "the shared mirror did not start in time"),
              o_out);
    }
  } else if (o_state.listing && isOf(o_state.listing->work, i_timer)) {
    const SharedWork& work = o_state.listing->work;
    if (i_timer != work.number) {
      retry(work);
    } else {
      endListing(
          o_state, {},
          ioError(lateReason(work, "the displays were not listed in time")),
          o_out);
    }
  }
}

void onChannel(SharedMirrorState& o_state, ports::IoEvent&& i_event,
               Outs& o_out) {
  const uint32_t number = std::visit(
      [](const auto& i_one) -> uint32_t { return i_one.channel.local; },
      i_event);
  if (o_state.run && o_state.run->work.number == number) {
    onRun(o_state, std::move(i_event), o_out);
  } else if (o_state.listing && o_state.listing->work.number == number) {
    onListing(o_state, std::move(i_event), o_out);
  }
}

void start(SharedMirrorState& o_state, MirrorRequest&& i_request, Outs& o_out) {
  endRun(o_state, std::nullopt, o_out);
  if (!o_state.video.hasDecoder()) {
    tell(o_out,
         Stopped{i_request.ticket, ioError("the video decoder is missing")});
    return;
  }
  tell(o_out, PhaseChanged{i_request.ticket, MIRROR_STEP_JOINING});
  SharedRun run;
  run.work = begin(o_state, o_state.limits.start, o_out);
  run.request = std::move(i_request);
  o_state.video.begin(run.work.number);
  o_state.run = std::move(run);
}

void list(SharedMirrorState& o_state, SharedListDisplays&& i_list,
          Outs& o_out) {
  if (o_state.listing) {
    close(o_state.listing->work, o_out);  // the newer one takes its place
  }
  o_state.listing =
      SharedListing{.work = begin(o_state, o_state.limits.list, o_out),
                    .serial = std::move(i_list.serial),
                    .ticket = i_list.ticket};
}

}  // namespace

SharedMirrorState SharedMirrorUpdate::initial(
    io::Reply<Msg> i_self, ports::VideoSink* const i_decoder,
    const SharedMirrorLimits& i_limits) {
  SharedMirrorState state;
  state.self = std::move(i_self);
  state.limits = i_limits;
  state.video = DecodeQueue(i_decoder);
  return state;
}

mvu::Step<SharedMirrorState, SharedMirrorUpdate::Out> SharedMirrorUpdate::apply(
    State i_state, Msg&& i_msg) {
  Outs out;
  std::visit(
      mvu::Overloaded{
          [&](ports::IoEvent& i_event) {
            onChannel(i_state, std::move(i_event), out);
          },
          [&](const io::TimerFired& i_fired) {
            onTimer(i_state, i_fired.timer, out);
          },
          [&](SharedStart& i_start) {
            start(i_state, std::move(i_start.request), out);
          },
          // The inputs sent before are on their way: the helper reads in order.
          [&](const SharedStop&) { endRun(i_state, std::nullopt, out); },
          [&](const SharedControl& i_control) {
            if (i_state.run && i_state.run->started) {
              effect(out, io::Send{i_state.run->work.number,
                                   HelperMessages::input(i_control.message)});
            }
          },
          [&](SharedListDisplays& i_list) {
            list(i_state, std::move(i_list), out);
          },
          [&](SharedDecoded& i_decoded) {
            i_state.video.returned();
            if (i_decoded.error && i_state.video.isNow(i_decoded.run)) {
              endRun(i_state, std::move(i_decoded.error), out);
              return;
            }
            leaseDecoder(i_state, out);
          },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::scrcpy
