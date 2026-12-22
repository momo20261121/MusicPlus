#pragma once

#include "core/music_types.hpp"
#include "models/app_settings.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace music {

// Sorts `indices`, positions in `tracks`, for All Music. Descending reverses only the sort's
// own key: within one artist, album, or date, tracks keep album and track order. Tracks with no
// artist, album, or date, whichever the sort uses, always go last.
void sortTracks(std::vector<std::size_t>& indices, const std::vector<Track>& tracks, TrackSort sort, bool descending);

// The numbers an album's rows show, in list order: the tagged track numbers when every track has
// one, such as "07", with the disc first on albums with more than one disc, such as "2-07".
// Otherwise the rows count from "01".
std::vector<std::string> albumTrackNumbers(const std::vector<const Track*>& tracks);

// A release date as YYYYMMDD, with 00 for an unknown month or day, as "March 5, 2021",
// "March 2021", or "2021". Empty when unknown.
std::string formatReleaseDate(int release_date);

}  // namespace music
