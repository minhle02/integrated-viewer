#include "CommandSteps.h"

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"

namespace iv::adbdevicejobs {
namespace {

using Hub = AdbDeviceJobsUpdate;

void openShell(adb::StreamState& o_stream, const uint32_t i_base,
               const std::string& i_serial, const std::string& i_command,
               const std::chrono::milliseconds i_limit, JobOuts& o_out) {
  o_stream = adb::StreamUpdate::start({adb::ServiceName::transport(i_serial),
                                       adb::ServiceName::shell(i_command)});
  JobBook::effect(o_out, io::Open{i_base, ports::AdbServer{}});
  JobBook::effect(o_out, io::StartTimer{i_base + 1U, i_limit});
}

void beginCommand(AdbDeviceJobsState& o_state, const uint32_t i_client,
                  JobOuts& o_out) {
  CommandWork& command = o_state.clients.at(i_client).commands.front();
  IV_LOG_INFO("shell on device {}: {}", command.shell.serial,
              command.shell.command);
  command.base = JobBook::take(o_state, JobTag{i_client, JOB_PART_COMMAND, 0U});
  // The time of a command counts from its start: a wait in the queue does
  // not count.
  openShell(command.stream, command.base, command.shell.serial,
            command.shell.command,
            command.shell.reads ? command.shell.time : o_state.times.shellLimit,
            o_out);
}

void endCommand(AdbDeviceJobsState& o_state, const uint32_t i_client,
                const ShellStatus i_status, JobOuts& o_out) {
  JobClient& client = o_state.clients.at(i_client);
  CommandWork& command = client.commands.front();
  JobBook::endWork(o_out, command.base);
  JobBook::give(o_state, command.base);
  if (command.shell.reads) {
    JobBook::tell(
        o_out, JobsShellDone{i_client, ShellDone{command.shell.ticket, i_status,
                                                 i_status == SHELL_STATUS_OK
                                                     ? std::move(command.output)
                                                     : std::string()}});
  } else if (!command.output.empty()) {
    IV_LOG_INFO("shell output: {}", command.output);
  }
  client.commands.pop_front();
  if (!client.commands.empty()) {
    beginCommand(o_state, i_client, o_out);
  }
}

}  // namespace

void CommandSteps::shell(AdbDeviceJobsState& o_state, JobsShell&& i_shell,
                         JobOuts& o_out) {
  const auto found = o_state.clients.find(i_shell.client);
  if (found == o_state.clients.end()) {
    return;
  }
  const uint32_t client = i_shell.client;
  CommandWork command;
  command.shell = std::move(i_shell);
  found->second.commands.push_back(std::move(command));
  if (found->second.commands.size() == 1U) {
    beginCommand(o_state, client, o_out);
  }
}

void CommandSteps::onCommand(AdbDeviceJobsState& o_state,
                             const uint32_t i_client, ports::IoEvent&& i_event,
                             JobOuts& o_out) {
  CommandWork& command = o_state.clients.at(i_client).commands.front();
  if (std::holds_alternative<ports::Opened>(i_event)) {
    JobBook::send(o_out, command.base,
                  adb::StreamUpdate::opened(command.stream).send);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    const bool wasOpen = adb::StreamUpdate::isOpen(command.stream);
    adb::StreamUpdate::closed(command.stream, std::move(closed->error));
    if (!wasOpen) {
      IV_LOG_ERROR(
          "shell command failed to start: {}",
          command.stream.error ? command.stream.error->message : std::string());
    }
    endCommand(o_state, i_client,
               wasOpen && !command.stream.error ? SHELL_STATUS_OK
                                                : SHELL_STATUS_FAILED,
               o_out);
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(command.stream, received->bytes);
  JobBook::send(o_out, command.base, std::move(step.send));
  if (step.ended) {
    IV_LOG_ERROR(
        "shell command failed to start: {}",
        command.stream.error ? command.stream.error->message : std::string());
    endCommand(o_state, i_client, SHELL_STATUS_FAILED, o_out);
    return;
  }
  JobBook::append(command.output, step.data);
  if (command.shell.reads && command.output.size() >= Hub::MOST_ANSWER) {
    command.output.resize(Hub::MOST_ANSWER);  // the rest is not wanted
    endCommand(o_state, i_client, SHELL_STATUS_OK, o_out);
  }
}

void CommandSteps::commandTimedOut(AdbDeviceJobsState& o_state,
                                   const uint32_t i_client, JobOuts& o_out) {
  const CommandWork& command = o_state.clients.at(i_client).commands.front();
  IV_LOG_ERROR("shell command did not end in time: {}", command.shell.command);
  endCommand(o_state, i_client, SHELL_STATUS_TIMEOUT, o_out);
}

void CommandSteps::drop(AdbDeviceJobsState& o_state, const uint32_t i_client,
                        JobOuts& o_out) {
  JobClient& client = o_state.clients.at(i_client);
  if (!client.commands.empty() && client.commands.front().base != 0U) {
    JobBook::endWork(o_out, client.commands.front().base);
    JobBook::give(o_state, client.commands.front().base);
  }
  client.commands.clear();
}

}  // namespace iv::adbdevicejobs
