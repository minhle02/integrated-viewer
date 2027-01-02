#include "PluginTempFiles.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <iterator>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"

namespace iv::apps {
namespace {

// How many numbers are tried for a new folder.
constexpr int64_t NUMBER_TRIES = 100;
constexpr const char* NOT_MADE = "the file cannot be made";

int64_t millisecondsOf(const std::chrono::system_clock::time_point i_time) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             i_time.time_since_epoch())
      .count();
}

// The number that is the whole name of a folder, or none.
std::optional<int64_t> numberOf(const std::filesystem::path& i_name) {
  const std::string text = base::PathText::utf8(i_name);
  int64_t number = 0;
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), number);
  if (error != std::errc{} || end != text.data() + text.size() || number < 0) {
    return std::nullopt;
  }
  return number;
}

std::shared_ptr<plugin::FileJob> refused(const std::string_view i_reason) {
  auto job = std::make_shared<plugin::FileJob>();
  job->error = i_reason;
  job->done = true;
  return job;
}

// The names of Windows' devices, which are no files with any extension.
bool isDeviceName(const std::string_view i_name) {
  std::string stem(i_name.substr(0U, i_name.find('.')));
  std::ranges::transform(stem, stem.begin(), [](const unsigned char i_char) {
    return static_cast<char>(std::toupper(i_char));
  });
  constexpr std::array<std::string_view, 4U> NAMES{"CON", "PRN", "AUX", "NUL"};
  if (std::ranges::find(NAMES, stem) != NAMES.end()) {
    return true;
  }
  return stem.size() == 4U &&
         (stem.starts_with("COM") || stem.starts_with("LPT")) &&
         stem[3] >= '1' && stem[3] <= '9';
}

// The files of a plugin, from the root, oldest first.
std::expected<std::vector<std::filesystem::path>, base::Error> filesOf(
    ports::FolderStore& o_store, const std::filesystem::path& i_plugin) {
  const auto made = o_store.folders(i_plugin);
  if (!made) {
    return std::unexpected(made.error());
  }
  std::vector<int64_t> numbers;
  for (const std::filesystem::path& folder : *made) {
    if (const std::optional<int64_t> number = numberOf(folder)) {
      numbers.push_back(*number);
    }
  }
  std::ranges::sort(numbers);
  std::vector<std::filesystem::path> files;
  for (const int64_t number : numbers) {
    const std::filesystem::path folder = i_plugin / std::to_string(number);
    const auto names = o_store.files(folder);
    if (!names) {
      return std::unexpected(names.error());
    }
    for (const std::filesystem::path& name : *names) {
      files.push_back(folder / name);
    }
  }
  return files;
}

// Removes the folders of each plugin that were made before i_limit.
void removeBefore(ports::FolderStore& o_store, const int64_t i_limit) {
  const auto plugins = o_store.folders({});
  if (!plugins) {
    IV_LOG_WARNING("old files of the plugins stay: {}",
                   plugins.error().message);
    return;
  }
  for (const std::filesystem::path& plugin : *plugins) {
    const auto made = o_store.folders(plugin);
    if (!made) {
      IV_LOG_WARNING("old files of a plugin stay: {}", made.error().message);
      continue;
    }
    for (const std::filesystem::path& folder : *made) {
      const std::optional<int64_t> number = numberOf(folder);
      if (!number || *number >= i_limit) {
        continue;
      }
      // One in use is tried again at the next start.
      if (const auto removed = o_store.removeFolder(plugin / folder);
          !removed) {
        IV_LOG_WARNING("an old file of a plugin stays: {}",
                       removed.error().message);
      }
    }
  }
}

}  // namespace

PluginTempFiles::PluginTempFiles(ports::FolderStore& i_store,
                                 std::filesystem::path i_root,
                                 ports::Executor& i_pool,
                                 WindowTask::Post i_post, Save i_save,
                                 plugin::PluginHost& o_host)
    : m_store(i_store),
      m_root(std::move(i_root)),
      m_pool(i_pool),
      m_post(std::move(i_post)),
      m_save(std::move(i_save)),
      m_host(o_host) {
  m_host.setTempFiles(this);
}

PluginTempFiles::~PluginTempFiles() { m_host.setTempFiles(nullptr); }

bool PluginTempFiles::isGoodName(const std::string_view i_name) {
  if (i_name.empty() || i_name.size() > LONGEST_NAME || i_name.back() == '.' ||
      i_name.back() == ' ') {
    return false;  // "." and ".." too
  }
  constexpr std::string_view REFUSED = "<>:\"/\\|?*";
  const bool hasRefused = std::ranges::any_of(i_name, [&](const char i_char) {
    return static_cast<unsigned char>(i_char) < 0x20U ||
           REFUSED.contains(i_char);
  });
  return !hasRefused && !isDeviceName(i_name);
}

std::optional<std::filesystem::path> PluginTempFiles::folderOf(
    const plugin::TempFileRef& i_file) const {
  const std::filesystem::path path =
      base::PathText::fromUtf8(i_file.path).lexically_normal();
  const std::filesystem::path place =
      path.lexically_relative(m_root.lexically_normal());
  if (std::distance(place.begin(), place.end()) != 3) {
    return std::nullopt;
  }
  const auto plugin = place.begin();
  const auto number = std::next(plugin);
  if (base::PathText::utf8(*plugin) != i_file.plugin || !numberOf(*number) ||
      !isGoodName(base::PathText::utf8(*std::next(number)))) {
    return std::nullopt;
  }
  return *plugin / *number;
}

std::optional<ports::FileRef> PluginTempFiles::refOf(
    const plugin::TempFileRef& i_file) const {
  if (!folderOf(i_file)) {
    return std::nullopt;
  }
  return ports::FileRef{ports::VOLUME_ID_TEMP,
                        base::PathText::fromUtf8(i_file.path)};
}

std::shared_ptr<plugin::FileJob> PluginTempFiles::create(
    const plugin::TempFileRequest& i_request) {
  if (!isGoodName(i_request.name)) {
    return refused(BAD_NAME);
  }
  auto job = std::make_shared<plugin::FileJob>();
  m_pool.post(std::make_unique<WindowTask>(
      [&store = m_store, job, root = m_root,
       plugin = std::string(i_request.plugin),
       name = std::string(i_request.name)]() -> WindowTask::Answer {
        std::string path;
        std::string error = NOT_MADE;
        const int64_t now = millisecondsOf(std::chrono::system_clock::now());
        for (int64_t number = now; number < now + NUMBER_TRIES; ++number) {
          const std::filesystem::path folder =
              base::PathText::fromUtf8(plugin) / std::to_string(number);
          const auto made = store.makeFolder(folder);
          if (!made) {
            error = made.error().message;
            break;
          }
          if (*made) {
            path = base::PathText::utf8(root / folder /
                                        base::PathText::fromUtf8(name));
            error.clear();
            break;
          }
        }
        return
            [job, path = std::move(path), error = std::move(error)]() mutable {
              job->text = std::move(path);
              job->error = std::move(error);
              job->done = true;
            };
      },
      m_post));
  return job;
}

std::shared_ptr<plugin::FileJob> PluginTempFiles::list(
    const std::string& i_plugin) {
  auto job = std::make_shared<plugin::FileJob>();
  m_pool.post(std::make_unique<WindowTask>(
      [&store = m_store, job, root = m_root,
       plugin = base::PathText::fromUtf8(i_plugin)]() -> WindowTask::Answer {
        std::vector<std::string> paths;
        std::string error;
        if (const auto files = filesOf(store, plugin)) {
          for (const std::filesystem::path& file : *files) {
            paths.push_back(base::PathText::utf8(root / file));
          }
        } else {
          error = files.error().message;
        }
        return [job, paths = std::move(paths),
                error = std::move(error)]() mutable {
          job->list = std::move(paths);
          job->error = std::move(error);
          job->done = true;
        };
      },
      m_post));
  return job;
}

std::shared_ptr<plugin::FileJob> PluginTempFiles::remove(
    const plugin::TempFileRef& i_file) {
  const std::optional<std::filesystem::path> folder = folderOf(i_file);
  if (!folder) {
    return refused(NOT_OWN);
  }
  auto job = std::make_shared<plugin::FileJob>();
  m_pool.post(std::make_unique<WindowTask>(
      [&store = m_store, job, folder = *folder]() -> WindowTask::Answer {
        const auto removed = store.removeFolder(folder);
        std::string error;
        if (!removed) {
          error = removed.error().message;
        } else if (*removed == ports::REMOVE_OUTCOME_IN_USE) {
          error = IN_USE;
        }
        return [job, error = std::move(error)]() mutable {
          job->error = std::move(error);
          job->done = true;
        };
      },
      m_post));
  return job;
}

std::shared_ptr<plugin::FileJob> PluginTempFiles::saveAs(
    const plugin::TempFileSave& i_save) {
  if (!isGoodName(i_save.name)) {
    return refused(BAD_NAME);
  }
  std::vector<ports::FileRef> files;
  for (const std::string& path : i_save.paths) {
    auto file = refOf({.plugin = i_save.plugin, .path = path});
    if (!file) {
      return refused(NOT_OWN);
    }
    files.push_back(std::move(*file));
  }
  if (*m_saving) {
    return refused(BUSY);
  }
  *m_saving = true;
  auto job = std::make_shared<plugin::FileJob>();
  m_save(std::move(files), i_save.name,
         [job,
          saving = m_saving](std::expected<std::string, std::string> i_saved) {
           if (i_saved) {
             job->text = std::move(*i_saved);
           } else {
             job->error = std::move(i_saved.error());
           }
           job->done = true;
           *saving = false;
         });
  return job;
}

void PluginTempFiles::prune() {
  const int64_t limit = millisecondsOf(std::chrono::system_clock::now() - KEPT);
  m_pool.post(std::make_unique<WindowTask>(
      [&store = m_store, limit]() -> WindowTask::Answer {
        removeBefore(store, limit);
        return [] {};
      },
      m_post));
}

}  // namespace iv::apps
