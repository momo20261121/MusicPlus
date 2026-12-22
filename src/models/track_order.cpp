#include "models/track_order.hpp"

#include "models/album_sort.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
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

std::string twoDigits(int number) { return number < 10 ? "0" + std::to_string(number) : std::to_string(number); }

int trackReleaseDate(const Track& track)
{
    if (track.release_date > 0) {
        return track.release_date;
    }
    return track.year > 0 ? track.year * 10000 : 0;
}

// Keys worked out once per track, so sorting thousands of tracks stays quick on the device.
struct SortEntry {
    std::size_t index;
    std::string title;
    std::string artist;
    std::string album;
    std::int64_t value;  // release date or file time; 0 when unknown
    int disc;
    int number;
    std::string path;
};

}  // namespace

void sortTracks(std::vector<std::size_t>& indices, const std::vector<Track>& tracks, TrackSort sort, bool descending)
{
    std::vector<SortEntry> entries;
    entries.reserve(indices.size());
    for (const std::size_t index : indices) {
        const Track& track = tracks[index];
        std::int64_t value = 0;
        if (sort == TrackSort::ReleaseDate) {
            value = trackReleaseDate(track);
        } else if (sort == TrackSort::DateAdded) {
            value = track.added_ns;
        } else if (sort == TrackSort::DateModified) {
            value = track.mtime_ns;
        }
        entries.push_back({index, lowerAscii(displayTitle(track)),
                           artistSortKey(track.artist.empty() ? track.album_artist : track.artist),
                           lowerAscii(track.album), value, track.disc_number, track.track_number,
                           track.path.string()});
    }

    // Album order: by album, then disc and track number, as albums list their tracks.
    const auto album_order = [](const SortEntry& a, const SortEntry& b) {
        return std::tie(a.album, a.artist, a.disc, a.number, a.title, a.path) <
               std::tie(b.album, b.artist, b.disc, b.number, b.title, b.path);
    };
    // Compares the sort's own key: -1, 0, or 1.
    const auto primary = [sort](const SortEntry& a, const SortEntry& b) {
        const auto compare = [](const auto& x, const auto& y) { return x < y ? -1 : y < x ? 1 : 0; };
        switch (sort) {
            case TrackSort::Title: return compare(a.title, b.title);
            case TrackSort::Artist: return compare(a.artist, b.artist);
            case TrackSort::Album: return compare(a.album, b.album);
            case TrackSort::ReleaseDate:
            case TrackSort::DateAdded:
            case TrackSort::DateModified: return compare(a.value, b.value);
        }
        return 0;
    };
    // Unknown artists, albums, and dates go last in both directions.
    const auto unknown = [sort](const SortEntry& entry) {
        switch (sort) {
            case TrackSort::Title: return false;
            case TrackSort::Artist: return entry.artist.empty();
            case TrackSort::Album: return entry.album.empty();
            case TrackSort::ReleaseDate:
            case TrackSort::DateAdded:
            case TrackSort::DateModified: return entry.value == 0;
        }
        return false;
    };

    std::sort(entries.begin(), entries.end(), [&](const SortEntry& a, const SortEntry& b) {
        if (unknown(a) != unknown(b)) {
            return unknown(b);
        }
        const int order = primary(a, b);
        if (order != 0) {
            return descending ? order > 0 : order < 0;
        }
        if (sort == TrackSort::Title) {
            return std::tie(a.artist, a.album, a.path) < std::tie(b.artist, b.album, b.path);
        }
        return album_order(a, b);
    });

    for (std::size_t row = 0; row < entries.size(); ++row) {
        indices[row] = entries[row].index;
    }
}

std::vector<std::string> albumTrackNumbers(const std::vector<const Track*>& tracks)
{
    std::vector<std::string> numbers;
    numbers.reserve(tracks.size());
    const bool all_tagged = !tracks.empty() && std::all_of(tracks.begin(), tracks.end(), [](const Track* track) {
        return track && track->track_number > 0;
    });
    if (!all_tagged) {
        for (std::size_t row = 0; row < tracks.size(); ++row) {
            numbers.push_back(twoDigits(static_cast<int>(row + 1)));
        }
        return numbers;
    }
    // An untagged disc counts as disc 1.
    const auto disc = [](const Track* track) { return std::max(1, track->disc_number); };
    std::set<int> discs;
    for (const Track* track : tracks) {
        discs.insert(disc(track));
    }
    for (const Track* track : tracks) {
        std::string number = twoDigits(track->track_number);
        numbers.push_back(discs.size() > 1 ? std::to_string(disc(track)) + "-" + number : number);
    }
    return numbers;
}

std::string formatReleaseDate(int release_date)
{
    static constexpr std::array<const char*, 12> kMonths{"January", "February", "March",     "April",
                                                         "May",     "June",     "July",      "August",
                                                         "September", "October", "November", "December"};
    const int year = release_date / 10000;
    if (year <= 0) {
        return {};
    }
    const int month = release_date / 100 % 100;
    const int day = release_date % 100;
    if (month < 1 || month > 12) {
        return std::to_string(year);
    }
    const std::string month_name = kMonths[static_cast<std::size_t>(month - 1)];
    if (day < 1) {
        return month_name + " " + std::to_string(year);
    }
    return month_name + " " + std::to_string(day) + ", " + std::to_string(year);
}

}  // namespace music
