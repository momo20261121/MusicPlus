#include "models/playlists.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

namespace {

namespace fs = std::filesystem;

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void write(const fs::path& path, const std::string& text)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

music::Track track(std::int64_t id, const fs::path& path, const std::string& album, const fs::path& cover)
{
    music::Track result;
    result.id = id;
    result.path = path;
    result.album = album;
    result.cover_path = cover;
    result.duration_ms = 1000;
    return result;
}

}  // namespace

int main()
{
    const fs::path root = fs::temp_directory_path() / ("music_playlists_test_" + std::to_string(std::rand()));
    fs::remove_all(root);
    const fs::path music = root / "Music";
    const fs::path a = music / "Downloaded" / "A Song.mp3";
    const fs::path b = music / "Downloaded" / "B Song.mp3";
    const fs::path c = music / "Other" / "C Song.mp3";
    for (const auto& file : {a, b, c}) {
        write(file, "");
    }

    write(music / "Downloaded" / "Mix.m3u8", "\xEF\xBB\xBF#EXTM3U\n#PLAYLIST:Heavy Rotation\n#EXTINF:10,A\n"
                                              "A Song.mp3\r\n..\\Other\\C Song.mp3\nfile://" +
                                                 (music / "Downloaded" / "B%20Song.mp3").string() +
                                                 "\nhttp://example.com/stream\nGone.mp3\nA Song.mp3\n");
    // The same playlist in another folder, pointing back at the same files.
    write(music / "downloader" / "Mix.m3u8", "#EXTM3U\n#PLAYLIST:Heavy Rotation\n../Downloaded/A Song.mp3\n"
                                             "../Other/C Song.mp3\n../Downloaded/B Song.mp3\n");
    write(music / "Short.m3u", "Downloaded/B Song.mp3\n");

    const auto mix = music::readPlaylist(music / "Downloaded" / "Mix.m3u8");
    require(mix && mix->name == "Heavy Rotation", "the #PLAYLIST name was not read past a byte order mark");
    require(mix->entries.size() == 5, "comments and stream URLs were not skipped");
    require(mix->entries[1].lexically_normal() == c.lexically_normal(), "a Windows-style relative path did not resolve");
    require(mix->entries[2] == music / "Downloaded" / "B Song.mp3", "a file:// URL was not decoded");
    require(music::isPlaylistPath("x.M3U8") && !music::isPlaylistPath("x.mp3"), "playlist extensions were wrong");

    music::LibrarySnapshot snapshot;
    snapshot.tracks = {track(1, a, "First", root / "first.jpg"), track(2, b, "Second", root / "second.jpg"),
                       track(3, c, "First", root / "first.jpg")};
    music::Album shuffle_all;
    shuffle_all.shuffle_all = true;
    music::Album all_music;
    all_music.all_music = true;
    music::Album album;
    album.title = "First";
    snapshot.albums = {shuffle_all, all_music, album};

    std::vector<music::PlaylistFile> files;
    for (const auto& path : {music / "Downloaded" / "Mix.m3u8", music / "downloader" / "Mix.m3u8", music / "Short.m3u"}) {
        files.push_back(*music::readPlaylist(path));
    }
    music::addPlaylists(snapshot, files, root / "cache");

    require(snapshot.albums.size() == 5, "the copy in another folder was not merged");
    const music::Album& heavy = snapshot.albums[2];
    require(heavy.playlist && heavy.title == "Heavy Rotation" && snapshot.albums[3].title == "Short",
            "playlists did not follow All Music by name");
    require(heavy.track_ids == std::vector<std::int64_t>{1, 3, 2}, "playlist tracks were not in file order");
    require(heavy.missing_count == 1 && heavy.track_count == 3, "a missing file was not counted");
    require(heavy.cover_path.extension() == ".mosaic" && fs::exists(heavy.cover_path),
            "a playlist of two albums did not get a cover grid");
    std::ifstream mosaic(heavy.cover_path);
    std::string first_cover, second_cover, extra;
    std::getline(mosaic, first_cover);
    std::getline(mosaic, second_cover);
    require(first_cover == (root / "first.jpg").string() && second_cover == (root / "second.jpg").string() &&
                !std::getline(mosaic, extra),
            "the grid did not list each album's cover once");
    require(snapshot.albums[3].cover_path == root / "second.jpg", "a one-album playlist did not use that cover");

    fs::remove_all(root);
    std::cout << "playlist tests passed\n";
    return 0;
}
