#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "iv/logcat/client/ClientPort.h"

namespace iv::webview {

// The client's port as the JavaScript around the module has it: every call goes
// to Module.ivPort of this instance of the module (see WasmPort.js). What
// JavaScript answers later comes back with the number it was asked under.
class WasmPort final : public logcat::ClientPort {
 public:
  void state(std::span<const std::byte> i_state) override;
  void toProgram(const logcat::FrameKind i_kind,
                 std::span<const std::byte> i_message) override;
  void schedulePump() override;
  void chooseFiles(FilesChosen i_done) override;
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override;
  void copyFile(const std::filesystem::path& i_source,
                const std::filesystem::path& i_destination,
                FileCopied i_done) override;
  void setClipboard(const std::string& i_text) override;

  // Tells the page to keep the text of a settings section, or to drop the
  // section if i_text is none. Not a call of the client's port: the settings
  // are not the client's.
  static void setting(std::string_view i_section,
                      const std::optional<std::string_view>& i_text);

  // The answers. One for a number that was not asked, or was answered, is
  // dropped.
  void filesChosen(const uint32_t i_request,
                   const std::vector<std::filesystem::path>& i_paths);
  void fileNamed(const uint32_t i_request,
                 const std::optional<std::filesystem::path>& i_path);
  void fileCopied(const uint32_t i_request,
                  const std::expected<uint64_t, base::Error>& i_result);

 private:
  template <class Done>
  using Waiting = std::unordered_map<uint32_t, Done>;

  uint32_t m_lastRequest = 0U;
  Waiting<FilesChosen> m_choosing;
  Waiting<FileNamed> m_naming;
  Waiting<FileCopied> m_copying;
};

}  // namespace iv::webview
