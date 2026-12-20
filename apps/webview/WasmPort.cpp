#include "WasmPort.h"

#include <utility>

#include "iv/base/PathText.h"

// What WasmPort.js gives. Text and bytes are read before the call returns.
extern "C" {
void ivPortState(const std::byte* i_bytes, size_t i_size);
void ivPortToProgram(uint32_t i_kind, const std::byte* i_bytes, size_t i_size);
void ivPortSchedulePump();
void ivPortChooseFiles(uint32_t i_request);
void ivPortChooseSaveFile(uint32_t i_request, const char* i_suggestedName);
void ivPortCopyFile(uint32_t i_request, const char* i_source,
                    const char* i_destination);
void ivPortSetClipboard(const char* i_text, size_t i_size);
// i_text is null for a section that is gone.
void ivPortSetting(const char* i_section, const char* i_text, size_t i_size);
}

namespace iv::webview {
namespace {

// What waits under this number, which then waits no longer. Empty if none does.
template <class Done>
Done take(std::unordered_map<uint32_t, Done>& o_waiting,
          const uint32_t i_request) {
  const auto found = o_waiting.find(i_request);
  if (found == o_waiting.end()) {
    return {};
  }
  Done done = std::move(found->second);
  o_waiting.erase(found);
  return done;
}

}  // namespace

void WasmPort::state(const std::span<const std::byte> i_state) {
  ivPortState(i_state.data(), i_state.size());
}

void WasmPort::toProgram(const logcat::FrameKind i_kind,
                         const std::span<const std::byte> i_message) {
  ivPortToProgram(i_kind, i_message.data(), i_message.size());
}

void WasmPort::schedulePump() { ivPortSchedulePump(); }

void WasmPort::chooseFiles(FilesChosen i_done) {
  m_choosing.emplace(++m_lastRequest, std::move(i_done));
  ivPortChooseFiles(m_lastRequest);
}

void WasmPort::chooseSaveFile(const std::string& i_suggestedName,
                              FileNamed i_done) {
  m_naming.emplace(++m_lastRequest, std::move(i_done));
  ivPortChooseSaveFile(m_lastRequest, i_suggestedName.c_str());
}

void WasmPort::copyFile(const std::filesystem::path& i_source,
                        const std::filesystem::path& i_destination,
                        FileCopied i_done) {
  m_copying.emplace(++m_lastRequest, std::move(i_done));
  const std::string source = base::PathText::utf8(i_source);
  const std::string destination = base::PathText::utf8(i_destination);
  ivPortCopyFile(m_lastRequest, source.c_str(), destination.c_str());
}

void WasmPort::setClipboard(const std::string& i_text) {
  ivPortSetClipboard(i_text.data(), i_text.size());
}

void WasmPort::setting(const std::string_view i_section,
                       const std::optional<std::string_view>& i_text) {
  const std::string section(i_section);
  ivPortSetting(section.c_str(), i_text ? i_text->data() : nullptr,
                i_text ? i_text->size() : 0U);
}

void WasmPort::filesChosen(const uint32_t i_request,
                           const std::vector<std::filesystem::path>& i_paths) {
  if (const FilesChosen done = take(m_choosing, i_request)) {
    done(i_paths);
  }
}

void WasmPort::fileNamed(const uint32_t i_request,
                         const std::optional<std::filesystem::path>& i_path) {
  if (const FileNamed done = take(m_naming, i_request)) {
    done(i_path);
  }
}

void WasmPort::fileCopied(
    const uint32_t i_request,
    const std::expected<uint64_t, base::Error>& i_result) {
  if (const FileCopied done = take(m_copying, i_request)) {
    done(i_result);
  }
}

}  // namespace iv::webview
