#pragma once

#include "core/music_types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace music {

// A playlist file as written: its name and the files it lists, made absolute.
struct PlaylistFile {
    std::filesystem::path path;
    std::string name;  // #PLAYLIST, or the file name without its extension
    std::vector<std::filesystem::path> entries;
};

bool isPlaylistPath(const std::filesystem::path& path);

// Reads an .m3u or .m3u8 playlist. Entries may be relative to the playlist's folder, absolute,
// use Windows backslashes, or be file:// URLs; comments and extended-M3U lines are skipped.
std::optional<PlaylistFile> readPlaylist(const std::filesystem::path& path);

// Adds a card for each playlist to the snapshot, right after Shuffle All and All Music, by name.
// Entries match library tracks by path; ones that don't are counted as missing, and a track listed
// twice appears once. Copies with the same name and tracks, such as one in two folders, appear
// once. A playlist's cover is its first albums' covers in a 2x2 grid, written under `cache_dir`.
void addPlaylists(LibrarySnapshot& snapshot, const std::vector<PlaylistFile>& playlists,
                  const std::filesystem::path& cache_dir);

}  // namespace music
