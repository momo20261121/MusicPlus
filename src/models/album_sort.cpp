#include "models/album_sort.hpp"

#include "models/play_history.hpp"

#include <algorithm>
#include <cstdint>
#include <tuple>

namespace music {
namespace {

std::string lowerAscii(std::string_view value)
{
    std::string result(value);
    for (char& character : result) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return result;
}

// Playlists follow Shuffle All and All Music, in the order the library gives them (by name).
bool pinnedFirst(const Album& album) { return album.shuffle_all || album.all_music || album.playlist; }

bool pinnedLast(const Album& album) { return album.guide_topic != GuideTopic::None; }

struct SortEntry {
    Album* album;
    std::string title;
    std::string artist;
    std::int64_t value;  // release date, play time, or added time; 0 when unknown
};

// Reads up to `digits` digits from `text` at `pos`; -1 when there are none.
int readNumber(std::string_view text, std::size_t& pos, std::size_t digits)
{
    int value = 0;
    std::size_t count = 0;
    while (pos < text.size() && count < digits && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        ++pos;
        ++count;
    }
    return count == 0 ? -1 : value;
}

}  // namespace

int parseReleaseDate(std::string_view text)
{
    std::size_t pos = text.find_first_not_of(" \t");
    if (pos == std::string_view::npos) {
        return 0;
    }
    const std::size_t start = pos;
    const int year = readNumber(text, pos, 4);
    if (year <= 0 || pos - start != 4) {
        return 0;
    }
    const bool compact = pos < text.size() && text[pos] >= '0' && text[pos] <= '9';  // 20200513
    const auto part = [&](int low, int high) {
        if (!compact) {
            if (pos >= text.size() || (text[pos] != '-' && text[pos] != '/' && text[pos] != '.')) {
                return 0;
            }
            ++pos;
        }
        const std::size_t before = pos;
        const int value = readNumber(text, pos, 2);
        if (compact && pos - before != 2) {
            return 0;
        }
        return value >= low && value <= high ? value : 0;
    };
    const int month = part(1, 12);
    const int day = month > 0 ? part(1, 31) : 0;
    return year * 10000 + month * 100 + day;
}

int earlierReleaseDate(int current, int candidate)
{
    if (candidate <= 0) {
        return current;
    }
    if (current <= 0) {
        return candidate;
    }
    if (current / 10000 != candidate / 10000) {
        return std::min(current, candidate);
    }
    const int current_month = current / 100 % 100;
    const int candidate_month = candidate / 100 % 100;
    if (current_month == 0 || candidate_month == 0) {
        return current_month == 0 ? candidate : current;
    }
    if (current_month == candidate_month && (current % 100 == 0 || candidate % 100 == 0)) {
        return current % 100 == 0 ? candidate : current;
    }
    return std::min(current, candidate);
}

int albumReleaseDate(const Album& album)
{
    if (album.release_date > 0) {
        return album.release_date;
    }
    return album.year > 0 ? album.year * 10000 : 0;
}

std::string artistSortKey(std::string_view artist)
{
    std::string key = lowerAscii(artist);
    constexpr std::string_view kArticle = "the ";
    if (key.size() > kArticle.size() && key.compare(0, kArticle.size(), kArticle) == 0) {
        key.erase(0, kArticle.size());
    }
    return key;
}

void sortAlbums(std::vector<Album>& albums, AlbumSort sort, bool descending, const PlayHistory* history)
{
    const auto first = std::stable_partition(albums.begin(), albums.end(), pinnedFirst);
    const auto last = std::stable_partition(first, albums.end(), [](const Album& album) { return !pinnedLast(album); });

    std::vector<SortEntry> entries;
    entries.reserve(static_cast<std::size_t>(std::distance(first, last)));
    for (auto album = first; album != last; ++album) {
        std::int64_t value = 0;
        switch (sort) {
            case AlbumSort::Year: value = albumReleaseDate(*album); break;
            case AlbumSort::RecentlyPlayed: value = history ? history->lastPlayed(album->id) : 0; break;
            case AlbumSort::RecentlyAdded: value = album->added_ns; break;
            case AlbumSort::Title:
            case AlbumSort::Artist: break;
        }
        entries.push_back({&*album, lowerAscii(album->title), artistSortKey(album->artist), value});
    }

    const auto by_title = [](const SortEntry& a, const SortEntry& b) {
        return std::tie(a.title, a.artist, a.album->id) < std::tie(b.title, b.artist, b.album->id);
    };
    const auto by_artist = [](const SortEntry& a, const SortEntry& b) {
        // Within one artist, keep albums in release order, then by title.
        const int a_date = albumReleaseDate(*a.album) > 0 ? albumReleaseDate(*a.album) : INT32_MAX;
        const int b_date = albumReleaseDate(*b.album) > 0 ? albumReleaseDate(*b.album) : INT32_MAX;
        return std::tie(a.artist, a_date, a.title, a.album->id) < std::tie(b.artist, b_date, b.title, b.album->id);
    };

    std::sort(entries.begin(), entries.end(), [&](const SortEntry& a, const SortEntry& b) {
        switch (sort) {
            case AlbumSort::Title: return descending ? by_title(b, a) : by_title(a, b);
            case AlbumSort::Artist: return descending ? by_artist(b, a) : by_artist(a, b);
            case AlbumSort::Year:
            case AlbumSort::RecentlyPlayed:
            case AlbumSort::RecentlyAdded:
                if ((a.value == 0) != (b.value == 0)) {
                    return b.value == 0;  // Unknown values go last in both directions.
                }
                if (a.value != b.value) {
                    return descending ? a.value > b.value : a.value < b.value;
                }
                return by_artist(a, b);
        }
        return by_title(a, b);
    });

    std::vector<Album> sorted;
    sorted.reserve(entries.size());
    for (const auto& entry : entries) {
        sorted.push_back(std::move(*entry.album));
    }
    std::move(sorted.begin(), sorted.end(), first);
}

}  // namespace music
