#include "models/playlists.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

namespace music {
namespace {

namespace fs = std::filesystem;

std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

std::string trim(const std::string& value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

std::string percentDecode(const std::string& value)
{
    std::string out;
    out.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (value[index] == '%' && index + 2 < value.size() && std::isxdigit(static_cast<unsigned char>(value[index + 1])) &&
            std::isxdigit(static_cast<unsigned char>(value[index + 2]))) {
            out.push_back(static_cast<char>(std::stoi(value.substr(index + 1, 2), nullptr, 16)));
            index += 2;
        } else {
            out.push_back(value[index]);
        }
    }
    return out;
}

// The same form the library stores track paths in.
std::string normalized(const fs::path& path)
{
    std::error_code error;
    const fs::path canonical = fs::weakly_canonical(path, error);
    return (error ? path.lexically_normal() : canonical).string();
}

std::uint64_t fnv1a(const std::string& value)
{
    std::uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char character : value) {
        hash = (hash ^ character) * 1099511628211ULL;
    }
    return hash;
}

std::string hexHash(const std::string& value)
{
    static constexpr char kDigits[] = "0123456789abcdef";
    std::uint64_t hash = fnv1a(value);
    std::string out(16, '0');
    for (int index = 15; index >= 0; --index) {
        out[static_cast<std::size_t>(index)] = kDigits[hash & 0xF];
        hash >>= 4;
    }
    return out;
}

}  // namespace

bool isPlaylistPath(const fs::path& path)
{
    const std::string extension = lowerAscii(path.extension().string());
    return extension == ".m3u" || extension == ".m3u8";
}

std::optional<PlaylistFile> readPlaylist(const fs::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::nullopt;
    }
    PlaylistFile playlist;
    playlist.path = path;
    playlist.name = path.stem().string();
    const fs::path folder = path.parent_path();
    bool first_line = true;
    for (std::string line; std::getline(stream, line);) {
        if (first_line && line.size() >= 3 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            line.erase(0, 3);  // a UTF-8 byte order mark
        }
        first_line = false;
        line = trim(line);
        if (line.empty()) {
            continue;
        }
        if (line[0] == '#') {
            constexpr const char* kName = "#PLAYLIST:";
            if (line.compare(0, 10, kName) == 0 && !trim(line.substr(10)).empty()) {
                playlist.name = trim(line.substr(10));
            }
            continue;
        }
        std::string entry = line;
        if (entry.compare(0, 7, "file://") == 0) {
            entry = percentDecode(entry.substr(7));
        } else if (entry.find("://") != std::string::npos) {
            continue;  // a stream URL
        }
        std::replace(entry.begin(), entry.end(), '\\', '/');
        const fs::path file(entry);
        playlist.entries.push_back(file.is_absolute() ? file : folder / file);
    }
    return playlist;
}

void addPlaylists(LibrarySnapshot& snapshot, const std::vector<PlaylistFile>& playlists, const fs::path& cache_dir)
{
    std::unordered_map<std::string, std::size_t> by_path;
    by_path.reserve(snapshot.tracks.size());
    for (std::size_t index = 0; index < snapshot.tracks.size(); ++index) {
        by_path.emplace(snapshot.tracks[index].path.string(), index);
    }

    const fs::path mosaic_dir = cache_dir / "playlists";
    std::set<std::pair<std::string, std::vector<std::int64_t>>> seen;
    std::map<std::string, std::vector<Album>> cards;  // by lowercase name, so they sort by name
    std::unordered_set<std::string> mosaics;
    for (const PlaylistFile& file : playlists) {
        Album album;
        album.playlist = true;
        album.title = file.name;
        album.artist = "Playlist";
        std::unordered_set<std::int64_t> listed;
        std::vector<fs::path> covers;
        std::unordered_set<std::string> cover_albums;
        for (const fs::path& entry : file.entries) {
            auto found = by_path.find(entry.lexically_normal().string());
            if (found == by_path.end()) {
                found = by_path.find(normalized(entry));
            }
            if (found == by_path.end()) {
                ++album.missing_count;
                continue;
            }
            const Track& track = snapshot.tracks[found->second];
            if (!listed.insert(track.id).second) {
                continue;  // listed twice
            }
            album.track_ids.push_back(track.id);
            ++album.track_count;
            album.duration_ms += track.duration_ms;
            album.added_ns = album.track_count == 1 ? track.added_ns : std::max(album.added_ns, track.added_ns);
            // One cover per album, for the first four albums.
            if (covers.size() < 4 && !track.cover_path.empty() &&
                cover_albums.insert(track.album.empty() ? track.cover_path.string() : lowerAscii(track.album)).second) {
                covers.push_back(track.cover_path);
            }
        }
        if (!seen.insert({file.name, album.track_ids}).second) {
            continue;  // the same playlist again, such as a copy in another folder
        }
        album.id = "playlist-" + hexHash(file.name + '\x1f' + normalized(file.path));
        if (covers.size() == 1) {
            album.cover_path = covers.front();
        } else if (covers.size() > 1) {
            // Named after its contents, so a changed grid is a new file and covers aren't stale.
            std::string list;
            for (const fs::path& cover : covers) {
                list += cover.string() + '\n';
            }
            const fs::path mosaic = mosaic_dir / (hexHash(list) + ".mosaic");
            std::error_code error;
            if (!fs::exists(mosaic, error)) {
                fs::create_directories(mosaic_dir, error);
                std::ofstream(mosaic, std::ios::binary) << list;
            }
            mosaics.insert(mosaic.filename().string());
            album.cover_path = mosaic;
        }
        cards[lowerAscii(file.name)].push_back(std::move(album));
    }

    // Grids no playlist uses any more.
    std::error_code error;
    for (fs::directory_iterator it(mosaic_dir, error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() == ".mosaic" && mosaics.count(it->path().filename().string()) == 0) {
            std::error_code remove_error;
            fs::remove(it->path(), remove_error);
        }
    }

    // After Shuffle All and All Music.
    const auto first_album = std::find_if(snapshot.albums.begin(), snapshot.albums.end(), [](const Album& album) {
        return !album.shuffle_all && !album.all_music;
    });
    std::vector<Album> ordered;
    for (auto& entry : cards) {
        for (Album& album : entry.second) {
            ordered.push_back(std::move(album));
        }
    }
    snapshot.albums.insert(first_album, std::make_move_iterator(ordered.begin()), std::make_move_iterator(ordered.end()));
    if (!ordered.empty()) {
        spdlog::info("Music library: {} playlist(s)", ordered.size());
    }
}

}  // namespace music
