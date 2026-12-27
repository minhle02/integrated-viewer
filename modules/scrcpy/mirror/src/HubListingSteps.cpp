#include "HubListingSteps.h"

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/ServiceName.h"
#include "iv/scrcpy/core/DisplayList.h"
#include "iv/scrcpy/core/ServerArgs.h"

namespace iv::scrcpy {
namespace {

base::Error ioError(std::string i_message) {
  return {base::ERROR_CODE_IO, std::move(i_message)};
}

void openShell(adb::StreamState& o_stream, const uint32_t i_base,
               const std::string& i_serial, const std::string& i_command,
               const std::chrono::milliseconds i_limit, HubOuts& o_out) {
  o_stream = adb::StreamUpdate::start({adb::ServiceName::transport(i_serial),
                                       adb::ServiceName::shell(i_command)});
  HubBook::effect(o_out, io::Open{i_base, ports::AdbServer{}});
  HubBook::effect(o_out, io::StartTimer{i_base + 1U, i_limit});
}

void endListing(MirrorHubState& o_state, const uint32_t i_mirror,
                std::vector<Display> i_displays,
                std::optional<base::Error> i_error, HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (!mirror.listing) {
    return;
  }
  const HubListing& listing = *mirror.listing;
  HubBook::endWork(o_out, listing.base);
  HubBook::give(o_state, HUB_PART_LISTING, listing.base);
  DisplaysListed listed;
  listed.ticket = listing.ticket;
  listed.displays = std::move(i_displays);
  listed.error = std::move(i_error);
  mirror.listing.reset();
  HubBook::event(o_out, i_mirror, std::move(listed));
}

// The list ended: what came is read.
void readListing(MirrorHubState& o_state, const uint32_t i_mirror,
                 HubOuts& o_out) {
  const std::optional<HubListing>& slot = o_state.mirrors.at(i_mirror).listing;
  if (!slot) {
    return;
  }
  const HubListing& listing = *slot;
  std::vector<Display> displays = DisplayList::parse(listing.text);
  if (displays.empty()) {
    endListing(o_state, i_mirror, {}, ioError("the device lists no displays"),
               o_out);
    return;
  }
  endListing(o_state, i_mirror, std::move(displays), std::nullopt, o_out);
}

}  // namespace

void HubListingSteps::list(MirrorHubState& o_state, HubListDisplays&& i_list,
                           HubOuts& o_out) {
  const auto found = o_state.mirrors.find(i_list.mirror);
  if (found == o_state.mirrors.end()) {
    return;
  }
  if (found->second.listing) {
    endListing(o_state, i_list.mirror, {}, ioError("the listing was cancelled"),
               o_out);
  }
  HubListing listing;
  listing.base =
      HubBook::take(o_state, HubTag{i_list.mirror, HUB_PART_LISTING});
  listing.ticket = i_list.ticket;
  openShell(listing.stream, listing.base, i_list.serial,
            ServerArgs::listDisplays(), o_state.times.listLimit, o_out);
  o_state.mirrors.at(i_list.mirror).listing = std::move(listing);
}

void HubListingSteps::onListing(MirrorHubState& o_state,
                                const uint32_t i_mirror,
                                ports::IoEvent&& i_event, HubOuts& o_out) {
  std::optional<HubListing>& slot = o_state.mirrors.at(i_mirror).listing;
  if (!slot) {
    return;
  }
  HubListing& listing = *slot;
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, listing.base,
                  adb::StreamUpdate::opened(listing.stream).send);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    const bool wasOpen = adb::StreamUpdate::isOpen(listing.stream);
    adb::StreamUpdate::closed(listing.stream, std::move(closed->error));
    if (wasOpen) {
      readListing(o_state, i_mirror, o_out);
    } else {
      endListing(o_state, i_mirror, {}, listing.stream.error, o_out);
    }
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(listing.stream, received->bytes);
  HubBook::send(o_out, listing.base, std::move(step.send));
  if (step.ended) {
    endListing(o_state, i_mirror, {}, listing.stream.error, o_out);
    return;
  }
  HubBook::append(listing.text, step.data);
}

void HubListingSteps::timedOut(MirrorHubState& o_state, const uint32_t i_mirror,
                               HubOuts& o_out) {
  endListing(o_state, i_mirror, {},
             ioError("the device did not list its displays in time"), o_out);
}

void HubListingSteps::drop(MirrorHubState& o_state, const uint32_t i_mirror,
                           HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (mirror.listing) {
    HubBook::endWork(o_out, mirror.listing->base);
    HubBook::give(o_state, HUB_PART_LISTING, mirror.listing->base);
    mirror.listing.reset();
  }
}

}  // namespace iv::scrcpy
