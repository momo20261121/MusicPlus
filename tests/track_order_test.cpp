#include "models/track_order.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

music::Track track(const std::string& title, const std::string& artist, const std::string& album, int number,
                   int release_date, std::int64_t mtime_ns, int disc = 0)
{
    music::Track result;
    result.title = title;
    result.artist = artist;
    result.album = album;
    result.track_number = number;
    result.disc_number = disc;
    result.release_date = release_date;
    result.mtime_ns = mtime_ns;
    result.added_ns = mtime_ns == 0 ? 0 : 1000 - mtime_ns;  // added in the opposite order
    result.path = "/music/" + album + "/" + title + ".flac";
    return result;
}

std::vector<std::string> titles(const std::vector<std::size_t>& indices, const std::vector<music::Track>& tracks)
{
    std::vector<std::string> result;
    for (const std::size_t index : indices) {
        result.push_back(tracks[index].title);
    }
    return result;
}

std::vector<std::size_t> sorted(const std::vector<music::Track>& tracks, music::TrackSort sort, bool descending)
{
    std::vector<std::size_t> indices;
    for (std::size_t index = 0; index < tracks.size(); ++index) {
        indices.push_back(index);
    }
    music::sortTracks(indices, tracks, sort, descending);
    return indices;
}

void testSortTracks()
{
    const std::vector<music::Track> tracks{
        track("Morning", "The Birds", "Dawn", 2, 20210305, 300),
        track("anthem", "Choir", "Voices", 1, 19990000, 100),
        track("Lullaby", "The Birds", "Dawn", 1, 20210305, 200),
        track("Untitled", "Zed", "Loose", 0, 0, 0),
    };
    using Titles = std::vector<std::string>;
    using music::TrackSort;

    require(titles(sorted(tracks, TrackSort::Title, false), tracks) ==
                Titles{"anthem", "Lullaby", "Morning", "Untitled"},
            "Title did not sort A to Z, ignoring case");
    require(titles(sorted(tracks, TrackSort::Title, true), tracks) ==
                Titles{"Untitled", "Morning", "Lullaby", "anthem"},
            "Title did not sort Z to A");
    require(titles(sorted(tracks, TrackSort::Artist, false), tracks) ==
                Titles{"Lullaby", "Morning", "anthem", "Untitled"},
            "Artist did not ignore \"The\" and keep track order within the album");
    require(titles(sorted(tracks, TrackSort::Artist, true), tracks) ==
                Titles{"Untitled", "anthem", "Lullaby", "Morning"},
            "Artist Z to A did not keep each album in track order");
    require(titles(sorted(tracks, TrackSort::Album, false), tracks) ==
                Titles{"Lullaby", "Morning", "Untitled", "anthem"},
            "Album did not sort by album, then track number");
    require(titles(sorted(tracks, TrackSort::ReleaseDate, false), tracks) ==
                Titles{"anthem", "Lullaby", "Morning", "Untitled"},
            "Release date did not sort oldest first with unknown dates last");
    require(titles(sorted(tracks, TrackSort::ReleaseDate, true), tracks) ==
                Titles{"Lullaby", "Morning", "anthem", "Untitled"},
            "Release date newest first did not keep unknown dates last");
    require(titles(sorted(tracks, TrackSort::DateModified, true), tracks) ==
                Titles{"Morning", "Lullaby", "anthem", "Untitled"},
            "Date modified did not sort newest first");
    require(titles(sorted(tracks, TrackSort::DateAdded, true), tracks) ==
                Titles{"anthem", "Lullaby", "Morning", "Untitled"},
            "Date added did not sort by when the file was found");

    std::vector<music::Track> untagged = tracks;
    untagged.push_back(track("Memo", "", "", 0, 0, 50));
    require(titles(sorted(untagged, TrackSort::Artist, true), untagged).back() == "Memo",
            "a track without an artist did not go last in Z to A");
    require(titles(sorted(untagged, TrackSort::Album, false), untagged).back() == "Memo",
            "a track without an album did not go last in A to Z");
}

void testAlbumTrackNumbers()
{
    using Numbers = std::vector<std::string>;
    const music::Track first = track("A", "X", "Album", 3, 0, 0);
    const music::Track second = track("B", "X", "Album", 11, 0, 0);
    require(music::albumTrackNumbers({&first, &second}) == Numbers{"03", "11"}, "tagged numbers were not shown");

    const music::Track untagged = track("C", "X", "Album", 0, 0, 0);
    require(music::albumTrackNumbers({&first, &untagged}) == Numbers{"01", "02"},
            "an album with an untagged track did not count from 01");

    const music::Track disc_one = track("D", "X", "Album", 9, 0, 0, 1);
    const music::Track disc_two = track("E", "X", "Album", 1, 0, 0, 2);
    require(music::albumTrackNumbers({&disc_one, &disc_two}) == Numbers{"1-09", "2-01"},
            "a two-disc album did not show the disc");
    const music::Track only_disc = track("F", "X", "Album", 4, 0, 0, 1);
    require(music::albumTrackNumbers({&first, &only_disc}) == Numbers{"03", "04"},
            "one disc, tagged or not, should not show the disc");
    require(music::albumTrackNumbers({}).empty(), "an empty album had numbers");
}

void testFormatReleaseDate()
{
    require(music::formatReleaseDate(20210305) == "March 5, 2021", "a full date was not written out");
    require(music::formatReleaseDate(20211200) == "December 2021", "a month without a day was not written out");
    require(music::formatReleaseDate(20210000) == "2021", "a year alone was not shown as the year");
    require(music::formatReleaseDate(0).empty(), "an unknown date was not empty");
}

}  // namespace

int main()
{
    testSortTracks();
    testAlbumTrackNumbers();
    testFormatReleaseDate();
    std::cout << "track order tests passed\n";
    return 0;
}
