#include "models/music_library_model.hpp"
#include "models/playback_model.hpp"
#include "view_models/queue_view_model.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

// Restoring drops entries whose files are gone, so the tracks need files.
const std::filesystem::path kMusicDir = std::filesystem::temp_directory_path() / "music-queue-view-model-test";

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

music::Track track(std::int64_t id)
{
    music::Track result;
    result.id = id;
    result.path = kMusicDir / (std::to_string(id) + ".mp3");
    std::ofstream(result.path).put('\0');
    result.title = "Track " + std::to_string(id);
    result.duration_ms = 61'000;
    return result;
}

// A restored queue stays paused without opening audio, so the test needs no sound device.
void restore(music::PlaybackModel& playback, std::size_t current)
{
    music::PlayQueue source;
    source.replace({track(1), track(2), track(3), track(4)}, current, "Album");
    playback.restoreQueue({source.state(), 0});
}

std::uint64_t entryId(const music::PlaybackModel& playback, std::size_t index)
{
    return playback.queue().entries()[index].id;
}

void testContent()
{
    music::MusicLibraryModel library({});
    music::PlaybackModel playback;
    restore(playback, 1);
    music::QueueViewModel queue(library, playback);
    queue.onEnter();

    require(queue.selectedIndex() == 1, "the queue did not open on the current track");
    require(queue.playingKey() == entryId(playback, 1), "the playing row is not the current entry");
    const music::TrackListContent content = queue.content();
    require(content.rows.size() == 4 && content.subtitle == "In order  •  4 songs" && !content.cover,
            "the queue header is wrong");
    require(content.rows[0].dimmed && !content.rows[1].dimmed && !content.rows[3].dimmed,
            "only tracks before the current one should look played");
    require(content.rows[2].number == "03" && content.rows[2].title == "Track 3" && content.rows[2].duration == "1:01",
            "a queue row is wrong");
    require(!queue.headerSelectable(), "the queue header should not be a row");
}

void testEditsKeepTheSelection()
{
    music::MusicLibraryModel library({});
    music::PlaybackModel playback;
    restore(playback, 0);
    music::QueueViewModel queue(library, playback);
    queue.onEnter();
    require(queue.currentSelected(), "the queue did not open on the current track");

    queue.moveSelection(2);
    const std::uint64_t moved = queue.selectedEntry()->id;
    const std::uint64_t revision = queue.contentRevision();
    playback.moveEntryToNext(moved);
    queue.update(0.0f);
    require(queue.contentRevision() != revision, "an edit did not change the content");
    require(queue.selectedIndex() == 1 && queue.selectedEntry()->id == moved,
            "the selection did not follow the moved track");
    require(!queue.currentSelected(), "the current track should not look selected");
    queue.selectCurrent();
    require(queue.selectedIndex() == 0 && queue.currentSelected(), "Go to the playing track did not select it");

    queue.moveSelection(10);
    playback.removeEntry(queue.selectedEntry()->id);
    queue.update(0.0f);
    require(playback.queue().entries().size() == 3 && queue.selectedIndex() == 2,
            "removing the last row did not select the row above");

    playback.clearQueue(true);
    queue.update(0.0f);
    require(playback.queue().entries().size() == 1 && queue.currentSelected(),
            "Clear did not keep only the playing track");
    playback.clearQueue(false);
    queue.update(0.0f);
    require(playback.queue().empty() && !queue.selectedEntry(), "Clear did not empty a paused queue");
}

}  // namespace

int main()
{
    std::filesystem::create_directories(kMusicDir);
    testContent();
    testEditsKeepTheSelection();
    std::filesystem::remove_all(kMusicDir);
    std::cout << "queue view model tests passed\n";
    return 0;
}
