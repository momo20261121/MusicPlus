#include "pages/track_actions.hpp"

namespace music {
namespace {

void noteQueued(AppContext& app, bool was_empty, bool next)
{
    app.showNote(was_empty ? "Now playing" : next ? "Plays next" : "Added to the queue");
}

}  // namespace

std::vector<Command> trackActions(AppContext& app, const Track& track, bool go_to)
{
    std::vector<Command> actions{
        {"Play Next", [&app, track] { queueTrack(app, track, true); }, {}},
        {"Add to Queue", [&app, track] { queueTrack(app, track, false); }, {}},
    };
    if (go_to) {
        actions.push_back({"Go to Song", [&app, track] { app.goToSong(track); }, {}});
        actions.push_back({"Go to Album", [&app, track] { app.goToAlbum(track); }, {}});
    }
    return actions;
}

void queueTracks(AppContext& app, const std::vector<Track>& tracks, const std::string& source, bool next)
{
    if (tracks.empty()) {
        return;
    }
    PlaybackModel& playback = app.playback();
    const bool was_empty = playback.queue().empty();
    if (next) {
        playback.playNext(tracks, source);
    } else {
        playback.addToQueue(tracks, source);
    }
    noteQueued(app, was_empty, next);
}

void queueTrack(AppContext& app, const Track& track, bool next)
{
    PlaybackModel& playback = app.playback();
    const bool was_empty = playback.queue().empty();
    if (next) {
        playback.playNext(track);
    } else {
        playback.addToQueue(track);
    }
    noteQueued(app, was_empty, next);
}

}  // namespace music
