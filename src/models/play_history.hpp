#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace music {

// Remembers when each album last played so Cover Flow can sort by recency.
class PlayHistory {
public:
    PlayHistory() = default;
    explicit PlayHistory(std::filesystem::path path);

    void load();
    void record(const std::string& album_id, std::int64_t unix_seconds);
    // Returns 0 for albums that never played.
    std::int64_t lastPlayed(const std::string& album_id) const;
    std::uint64_t revision() const noexcept { return _revision; }

    static std::unordered_map<std::string, std::int64_t> parse(std::string_view text);
    static std::string serialize(const std::unordered_map<std::string, std::int64_t>& entries);

private:
    std::filesystem::path _path;
    std::unordered_map<std::string, std::int64_t> _last_played;
    std::uint64_t _revision = 0;
};

}  // namespace music
