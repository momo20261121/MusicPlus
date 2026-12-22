#include "models/play_history.hpp"

#include "models/app_settings.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

#include <spdlog/spdlog.h>

namespace music {

PlayHistory::PlayHistory(std::filesystem::path path) : _path(std::move(path)) {}

void PlayHistory::load()
{
    std::ifstream stream(_path, std::ios::binary);
    if (!stream) {
        return;
    }
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    _last_played = parse(text);
    ++_revision;
}

void PlayHistory::record(const std::string& album_id, std::int64_t unix_seconds)
{
    if (album_id.empty()) {
        return;
    }
    auto& entry = _last_played[album_id];
    if (entry == unix_seconds) {
        return;
    }
    entry = unix_seconds;
    ++_revision;
    if (!_path.empty() && !writeTextFileAtomically(_path, serialize(_last_played))) {
        spdlog::warn("PlayHistory: cannot save {}", _path.string());
    }
}

std::int64_t PlayHistory::lastPlayed(const std::string& album_id) const
{
    const auto found = _last_played.find(album_id);
    return found == _last_played.end() ? 0 : found->second;
}

std::unordered_map<std::string, std::int64_t> PlayHistory::parse(std::string_view text)
{
    std::unordered_map<std::string, std::int64_t> entries;
    while (!text.empty()) {
        const auto newline = text.find('\n');
        std::string_view line = text.substr(0, newline);
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        const auto tab = line.find('\t');
        if (tab == std::string_view::npos || tab == 0) {
            continue;
        }
        const std::string_view value = line.substr(tab + 1);
        std::int64_t seconds = 0;
        const auto* end = value.data() + value.size();
        const auto [pointer, error] = std::from_chars(value.data(), end, seconds);
        if (error == std::errc{} && pointer == end && seconds > 0) {
            entries[std::string(line.substr(0, tab))] = seconds;
        }
    }
    return entries;
}

std::string PlayHistory::serialize(const std::unordered_map<std::string, std::int64_t>& entries)
{
    // Sort for stable files that diff cleanly.
    std::vector<std::pair<std::string, std::int64_t>> sorted(entries.begin(), entries.end());
    std::sort(sorted.begin(), sorted.end());
    std::ostringstream text;
    for (const auto& [id, seconds] : sorted) {
        text << id << '\t' << seconds << '\n';
    }
    return text.str();
}

}  // namespace music
