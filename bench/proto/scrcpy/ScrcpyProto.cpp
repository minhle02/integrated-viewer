// A spike of the scrcpy viewer, to try the protocol and OpenH264 before the
// design. Not product code. macOS only: POSIX sockets and dlopen.
//
//   iv_scrcpy_proto --jar SCRCPY_SERVER [--serial S] [--version 3.1]
//                   [--profile N] [--max-size N]
//
// Every connection goes to the ADB server on 127.0.0.1:5037, as the viewer's
// transport does:
//
//   1. sync:           pushes the jar to /data/local/tmp
//   2. shell:          starts the server; carries its text log only
//   3. localabstract:  the video socket, once the server listens on it
//
// The reader thread decodes each packet with OpenH264 and keeps the newest
// frame. The main thread puts that frame in an SDL texture. Once a second it
// prints the frames decoded and the time that decoding took.

#include <SDL3/SDL.h>
#include <arpa/inet.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wels/codec_api.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace iv::proto {

constexpr uint16_t ADB_PORT = 5037;
constexpr std::string_view REMOTE_JAR = "/data/local/tmp/iv-scrcpy-server.jar";

// One connection to the ADB server.
class AdbConnection {
 public:
  explicit AdbConnection(const int32_t i_fd) : m_fd(i_fd) {}
  AdbConnection(const AdbConnection&) = delete;
  AdbConnection& operator=(const AdbConnection&) = delete;
  ~AdbConnection() {
    if (m_fd >= 0) close(m_fd);
  }

  // Opens a service on one device. The error is in o_error.
  static std::unique_ptr<AdbConnection> open(const std::string& i_serial,
                                             const std::string& i_service,
                                             std::string& o_error) {
    const int32_t fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
      o_error = "socket failed";
      return nullptr;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(ADB_PORT);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, reinterpret_cast<const sockaddr*>(&address),
                sizeof(address)) != 0) {
      close(fd);
      o_error = "the ADB server is not running";
      return nullptr;
    }
    auto connection = std::make_unique<AdbConnection>(fd);
    const std::string transport =
        i_serial.empty() ? "host:transport-any" : "host:transport:" + i_serial;
    if (!connection->request(transport, o_error) ||
        !connection->request(i_service, o_error)) {
      return nullptr;
    }
    return connection;
  }

  bool readExact(void* const o_buffer, const size_t i_size) const {
    auto* const bytes = static_cast<uint8_t*>(o_buffer);
    size_t done = 0;
    while (done < i_size) {
      const ssize_t count = recv(m_fd, bytes + done, i_size - done, 0);
      if (count <= 0) return false;
      done += static_cast<size_t>(count);
    }
    return true;
  }

  // Up to i_size bytes; 0 at the end.
  size_t readSome(void* const o_buffer, const size_t i_size) const {
    const ssize_t count = recv(m_fd, o_buffer, i_size, 0);
    return count <= 0 ? 0 : static_cast<size_t>(count);
  }

  bool writeAll(const void* const i_bytes, const size_t i_size) const {
    const auto* const bytes = static_cast<const uint8_t*>(i_bytes);
    size_t done = 0;
    while (done < i_size) {
      const ssize_t count = send(m_fd, bytes + done, i_size - done, 0);
      if (count <= 0) return false;
      done += static_cast<size_t>(count);
    }
    return true;
  }

  // Wakes a read that waits, from any thread.
  void shutdownBoth() const { shutdown(m_fd, SHUT_RDWR); }

 private:
  // Sends a request in the server's framing: 4 hex digits of length, then the
  // text. The answer is OKAY, or FAIL with a message.
  bool request(const std::string& i_text, std::string& o_error) const {
    const std::string framed = std::format("{:04x}{}", i_text.size(), i_text);
    if (!writeAll(framed.data(), framed.size())) {
      o_error = "write failed";
      return false;
    }
    std::array<char, 4> status{};
    if (!readExact(status.data(), status.size())) {
      o_error = "no answer to " + i_text;
      return false;
    }
    if (std::string_view(status.data(), 4) == "OKAY") return true;
    std::array<char, 4> hex{};
    o_error = "FAIL";
    if (readExact(hex.data(), hex.size())) {
      const uint32_t length = static_cast<uint32_t>(
          std::stoul(std::string(hex.data(), 4), nullptr, 16));
      std::string message(length, '\0');
      if (readExact(message.data(), length)) o_error = message;
    }
    return false;
  }

  const int32_t m_fd;
};

// The sync protocol, as far as SEND goes.
class SyncPush {
 public:
  static bool push(const std::string& i_serial,
                   const std::vector<uint8_t>& i_bytes,
                   const std::string_view i_remotePath, std::string& o_error) {
    const auto connection = AdbConnection::open(i_serial, "sync:", o_error);
    if (!connection) return false;

    const std::string target = std::format("{},{}", i_remotePath, 0644);
    if (!sendHeader(*connection, "SEND",
                    static_cast<uint32_t>(target.size())) ||
        !connection->writeAll(target.data(), target.size())) {
      o_error = "SEND failed";
      return false;
    }
    constexpr size_t MAX_CHUNK = size_t{64} * 1024;
    for (size_t offset = 0; offset < i_bytes.size(); offset += MAX_CHUNK) {
      const size_t size = std::min(MAX_CHUNK, i_bytes.size() - offset);
      if (!sendHeader(*connection, "DATA", static_cast<uint32_t>(size)) ||
          !connection->writeAll(i_bytes.data() + offset, size)) {
        o_error = "DATA failed";
        return false;
      }
    }
    if (!sendHeader(*connection, "DONE",
                    static_cast<uint32_t>(std::time(nullptr)))) {
      o_error = "DONE failed";
      return false;
    }
    std::array<uint8_t, 8> answer{};
    if (!connection->readExact(answer.data(), answer.size())) {
      o_error = "no answer to DONE";
      return false;
    }
    if (std::memcmp(answer.data(), "OKAY", 4) == 0) return true;
    const uint32_t length = littleEndian(answer.data() + 4);
    std::string message(length, '\0');
    connection->readExact(message.data(), length);
    o_error = "push refused: " + message;
    return false;
  }

 private:
  static bool sendHeader(const AdbConnection& i_connection,
                         const std::string_view i_id, const uint32_t i_value) {
    std::array<uint8_t, 8> header{};
    std::memcpy(header.data(), i_id.data(), 4);
    for (size_t i = 0; i < 4; ++i) {
      header[4 + i] = static_cast<uint8_t>(i_value >> (8U * i));
    }
    return i_connection.writeAll(header.data(), header.size());
  }

  static uint32_t littleEndian(const uint8_t* const i_bytes) {
    return static_cast<uint32_t>(i_bytes[0]) |
           static_cast<uint32_t>(i_bytes[1]) << 8U |
           static_cast<uint32_t>(i_bytes[2]) << 16U |
           static_cast<uint32_t>(i_bytes[3]) << 24U;
  }
};

// OpenH264, loaded at run time from the library that Cisco builds.
class OpenH264 {
 public:
  using CreateFunction = int32_t (*)(ISVCDecoder**);
  using DestroyFunction = void (*)(ISVCDecoder*);

  static std::optional<OpenH264> load(const std::string& i_path,
                                      std::string& o_error) {
    void* const library = dlopen(i_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      o_error = dlerror();
      return std::nullopt;
    }
    OpenH264 loaded;
    loaded.create =
        reinterpret_cast<CreateFunction>(dlsym(library, "WelsCreateDecoder"));
    loaded.destroy =
        reinterpret_cast<DestroyFunction>(dlsym(library, "WelsDestroyDecoder"));
    if (loaded.create == nullptr || loaded.destroy == nullptr) {
      o_error = "the library has no decoder";
      return std::nullopt;
    }
    return loaded;
  }

  CreateFunction create = nullptr;
  DestroyFunction destroy = nullptr;
};

// One decoded picture, planes packed without padding.
struct Frame {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint8_t> y;
  std::vector<uint8_t> u;
  std::vector<uint8_t> v;
};

// What the reader thread gives the main thread.
class FrameSlot {
 public:
  void put(Frame& o_frame) {
    const std::lock_guard lock(m_mutex);
    std::swap(m_frame, o_frame);
    m_fresh = true;
  }

  // The newest frame, if one came since the last take.
  bool take(Frame& o_frame) {
    const std::lock_guard lock(m_mutex);
    if (!m_fresh) return false;
    std::swap(m_frame, o_frame);
    m_fresh = false;
    return true;
  }

 private:
  std::mutex m_mutex;
  Frame m_frame;
  bool m_fresh = false;
};

struct Stats {
  std::atomic<uint32_t> packets = 0;
  std::atomic<uint32_t> frames = 0;
  std::atomic<uint64_t> decodeMicros = 0;
  std::atomic<uint64_t> maxDecodeMicros = 0;
  std::atomic<uint64_t> bytes = 0;
};

struct Options {
  std::string serial;
  std::string jar;
  std::string library;
  std::string version = "3.1";
  std::string profile = "1";  // 1 is Baseline; empty leaves the encoder's own
  std::string maxSize = "0";
};

class ScrcpyProto {
 public:
  static uint32_t bigEndian32(const uint8_t* const i_bytes) {
    return static_cast<uint32_t>(i_bytes[0]) << 24U |
           static_cast<uint32_t>(i_bytes[1]) << 16U |
           static_cast<uint32_t>(i_bytes[2]) << 8U |
           static_cast<uint32_t>(i_bytes[3]);
  }

  static uint64_t bigEndian64(const uint8_t* const i_bytes) {
    return static_cast<uint64_t>(bigEndian32(i_bytes)) << 32U |
           bigEndian32(i_bytes + 4);
  }

  static std::optional<std::vector<uint8_t>> readFile(
      const std::string& i_path) {
    std::ifstream file(i_path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
  }

  // Prints what the server writes, until the connection ends.
  static void readServerLog(const AdbConnection& i_shell) {
    std::array<char, 4096> buffer{};
    while (true) {
      const size_t count = i_shell.readSome(buffer.data(), buffer.size());
      if (count == 0) break;
      std::fwrite(buffer.data(), 1, count, stderr);
    }
    std::println(stderr, "[spike] the server's log ended");
  }

  // The video socket. The server listens only once it has started, so this
  // tries again for up to 10 s.
  static std::unique_ptr<AdbConnection> connectVideo(
      const Options& i_options, const std::string& i_socket,
      std::string& o_error) {
    for (int32_t attempt = 0; attempt < 100; ++attempt) {
      auto opened = AdbConnection::open(i_options.serial,
                                        "localabstract:" + i_socket, o_error);
      if (opened) {
        std::println(stderr, "[spike] video socket after {} tries",
                     attempt + 1);
        return opened;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return nullptr;
  }

  // Reads the packets and decodes them, until the connection ends.
  static void readVideo(const AdbConnection& i_video, ISVCDecoder& o_decoder,
                        FrameSlot& o_slot, Stats& o_stats) {
    std::vector<uint8_t> payload;
    Frame frame;
    while (true) {
      std::array<uint8_t, 12> header{};
      if (!i_video.readExact(header.data(), header.size())) break;
      const uint64_t ptsAndFlags = bigEndian64(header.data());
      const uint32_t size = bigEndian32(header.data() + 8);
      payload.resize(size);
      if (!i_video.readExact(payload.data(), size)) break;
      ++o_stats.packets;
      o_stats.bytes += size;
      const bool isConfig = (ptsAndFlags >> 63U) != 0;

      std::array<uint8_t*, 3> planes{};
      SBufferInfo info{};
      const auto start = std::chrono::steady_clock::now();
      const DECODING_STATE state = o_decoder.DecodeFrameNoDelay(
          payload.data(), static_cast<int32_t>(size), planes.data(), &info);
      const auto micros = static_cast<uint64_t>(
          std::chrono::duration_cast<std::chrono::microseconds>(
              std::chrono::steady_clock::now() - start)
              .count());
      o_stats.decodeMicros += micros;
      if (micros > o_stats.maxDecodeMicros) o_stats.maxDecodeMicros = micros;
      if (state != dsErrorFree) {
        std::println(stderr, "[spike] decode state {:#x} ({} packet of {} B)",
                     static_cast<uint32_t>(state),
                     isConfig ? "config" : "frame", size);
      }
      if (info.iBufferStatus != 1) continue;

      const SSysMEMBuffer& picture = info.UsrData.sSystemBuffer;
      frame.width = static_cast<uint32_t>(picture.iWidth);
      frame.height = static_cast<uint32_t>(picture.iHeight);
      copyPlane(planes[0], picture.iStride[0], frame.width, frame.height,
                frame.y);
      copyPlane(planes[1], picture.iStride[1], frame.width / 2,
                frame.height / 2, frame.u);
      copyPlane(planes[2], picture.iStride[1], frame.width / 2,
                frame.height / 2, frame.v);
      o_slot.put(frame);
      ++o_stats.frames;
    }
    std::println(stderr, "[spike] the video ended");
  }

  static void copyPlane(const uint8_t* const i_source, const int32_t i_stride,
                        const uint32_t i_width, const uint32_t i_height,
                        std::vector<uint8_t>& o_plane) {
    o_plane.resize(static_cast<size_t>(i_width) * i_height);
    for (uint32_t row = 0; row < i_height; ++row) {
      std::memcpy(o_plane.data() + static_cast<size_t>(row) * i_width,
                  i_source + static_cast<ptrdiff_t>(row) * i_stride, i_width);
    }
  }

  static int32_t run(const Options& i_options) {
    std::string error;
    const auto openH264 = OpenH264::load(i_options.library, error);
    if (!openH264) {
      std::println(stderr, "OpenH264: {}", error);
      return 1;
    }
    const auto jar = readFile(i_options.jar);
    if (!jar) {
      std::println(stderr, "cannot read {}", i_options.jar);
      return 1;
    }

    auto timer = std::chrono::steady_clock::now();
    if (!SyncPush::push(i_options.serial, *jar, REMOTE_JAR, error)) {
      std::println(stderr, "push: {}", error);
      return 1;
    }
    std::println(stderr, "[spike] pushed {} B in {} ms", jar->size(),
                 std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - timer)
                     .count());

    // A scid keeps two viewers on one device apart. 31 bits, as scrcpy has it.
    std::random_device random;
    const uint32_t scid = random() & 0x7FFFFFFFU;
    const std::string socketName = std::format("scrcpy_{:08x}", scid);
    std::string command = std::format(
        "shell:CLASSPATH={} app_process / com.genymobile.scrcpy.Server {} "
        "scid={:08x} log_level=info tunnel_forward=true audio=false "
        "control=false video_codec=h264 max_size={} cleanup=true",
        REMOTE_JAR, i_options.version, scid, i_options.maxSize);
    if (!i_options.profile.empty()) {
      command += " video_codec_options=profile=" + i_options.profile;
    }
    timer = std::chrono::steady_clock::now();
    const auto shell = AdbConnection::open(i_options.serial, command, error);
    if (!shell) {
      std::println(stderr, "shell: {}", error);
      return 1;
    }
    std::thread logThread([&shell] { readServerLog(*shell); });

    const auto video = connectVideo(i_options, socketName, error);
    if (!video) {
      std::println(stderr, "video socket: {}", error);
      shell->shutdownBoth();
      logThread.join();
      return 1;
    }
    // In forward mode the server first writes one byte, to show that the
    // connection reaches it. Then the device's name, and the codec's header.
    std::array<uint8_t, 1 + 64 + 12> intro{};
    if (!video->readExact(intro.data(), intro.size())) {
      std::println(stderr, "the video ended before its header");
      shell->shutdownBoth();
      logThread.join();
      return 1;
    }
    const std::string deviceName(
        reinterpret_cast<const char*>(intro.data() + 1));
    const uint32_t codec = bigEndian32(intro.data() + 65);
    const uint32_t width = bigEndian32(intro.data() + 69);
    const uint32_t height = bigEndian32(intro.data() + 73);
    std::println(stderr, "[spike] {}: codec {:#x}, {}x{}, {} ms after start",
                 deviceName, codec, width, height,
                 std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - timer)
                     .count());

    ISVCDecoder* decoder = nullptr;
    if (openH264->create(&decoder) != 0 || decoder == nullptr) {
      std::println(stderr, "WelsCreateDecoder failed");
      return 1;
    }
    SDecodingParam parameters{};
    parameters.sVideoProperty.eVideoBsType = VIDEO_BITSTREAM_AVC;
    parameters.eEcActiveIdc = ERROR_CON_DISABLE;
    decoder->Initialize(&parameters);

    FrameSlot slot;
    Stats stats;
    std::thread videoThread([&] { readVideo(*video, *decoder, slot, stats); });

    const int32_t exitCode = show(deviceName, width, height, slot, stats);

    video->shutdownBoth();
    shell->shutdownBoth();
    videoThread.join();
    logThread.join();
    decoder->Uninitialize();
    openH264->destroy(decoder);
    return exitCode;
  }

  // The window, until it is closed.
  static int32_t show(const std::string& i_title, const uint32_t i_width,
                      const uint32_t i_height, FrameSlot& o_slot,
                      Stats& o_stats) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
      std::println(stderr, "SDL_Init: {}", SDL_GetError());
      return 1;
    }
    // Half the device's size fits most screens.
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer(
            i_title.c_str(), static_cast<int32_t>(i_width / 2),
            static_cast<int32_t>(i_height / 2),
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window,
            &renderer)) {
      std::println(stderr, "window: {}", SDL_GetError());
      return 1;
    }
    std::println(stderr, "[spike] renderer: {}", SDL_GetRendererName(renderer));

    SDL_Texture* texture = nullptr;
    uint32_t textureWidth = 0;
    uint32_t textureHeight = 0;
    Frame frame;
    bool running = true;
    auto lastReport = std::chrono::steady_clock::now();
    uint32_t shown = 0;
    while (running) {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) running = false;
      }
      if (o_slot.take(frame)) {
        if (texture == nullptr || frame.width != textureWidth ||
            frame.height != textureHeight) {
          if (texture != nullptr) SDL_DestroyTexture(texture);
          texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_IYUV,
                                      SDL_TEXTUREACCESS_STREAMING,
                                      static_cast<int32_t>(frame.width),
                                      static_cast<int32_t>(frame.height));
          textureWidth = frame.width;
          textureHeight = frame.height;
          SDL_SetRenderLogicalPresentation(renderer,
                                           static_cast<int32_t>(frame.width),
                                           static_cast<int32_t>(frame.height),
                                           SDL_LOGICAL_PRESENTATION_LETTERBOX);
        }
        SDL_UpdateYUVTexture(
            texture, nullptr, frame.y.data(), static_cast<int32_t>(frame.width),
            frame.u.data(), static_cast<int32_t>(frame.width / 2),
            frame.v.data(), static_cast<int32_t>(frame.width / 2));
        ++shown;
      }
      SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
      SDL_RenderClear(renderer);
      if (texture != nullptr)
        SDL_RenderTexture(renderer, texture, nullptr, nullptr);
      SDL_RenderPresent(renderer);  // waits for the display's refresh

      const auto now = std::chrono::steady_clock::now();
      if (now - lastReport >= std::chrono::seconds(1)) {
        const uint32_t frames = o_stats.frames.exchange(0);
        const uint32_t packets = o_stats.packets.exchange(0);
        const uint64_t micros = o_stats.decodeMicros.exchange(0);
        const uint64_t maxMicros = o_stats.maxDecodeMicros.exchange(0);
        const uint64_t bytes = o_stats.bytes.exchange(0);
        std::println(
            stderr,
            "[spike] {} packets, {} decoded, {} shown, {:.1f} Mbit/s, "
            "decode avg {:.2f} ms, max {:.2f} ms",
            packets, frames, shown, static_cast<double>(bytes) * 8 / 1e6,
            packets == 0 ? 0.0 : static_cast<double>(micros) / packets / 1000,
            static_cast<double>(maxMicros) / 1000);
        shown = 0;
        lastReport = now;
      }
    }
    if (texture != nullptr) SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
  }
};

}  // namespace iv::proto

int runMain(const int i_argc, char* const* const i_argv) {
  iv::proto::Options options;
  options.library = IV_OPENH264_LIBRARY;
  for (int32_t i = 1; i + 1 < i_argc; i += 2) {
    const std::string_view key = i_argv[i];
    const std::string value = i_argv[i + 1];
    if (key == "--serial")
      options.serial = value;
    else if (key == "--jar")
      options.jar = value;
    else if (key == "--version")
      options.version = value;
    else if (key == "--profile")
      options.profile = value;
    else if (key == "--max-size")
      options.maxSize = value;
    else if (key == "--library")
      options.library = value;
  }
  if (options.jar.empty()) {
    std::println(
        stderr,
        "iv_scrcpy_proto --jar SCRCPY_SERVER [--serial S] [--version 3.1] "
        "[--profile N] [--max-size N]");
    return 2;
  }
  return iv::proto::ScrcpyProto::run(options);
}

int main(const int argc, char* const* const argv) {
  try {
    return runMain(argc, argv);
  } catch (const std::exception& error) {
    std::fputs(error.what(), stderr);
  } catch (...) {
    std::fputs("unknown error", stderr);
  }
  return EXIT_FAILURE;
}
