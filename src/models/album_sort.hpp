#pragma once

#include "core/music_types.hpp"
#include "models/app_settings.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace music {

class PlayHistory;

// Lowercases ASCII and drops a leading "The " so "The Beatles" sorts under B.
std::string artistSortKey(std::string_view artist);

// A release date as YYYYMMDD, with 00 for an unknown month or day, from tag text such as
// "2020", "2020-05", "2020-05-13T08:00", "2020/5/13", or "20200513". 0 without a year.
int parseReleaseDate(std::string_view text);
// The earlier of two release dates. Within one year, a date that names the month (and day)
// wins over one that doesn't, since it is the same release told more precisely.
int earlierReleaseDate(int current, int candidate);
// What an album sorts by for Release Date: its date, or its year when that is all it has.
int albumReleaseDate(const Album& album);

// Sorts the library albums in place. Shuffle All and All Music stay first and the
// setup guides stay last. Albums with an unknown date or play time always go last.
void sortAlbums(std::vector<Album>& albums, AlbumSort sort, bool descending, const PlayHistory* history);

}  // namespace music
