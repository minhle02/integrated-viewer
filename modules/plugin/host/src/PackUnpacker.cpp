#include "iv/plugin/host/PackUnpacker.h"

#include <miniz.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace iv::plugin {
namespace {

constexpr const char* STAMP_NAME = ".iv-pack-stamp";
constexpr const char* MANIFEST_NAME = "plugin.toml";
// Changes when the unpack gives other files for the same pack, so that the
// cache of an older app is unpacked again.
constexpr uint32_t UNPACK_VERSION = 2U;
// The kind of a file in the upper half of the external attributes, as a zip
// tool of a POSIX system writes it.
constexpr uint32_t KIND_MASK = 0170000U;
constexpr uint32_t KIND_LINK = 0120000U;
constexpr uint32_t ATTRIBUTE_SHIFT = 16U;
// The bits of a mode that let a file run: of the owner, the group and others.
constexpr uint32_t RUN_MASK = 0111U;

base::Error failure(std::string i_message) {
  return base::Error{base::ERROR_CODE_IO, std::move(i_message)};
}

// A name of 64 bits for a text: FNV-1a. The same on each run and each machine.
uint64_t nameOf(const std::string_view i_text) {
  constexpr uint64_t OFFSET = 14695981039346656037ULL;
  constexpr uint64_t PRIME = 1099511628211ULL;
  uint64_t hash = OFFSET;
  for (const char letter : i_text) {
    hash ^= static_cast<uint8_t>(letter);
    hash *= PRIME;
  }
  return hash;
}

// What the stamp keeps: the version of the unpack, and the size and the time of
// the pack.
std::optional<std::string> stampOf(const std::filesystem::path& i_pack) {
  std::error_code error;
  const uintmax_t size = std::filesystem::file_size(i_pack, error);
  if (error) {
    return std::nullopt;
  }
  const auto time = std::filesystem::last_write_time(i_pack, error);
  if (error) {
    return std::nullopt;
  }
  return std::format("{} {} {}\n", UNPACK_VERSION, size,
                     time.time_since_epoch().count());
}

std::string textOf(const std::filesystem::path& i_file) {
  std::ifstream stream(i_file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream),
          std::istreambuf_iterator<char>()};
}

// A path in the pack that stays in its folder: parts with no "..", no ".",
// no "\", no ":", and no empty part. A folder ends with "/".
bool isSafe(std::string_view i_name) {
  if (i_name.ends_with('/')) {
    i_name.remove_suffix(1U);
  }
  if (i_name.empty() || i_name.find_first_of("\\:") != std::string_view::npos) {
    return false;
  }
  size_t start = 0U;
  while (start <= i_name.size()) {
    const size_t end = std::min(i_name.find('/', start), i_name.size());
    const std::string_view part = i_name.substr(start, end - start);
    if (part.empty() || part == "." || part == "..") {
      return false;
    }
    start = end + 1U;
  }
  return true;
}

// A path of the pack, which is UTF-8, as a path of this system.
std::filesystem::path pathOf(const std::string_view i_name) {
  std::u8string name;
  name.reserve(i_name.size());
  for (const char letter : i_name) {
    name.push_back(static_cast<char8_t>(letter));
  }
  return {name};
}

// Reads the zip in memory, and ends it when it goes.
class Zip {
 public:
  explicit Zip(std::string i_bytes) : m_bytes(std::move(i_bytes)) {
    m_open =
        mz_zip_reader_init_mem(&m_zip, m_bytes.data(), m_bytes.size(), 0U) != 0;
  }
  Zip(const Zip&) = delete;
  Zip& operator=(const Zip&) = delete;
  ~Zip() {
    if (m_open) {
      mz_zip_reader_end(&m_zip);
    }
  }

  bool open() const { return m_open; }
  mz_zip_archive& archive() { return m_zip; }
  std::string error() {
    return mz_zip_get_error_string(mz_zip_get_last_error(&m_zip));
  }

 private:
  std::string m_bytes;
  mz_zip_archive m_zip{};
  bool m_open = false;
};

// Writes each piece of a file in its place.
size_t writePiece(void* const o_file, const mz_uint64 i_offset,
                  const void* const i_bytes, const size_t i_size) {
  auto& stream = *static_cast<std::ofstream*>(o_file);
  stream.seekp(static_cast<std::streamoff>(i_offset));
  stream.write(static_cast<const char*>(i_bytes),
               static_cast<std::streamsize>(i_size));
  return stream ? i_size : 0U;
}

// The checked entries of the pack, or why it is refused.
std::expected<std::vector<mz_zip_archive_file_stat>, base::Error> entriesOf(
    Zip& o_zip, const PackLimits& i_limits) {
  mz_zip_archive& archive = o_zip.archive();
  const mz_uint count = mz_zip_reader_get_num_files(&archive);
  if (count > i_limits.mostFiles) {
    return std::unexpected(failure(std::format(
        "the pack has {} files, more than {}", count, i_limits.mostFiles)));
  }
  std::vector<mz_zip_archive_file_stat> entries(count);
  uint64_t bytes = 0U;
  bool manifest = false;
  for (mz_uint each = 0U; each < count; ++each) {
    mz_zip_archive_file_stat& entry = entries[each];
    if (mz_zip_reader_file_stat(&archive, each, &entry) == 0) {
      return std::unexpected(failure("the pack is broken: " + o_zip.error()));
    }
    const std::string_view name = entry.m_filename;
    if (!isSafe(name)) {
      return std::unexpected(failure(std::format(
          "the pack has the path \"{}\", which leaves its folder", name)));
    }
    if (((entry.m_external_attr >> ATTRIBUTE_SHIFT) & KIND_MASK) == KIND_LINK) {
      return std::unexpected(
          failure(std::format("the pack has the link \"{}\"", name)));
    }
    if (entry.m_is_encrypted != 0 || entry.m_is_supported == 0) {
      return std::unexpected(failure(std::format(
          "the pack has \"{}\", which is encrypted or packed in a way that "
          "the app does not read",
          name)));
    }
    bytes += entry.m_uncomp_size;
    if (bytes > i_limits.mostBytes) {
      return std::unexpected(failure(std::format(
          "the files of the pack are more than {} bytes", i_limits.mostBytes)));
    }
    manifest = manifest || name == MANIFEST_NAME;
  }
  if (!manifest) {
    return std::unexpected(failure("the pack has no plugin.toml at its top"));
  }
  return entries;
}

// Unpacks the entries into the empty folder.
std::expected<void, base::Error> unpackInto(
    Zip& o_zip, const std::vector<mz_zip_archive_file_stat>& i_entries,
    const std::filesystem::path& i_folder) {
  for (const mz_zip_archive_file_stat& entry : i_entries) {
    const std::filesystem::path target = i_folder / pathOf(entry.m_filename);
    std::error_code error;
    if (mz_zip_reader_is_file_a_directory(&o_zip.archive(),
                                          entry.m_file_index) != 0) {
      std::filesystem::create_directories(target, error);
      if (error) {
        return std::unexpected(failure(error.message()));
      }
      continue;
    }
    std::filesystem::create_directories(target.parent_path(), error);
    if (error) {
      return std::unexpected(failure(error.message()));
    }
    std::ofstream stream(target, std::ios::binary | std::ios::trunc);
    if (!stream ||
        mz_zip_reader_extract_to_callback(&o_zip.archive(), entry.m_file_index,
                                          writePiece, &stream, 0U) == 0) {
      return std::unexpected(
          failure(std::format("\"{}\" could not be unpacked: {}",
                              entry.m_filename, o_zip.error())));
    }
    // A helper that runs in the folder of a plugin also runs from its pack.
    // Only the bits to run come from the zip. Windows has none.
    const auto run = static_cast<std::filesystem::perms>(
        (entry.m_external_attr >> ATTRIBUTE_SHIFT) & RUN_MASK);
    if (run != std::filesystem::perms::none) {
      std::filesystem::permissions(target, run,
                                   std::filesystem::perm_options::add, error);
      if (error) {
        return std::unexpected(failure(error.message()));
      }
    }
  }
  return {};
}

}  // namespace

std::expected<std::filesystem::path, base::Error> PackUnpacker::unpack(
    const std::filesystem::path& i_pack, const std::filesystem::path& i_cache,
    const PackLimits& i_limits) {
  const std::optional<std::string> stamp = stampOf(i_pack);
  if (!stamp) {
    return std::unexpected(failure("the pack could not be read"));
  }
  // One folder for each pack: its name, and a name of its full path.
  std::error_code ignored;
  const std::filesystem::path full = std::filesystem::absolute(i_pack, ignored);
  std::filesystem::path folder =
      i_cache / std::format("{}-{:016x}", i_pack.stem().string(),
                            nameOf(full.generic_string()));
  if (textOf(folder / STAMP_NAME) == *stamp) {
    return folder;
  }

  Zip zip(textOf(i_pack));
  if (!zip.open()) {
    return std::unexpected(
        failure("the pack is not a zip file: " + zip.error()));
  }
  auto entries = entriesOf(zip, i_limits);
  if (!entries) {
    return std::unexpected(entries.error());
  }
  // Into a folder of its own first: a pack that fails half way leaves no
  // plugin that looks whole.
  std::filesystem::path partial = folder;
  partial += ".partial";
  std::error_code error;
  std::filesystem::remove_all(partial, error);
  std::filesystem::create_directories(partial, error);
  if (error) {
    return std::unexpected(
        failure(std::format("the folder {} could not be made: {}",
                            partial.string(), error.message())));
  }
  if (auto done = unpackInto(zip, *entries, partial); !done) {
    std::filesystem::remove_all(partial, ignored);
    return std::unexpected(done.error());
  }
  std::ofstream(partial / STAMP_NAME, std::ios::binary) << *stamp;
  std::filesystem::remove_all(folder, ignored);
  std::filesystem::rename(partial, folder, error);
  if (error) {
    std::filesystem::remove_all(partial, ignored);
    return std::unexpected(
        failure(std::format("the folder {} could not be made: {}",
                            folder.string(), error.message())));
  }
  return folder;
}

}  // namespace iv::plugin
