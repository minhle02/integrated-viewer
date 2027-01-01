#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/bridge/RpcBridge.h"
#include "iv/logcat/api/Engine.h"
#include "iv/plugin/core/DeviceStream.h"
#include "iv/ports/ByteLink.h"

namespace iv::apps {

// An engine at the other end of a helper of a plugin. The input and the output
// of the helper carry the messages of the wire, each after its length: 4 bytes,
// the least first. On the UI thread.
class HelperEngine final {
 public:
  // A longer message ends the helper: it is not one of an engine.
  static constexpr size_t LONGEST = size_t{256} << 20U;

  // Takes each line of the error output of the helper.
  using Log = std::function<void(std::string_view)>;

  // i_wake is called when events are waiting. It must not throw.
  HelperEngine(std::shared_ptr<plugin::DeviceStream> i_helper, Log i_log,
               std::function<void()> i_wake);
  HelperEngine(const HelperEngine&) = delete;
  HelperEngine& operator=(const HelperEngine&) = delete;
  // Ends the helper.
  ~HelperEngine();

  logcat::Engine& engine() { return m_bridge; }

  // Once in each frame: hands over what the helper gave. Gives the reason once
  // the engine is lost, and is not called again then.
  std::optional<std::string> poll();

  // Logs the error lines that wait. Also for before the end of this object.
  void logErrors();

 private:
  class Link final : public ports::ByteLink {
   public:
    explicit Link(plugin::DeviceStream& i_helper) : m_helper(i_helper) {}
    void send(std::span<const std::byte> i_message) override;

   private:
    plugin::DeviceStream& m_helper;
  };

  // Puts the bytes together to messages, and hands over those that are whole.
  // False: one is too long.
  bool receive(std::span<const std::byte> i_bytes);
  // Why the helper ended.
  std::string endOfHelper() const;

  std::shared_ptr<plugin::DeviceStream> m_helper;
  Log m_log;
  std::function<void()> m_wake;
  Link m_link;
  bridge::RpcBridge m_bridge;
  // The message that comes in: its length, then its bytes.
  std::array<std::byte, 4U> m_length{};
  size_t m_lengthCount = 0U;  // the bytes of the length that came
  std::vector<std::byte> m_message;
  std::string m_lastError;  // the last line of the error output with a text
};

}  // namespace iv::apps
