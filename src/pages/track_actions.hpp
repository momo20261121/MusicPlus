#pragma once

#include "core/music_types.hpp"
#include "input/key_map.hpp"
#include "pages/app_context.hpp"

#include <string>
#include <vector>

namespace music {

// What a long press offers for a track in the track list or in Search results: queue it, and
// with `go_to`, Go to Song (the track in its album) and Go to Album (its cover in Cover Flow).
// Left out where the album is already on screen.
std::vector<Command> trackActions(AppContext& app, const Track& track, bool go_to);

// Play Next (`next`) or Add to Queue, with a note saying what happened. Into an empty queue,
// the tracks start playing.
void queueTracks(AppContext& app, const std::vector<Track>& tracks, const std::string& source, bool next);
void queueTrack(AppContext& app, const Track& track, bool next);

}  // namespace music
