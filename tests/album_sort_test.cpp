#include "models/album_sort.hpp"
#include "models/play_history.hpp"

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

music::Album album(const std::string& id, const std::string& title, const std::string& artist, int year,
                   std::int64_t added_ns)
{
    music::Album result;
    result.id = id;
    result.title = title;
    result.artist = artist;
    result.year = year;
    result.added_ns = added_ns;
    return result;
}

std::vector<music::Album> library()
{
    music::Album shuffle_all;
    shuffle_all.id = "shuffle-all";
    shuffle_all.shuffle_all = true;
    music::Album all_music;
    all_music.id = "all-music";
    all_music.all_music = true;
    music::Album guide;
    guide.id = "guide";
    guide.guide_topic = music::GuideTopic::AddMusic;
    // The library model emits pinned cards first and guides last; mix them up here.
    return {guide,
            album("abbey", "Abbey Road", "The Beatles", 1969, 300),
            shuffle_all,
            album("blue", "Blue", "Joni Mitchell", 1971, 100),
            album("unknown", "Mystery", "Anonymous", 0, 0),
            all_music,
            album("help", "help!", "The Beatles", 1965, 200),
            album("kind", "Kind of Blue", "Miles Davis", 1959, 400)};
}

std::string order(const std::vector<music::Album>& albums)
{
    std::string result;
    for (const auto& item : albums) {
        result += (result.empty() ? "" : " ") + item.id;
    }
    return result;
}

void requireOrder(music::AlbumSort sort, bool descending, const music::PlayHistory* history,
                  const std::string& expected, const char* message)
{
    auto albums = library();
    music::sortAlbums(albums, sort, descending, history);
    if (order(albums) != expected) {
        std::cerr << "got:      " << order(albums) << "\nexpected: " << expected << '\n';
    }
    require(order(albums) == expected, message);
}

void testReleaseDates()
{
    using music::parseReleaseDate;
    require(parseReleaseDate("2020") == 20200000, "a year alone was not read");
    require(parseReleaseDate("2020-05") == 20200500, "a year and month were not read");
    require(parseReleaseDate(" 2020-05-13T08:00:00") == 20200513, "an ISO date and time was not read");
    require(parseReleaseDate("2020/5/13") == 20200513, "a slash date was not read");
    require(parseReleaseDate("20200513") == 20200513, "a compact date was not read");
    require(parseReleaseDate("2020-13-01") == 20200000, "an impossible month was kept");
    require(parseReleaseDate("2020-02-40") == 20200200, "an impossible day was kept");
    require(parseReleaseDate("") == 0 && parseReleaseDate("May 2020") == 0 && parseReleaseDate("99") == 0,
            "text without a leading year gave a date");

    using music::earlierReleaseDate;
    require(earlierReleaseDate(0, 20200513) == 20200513, "the first date was not taken");
    require(earlierReleaseDate(20200513, 0) == 20200513, "an unknown date replaced a known one");
    require(earlierReleaseDate(20210101, 20191231) == 20191231, "the earlier year did not win");
    require(earlierReleaseDate(20200000, 20200513) == 20200513, "a precise date lost to its bare year");
    require(earlierReleaseDate(20200513, 20200500) == 20200513, "a precise date lost to its month");
    require(earlierReleaseDate(20200513, 20200302) == 20200302, "the earlier date in a year did not win");

    // Albums from one year sort by month and day; a bare year sorts before its dated releases.
    std::vector<music::Album> albums = {album("june", "June", "A", 2020, 0), album("march", "March", "B", 2020, 0),
                                        album("year", "Year", "C", 2020, 0), album("old", "Old", "D", 2019, 0)};
    albums[0].release_date = 20200601;
    albums[1].release_date = 20200315;
    music::sortAlbums(albums, music::AlbumSort::Year, false, nullptr);
    require(order(albums) == "old year march june", "release dates did not sort by month and day");
}

void testSorts()
{
    require(music::artistSortKey("The Beatles") == "beatles", "leading The was not ignored");
    require(music::artistSortKey("The") == "the", "an artist named The lost its name");
    require(music::artistSortKey("Theory") == "theory", "The prefix matched inside a word");

    using music::AlbumSort;
    requireOrder(AlbumSort::Title, false, nullptr,
                 "shuffle-all all-music abbey blue help kind unknown guide", "title A to Z is wrong");
    requireOrder(AlbumSort::Title, true, nullptr,
                 "shuffle-all all-music unknown kind help blue abbey guide", "title Z to A is wrong");
    // The Beatles sort under B, and their albums stay in release order.
    requireOrder(AlbumSort::Artist, false, nullptr,
                 "shuffle-all all-music unknown help abbey blue kind guide", "artist A to Z is wrong");
    requireOrder(AlbumSort::Year, false, nullptr,
                 "shuffle-all all-music kind help abbey blue unknown guide", "oldest first is wrong");
    requireOrder(AlbumSort::Year, true, nullptr,
                 "shuffle-all all-music blue abbey help kind unknown guide", "newest first is wrong");
    requireOrder(AlbumSort::RecentlyAdded, true, nullptr,
                 "shuffle-all all-music kind abbey help blue unknown guide", "recently added is wrong");

    music::PlayHistory history;
    history.record("blue", 1000);
    history.record("help", 3000);
    history.record("abbey", 2000);
    requireOrder(AlbumSort::RecentlyPlayed, true, &history,
                 "shuffle-all all-music help abbey blue unknown kind guide", "recently played is wrong");
    requireOrder(AlbumSort::RecentlyPlayed, false, &history,
                 "shuffle-all all-music blue abbey help unknown kind guide",
                 "never-played albums did not stay last when ascending");
}

void testPlayHistory()
{
    music::PlayHistory history;
    const auto start = history.revision();
    history.record("", 5);
    require(history.revision() == start, "an empty album id was recorded");
    history.record("a", 5);
    history.record("a", 5);
    require(history.revision() == start + 1, "an unchanged time bumped the revision");
    require(history.lastPlayed("a") == 5 && history.lastPlayed("b") == 0, "lastPlayed is wrong");

    const auto parsed = music::PlayHistory::parse("b\t20\r\na\t10\nbad line\n\t7\nc\tnope\nd\t-3\n");
    require(parsed.size() == 2 && parsed.at("a") == 10 && parsed.at("b") == 20, "history parse is wrong");
    require(music::PlayHistory::serialize(parsed) == "a\t10\nb\t20\n", "history serialize is not sorted");
}

}  // namespace

int main()
{
    testSorts();
    testReleaseDates();
    testPlayHistory();
    std::cout << "album sort tests passed\n";
    return 0;
}
