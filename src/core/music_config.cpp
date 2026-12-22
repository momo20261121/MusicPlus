#include "core/music_config.hpp"

#include <cstdlib>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

namespace music {
namespace {

std::string environment(const char* name)
{
    const char* value = std::getenv(name);
    return value && value[0] != '\0' ? value : "";
}

std::filesystem::path homeDirectory()
{
    const std::string home = environment("HOME");
    return home.empty() ? std::filesystem::current_path() : std::filesystem::path(home);
}

std::filesystem::path xdgDirectory(const char* variable, const std::filesystem::path& fallback)
{
    const std::string value = environment(variable);
    return value.empty() ? fallback : std::filesystem::path(value);
}

std::vector<std::filesystem::path> musicRoots()
{
    const std::string configured = environment("MUSIC_LIBRARY_DIRS");
    if (configured.empty()) {
        const std::string xdg_music = environment("XDG_MUSIC_DIR");
        if (!xdg_music.empty()) {
            return {xdg_music};
        }
        return {homeDirectory() / "Music"};
    }

    std::vector<std::filesystem::path> roots;
    std::stringstream stream(configured);
    std::string root;
    while (std::getline(stream, root, ':')) {
        if (!root.empty()) {
            roots.emplace_back(root);
        }
    }
    if (roots.empty()) {
        roots.emplace_back(homeDirectory() / "Music");
    }
    return roots;
}

constexpr const char* kStateFolder = "MusicPlus";
constexpr const char* kEarlierStateFolder = "Music";

std::filesystem::path dataHome() { return xdgDirectory("XDG_DATA_HOME", homeDirectory() / ".local" / "share"); }

std::filesystem::path configHome() { return xdgDirectory("XDG_CONFIG_HOME", homeDirectory() / ".config"); }

}  // namespace

MusicConfig defaultMusicConfig()
{
    const auto home = homeDirectory();
    const auto data_root = dataHome() / kStateFolder;
    const auto cache_root = xdgDirectory("XDG_CACHE_HOME", home / ".cache") / kStateFolder;
    const auto config_root = configHome() / kStateFolder;

    MusicConfig config;
    config.library.roots = musicRoots();
    config.library.database_path = data_root / "library.db";
    config.library.cache_dir = cache_root;
    config.settings_path = config_root / "settings.conf";
    config.play_history_path = data_root / "play_history.tsv";
    config.queue_path = data_root / "queue.tsv";
    return config;
}

void adoptEarlierState(const MusicConfig& config)
{
    namespace fs = std::filesystem;
    std::error_code error;
    if (fs::exists(config.settings_path.parent_path(), error) ||
        fs::exists(config.play_history_path.parent_path(), error)) {
        return;
    }
    const std::pair<fs::path, fs::path> files[] = {
        {configHome() / kEarlierStateFolder / "settings.conf", config.settings_path},
        {dataHome() / kEarlierStateFolder / "play_history.tsv", config.play_history_path},
        {dataHome() / kEarlierStateFolder / "queue.tsv", config.queue_path},
    };
    for (const auto& [from, to] : files) {
        if (fs::is_regular_file(from, error)) {
            fs::create_directories(to.parent_path(), error);
            fs::copy_file(from, to, fs::copy_options::skip_existing, error);
        }
    }
}

}  // namespace music
