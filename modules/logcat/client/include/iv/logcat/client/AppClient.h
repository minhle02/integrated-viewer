#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/bridge/RemoteStreamer.h"
#include "iv/bridge/RpcBridge.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/FileDialogs.h"
#include "iv/logcat/app/Host.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/client/ClientPort.h"
#include "iv/logcat/client/StateWriter.h"
#include "iv/logcat/client/TableControl.h"
#include "iv/mvu/Runtime.h"
#include "iv/ports/ByteLink.h"

namespace iv::kvstorage {
class Store;
}  // namespace iv::kvstorage

namespace iv::logcat {

struct ClientSettings {
  bool streams = false;  // whether the program streams from devices
  // Where the app keeps the settings of the user, if anywhere. It must outlive
  // the client.
  kvstorage::Store* store = nullptr;
};

// The app, for a UI that only draws and takes input. Intents come in as bytes,
// and the state goes out as bytes, a section at a time and only when it has
// changed. The engine is at the other end of the port's connection.
//
// It has no thread and never waits. Every call is made on one thread.
class AppClient final : private Host, private FileDialogs {
 public:
  // i_port must outlive this object. It is asked for a pump at once.
  AppClient(ClientPort& i_port, const ClientSettings& i_settings);
  AppClient(const AppClient&) = delete;
  AppClient& operator=(const AppClient&) = delete;
  AppClient(AppClient&&) = delete;
  AppClient& operator=(AppClient&&) = delete;
  ~AppClient() override;

  // An Intent of view.fbs. It is carried out, and the state it changes is sent,
  // before this returns: or, from within ClientPort::state, by the pump under
  // way.
  void intent(std::span<const std::byte> i_intent);

  // A message of the program.
  void received(const FrameKind i_kind, std::span<const std::byte> i_message);

  // The program is gone.
  void closed(const std::string& i_why);

  // Takes in what has come, and sends what has changed.
  void pump();

 private:
  // A link to the program, whose messages are of one kind.
  class Link final : public ports::ByteLink {
   public:
    Link(ClientPort& i_port, const FrameKind i_kind)
        : m_port(i_port), m_kind(i_kind) {}
    void send(std::span<const std::byte> i_message) override {
      m_port.toProgram(m_kind, i_message);
    }

   private:
    ClientPort& m_port;
    FrameKind m_kind;
  };

  void chooseFiles(FilesDone i_done) override;
  void setClipboard(const std::string& i_text) override;
  void chooseFolder(FolderDone i_done) override;
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override;

  void addVolumes();
  std::vector<std::reference_wrapper<mvu::Source<AppMsg>>> sources();
  const RowListState& rowsOf(const Panel i_panel) const;
  void dispatchRows(const Panel i_panel, RowListMsg i_msg);
  void apply(std::span<const std::byte> i_intent);
  void settleTables();
  void sendState();

  ClientPort& m_port;
  Link m_engineLink;
  Link m_streamLink;
  bridge::RpcBridge m_engine;
  std::unique_ptr<bridge::RemoteStreamer> m_streamer;  // if there are streams
  Volumes m_volumes;  // filled before anything is asked of them
  LogcatEffects m_effects;
  EngineSource m_engineSource;
  std::optional<StreamSource> m_streamSource;
  mvu::Runtime<AppUpdate> m_runtime;
  std::array<TableControl, PANEL_MAX> m_tables;
  StateWriter m_writer;
  // What was sent of each section, so that only changes are sent.
  std::array<std::vector<std::byte>, SECTION_KIND_MAX> m_sent;
  std::deque<std::vector<std::byte>> m_intents;  // not carried out yet
  bool m_pumping = false;
};

}  // namespace iv::logcat
