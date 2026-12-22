#include "models/play_queue.hpp"
#include "models/play_queue_store.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

using music::PlayQueue;
using music::RepeatMode;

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
    result.path = "/music/" + std::to_string(id) + ".mp3";
    result.title = "Track " + std::to_string(id);
    return result;
}

std::vector<music::Track> album(std::int64_t first, std::int64_t count)
{
    std::vector<music::Track> tracks;
    for (std::int64_t id = first; id < first + count; ++id) {
        tracks.push_back(track(id));
    }
    return tracks;
}

std::vector<std::int64_t> album_ids(std::int64_t first, std::int64_t last)
{
    std::vector<std::int64_t> ids;
    for (std::int64_t id = first; id <= last; ++id) {
        ids.push_back(id);
    }
    return ids;
}

std::vector<std::int64_t> order(const PlayQueue& queue)
{
    std::vector<std::int64_t> ids;
    for (const auto& entry : queue.entries()) {
        ids.push_back(entry.track.id);
    }
    return ids;
}

std::int64_t currentId(const PlayQueue& queue) { return queue.current() ? queue.current()->track.id : 0; }

void testNavigation()
{
    PlayQueue queue;
    queue.replace(album(1, 3), 1, "Album");
    require(currentId(queue) == 2 && queue.sourceName() == "Album", "replace did not start at 2");
    require(queue.hasSource(album(1, 3)) && !queue.hasSource(album(1, 2)), "the source list was not recognized");

    require(queue.advance(true)->track.id == 3, "an automatic advance did not play the next track");
    require(queue.advance(true) == nullptr, "Repeat Off did not stop after the last track");
    require(queue.advance(false)->track.id == 1, "a manual next did not wrap to the first track");
    require(queue.retreat()->track.id == 3, "previous did not wrap to the last track");

    queue.setRepeat(RepeatMode::One);
    require(queue.advance(true)->track.id == 3, "Repeat One did not repeat");
    require(queue.advance(false)->track.id == 1, "a manual next in Repeat One did not move on");
    queue.setRepeat(RepeatMode::All);
    queue.retreat();
    require(queue.advance(true)->track.id == 1, "Repeat All did not wrap");

    // 5 cycles Repeat through Off, All, and One, and Shuffle is separate from it.
    queue.setRepeat(RepeatMode::Off);
    queue.cycleRepeat();
    require(queue.repeat() == RepeatMode::All, "Repeat did not go from Off to All");
    queue.cycleRepeat();
    require(queue.repeat() == RepeatMode::One, "Repeat did not go from All to One");
    queue.cycleRepeat();
    require(queue.repeat() == RepeatMode::Off, "Repeat did not go from One to Off");

    PlayQueue shuffled;
    shuffled.seed(3);
    shuffled.replace(album(1, 3), 0, "Album");
    shuffled.setShuffle(true);
    shuffled.setRepeat(RepeatMode::One);
    const std::int64_t first = currentId(shuffled);
    require(shuffled.shuffle() && shuffled.advance(true)->track.id == first, "Repeat One did not repeat in Shuffle");
    shuffled.setRepeat(RepeatMode::Off);
    shuffled.advance(true);
    shuffled.advance(true);
    require(shuffled.advance(true) == nullptr, "Shuffle without Repeat did not stop after the last track");
}

void testPeekAdvance()
{
    PlayQueue queue;
    require(queue.peekAdvance(true) == nullptr, "an empty queue had a next entry");
    queue.replace(album(1, 2), 0, "Album");
    const std::uint64_t revision = queue.revision();
    require(queue.peekAdvance(true)->track.id == 2 && currentId(queue) == 1 && queue.revision() == revision,
            "peeking moved the queue");
    queue.advance(true);
    require(queue.peekAdvance(true) == nullptr, "Repeat Off peeked past the last track");
    require(queue.peekAdvance(false)->track.id == 1, "a manual peek did not wrap");
    queue.setRepeat(RepeatMode::One);
    require(queue.peekAdvance(true)->track.id == 2, "Repeat One did not peek the same track");
}

void testMove()
{
    PlayQueue queue;
    queue.replace(album(1, 4), 1, "Album");  // 1 [2] 3 4
    const auto ids = [&queue] {
        std::vector<std::int64_t> result;
        for (const auto& entry : queue.entries()) {
            result.push_back(entry.track.id);
        }
        return result;
    };
    const std::uint64_t four = queue.entries()[3].id;
    require(queue.move(four, -1) && ids() == std::vector<std::int64_t>{1, 2, 4, 3}, "moving up did not swap");
    require(queue.move(four, -1) && ids() == std::vector<std::int64_t>{1, 4, 2, 3} && currentId(queue) == 2,
            "moving past the current entry lost it");
    require(!queue.move(queue.entries()[0].id, -1), "moving past the top did something");
    const std::uint64_t two = queue.entries()[2].id;
    require(queue.move(two, 5) && ids() == std::vector<std::int64_t>{1, 4, 3, 2} && currentId(queue) == 2,
            "the current entry did not stay current as it moved");
}

void testPreviousRestarts()
{
    PlayQueue queue;
    require(!queue.previousRestarts(9000), "an empty queue asked to restart");
    queue.replace(album(1, 3), 1, "Album");
    require(!queue.previousRestarts(PlayQueue::kRestartAfterMs - 1), "a track just started did not go back");
    require(queue.previousRestarts(PlayQueue::kRestartAfterMs), "a track played 5 s did not restart");
    queue.retreat();
    require(queue.previousRestarts(0), "the first track with Repeat off did not restart");
    queue.setRepeat(RepeatMode::All);
    require(!queue.previousRestarts(0), "the first track with Repeat All did not go back to the last");
}

void testEdits()
{
    PlayQueue queue;
    queue.replace(album(1, 4), 0, "Album");
    queue.playNext(track(10));
    queue.addToQueue(track(11));
    queue.playNext(track(12));
    require(order(queue) == std::vector<std::int64_t>{1, 12, 10, 11, 2, 3, 4},
            "Play Next and Add to Queue did not land in the right places");

    const auto id_of = [&queue](std::int64_t track_id) {
        for (const auto& entry : queue.entries()) {
            if (entry.track.id == track_id) {
                return entry.id;
            }
        }
        return std::uint64_t{0};
    };
    require(queue.remove(id_of(1)) && currentId(queue) == 12, "removing the current entry did not move to the next");
    require(!queue.remove(id_of(3)) && currentId(queue) == 12, "removing another entry changed the current one");

    PlayQueue empty;
    empty.addToQueue(track(7));
    require(currentId(empty) == 7 && empty.entries().front().added(), "adding to an empty queue did not start it");
    require(empty.remove(empty.entries().front().id) && empty.current() == nullptr && empty.empty(),
            "removing the last entry left something current");
}

void testMoveToNext()
{
    PlayQueue queue;
    queue.replace(album(1, 5), 2, "Album");  // playing 3
    const auto entry = [&queue](std::int64_t track_id) {
        for (const auto& candidate : queue.entries()) {
            if (candidate.track.id == track_id) {
                return candidate.id;
            }
        }
        return std::uint64_t{0};
    };
    require(queue.moveToNext(entry(5)) && order(queue) == std::vector<std::int64_t>{1, 2, 3, 5, 4},
            "a later track did not move to right after the current one");
    require(queue.moveToNext(entry(1)) && order(queue) == std::vector<std::int64_t>{2, 3, 1, 5, 4} &&
                currentId(queue) == 3 && queue.currentIndex() == 1,
            "an earlier track did not move after the current one");
    require(!queue.moveToNext(entry(3)), "the current track moved");
}

void testShuffle()
{
    PlayQueue queue;
    queue.seed(7);
    queue.replace(album(1, 8), 2, "Album");
    queue.playNext(track(20));
    queue.setShuffle(true);
    const auto shuffled = order(queue);
    require(shuffled.size() == 9 && shuffled[0] == 3 && queue.currentIndex() == 0,
            "Shuffle did not keep the current track first");
    require(shuffled != std::vector<std::int64_t>{3, 20, 1, 2, 4, 5, 6, 7, 8}, "Shuffle did not reorder");

    // Nothing is pinned: the added track lands anywhere after the current one.
    int added_second = 0;
    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        PlayQueue trial;
        trial.seed(seed);
        trial.replace(album(1, 8), 2, "Album");
        trial.playNext(track(20));
        trial.setShuffle(true);
        added_second += order(trial)[1] == 20 ? 1 : 0;
    }
    require(added_second < 15, "Shuffle kept the added track next");

    // Leaving Shuffle: album order, with the added track next to the current one, before it
    // when it already played and after it when it has not.
    for (int steps = 0; steps < 9; ++steps) {
        PlayQueue trial;
        trial.seed(11);
        trial.replace(album(1, 8), 2, "Album");
        trial.playNext(track(20));
        trial.setShuffle(true);
        const auto shuffled_order = order(trial);
        const auto added_at = std::find(shuffled_order.begin(), shuffled_order.end(), 20) - shuffled_order.begin();
        for (int step = 0; step < steps; ++step) {
            trial.advance(false);
        }
        const std::int64_t playing = currentId(trial);
        const bool added_played = static_cast<int>(added_at) < steps;
        trial.setShuffle(false);
        auto restored = order(trial);
        require(currentId(trial) == playing, "leaving Shuffle changed the current track");
        const auto at = std::find(restored.begin(), restored.end(), std::int64_t{20}) - restored.begin();
        const auto current_at = static_cast<std::ptrdiff_t>(trial.currentIndex());
        if (playing != 20) {
            require(at == (added_played ? current_at - 1 : current_at + 1),
                    "the added track is not next to the current one");
        }
        restored.erase(restored.begin() + at);
        require(restored == album_ids(1, 8), "leaving Shuffle did not restore album order");
    }

    queue.replaceShuffled(album(1, 5), "All Music");
    require(queue.shuffle() && queue.entries().size() == 5 && queue.currentIndex() == 0,
            "Shuffle All did not shuffle every track");
}

void testKeepOnlyCurrent()
{
    PlayQueue queue;
    queue.replace(album(1, 4), 1, "Album");
    queue.addToQueue(track(9));
    queue.keepOnlyCurrent();
    require(order(queue) == std::vector<std::int64_t>{2} && currentId(queue) == 2,
            "clearing did not keep only the current track");
    require(!queue.hasSource(album(1, 4)), "the cleared queue still claims the album");

    PlayQueue idle;
    idle.addToQueue(track(1));
    idle.remove(idle.entries().front().id);
    idle.keepOnlyCurrent();
    require(idle.empty(), "clearing with nothing current left tracks behind");
}

void testStore()
{
    PlayQueue queue;
    queue.replace(album(1, 3), 2, "Tab\there");
    queue.addToQueue(track(9));
    queue.setRepeat(RepeatMode::One);
    music::SavedQueue saved{queue.state(), 61'500};
    saved.queue.shuffle = true;  // the flag alone, so the order stays as written
    saved.queue.entries[0].track.title = "Line\nbreak \\ slash";

    const auto parsed = music::parseQueue(music::serializeQueue(saved));
    require(parsed.has_value(), "a saved queue did not load");
    PlayQueue restored;
    restored.restore(parsed->queue);
    require(order(restored) == order(queue) && currentId(restored) == currentId(queue) && restored.shuffle() &&
                restored.repeat() == RepeatMode::One,
            "the restored queue differs");
    require(restored.sourceName() == "Tab\there" && restored.hasSource(album(1, 3)),
            "the restored queue lost its source");
    require(restored.entries()[0].track.title == "Line\nbreak \\ slash" && restored.entries()[3].added() &&
                parsed->position_ms == 61'500,
            "escaped text, added entries, or the position did not survive");
    require(!music::parseQueue("not a queue\n").has_value(), "a foreign file loaded as a queue");

    // Queues saved with the earlier single mode keep behaving the same.
    const auto earlier = [](int mode) {
        return music::parseQueue("music-queue\t1\nmode\t" + std::to_string(mode) + "\n")->queue;
    };
    require(!earlier(0).shuffle && earlier(0).repeat == RepeatMode::Off, "earlier Sequential was misread");
    require(earlier(1).shuffle && earlier(1).repeat == RepeatMode::All, "earlier Shuffle was misread");
    require(!earlier(2).shuffle && earlier(2).repeat == RepeatMode::All, "earlier Repeat All was misread");
    require(!earlier(3).shuffle && earlier(3).repeat == RepeatMode::One, "earlier Repeat One was misread");
}

}  // namespace

// An album goes in as a block in its own order: Play Next right after the current track,
// Add to Queue after what was already added.
void testAddAlbum()
{
    PlayQueue queue;
    queue.replace(album(1, 4), 1, "Album");  // playing 2
    queue.playNext(track(10));
    queue.playNext(album(20, 3));
    require(order(queue) == std::vector<std::int64_t>{1, 2, 20, 21, 22, 10, 3, 4},
            "Play Next did not put the album, in order, right after the current track");
    queue.addToQueue(album(30, 2));
    require(order(queue) == std::vector<std::int64_t>{1, 2, 20, 21, 22, 10, 30, 31, 3, 4},
            "Add to Queue did not put the album after the added tracks");
    require(currentId(queue) == 2, "adding an album changed the current track");
    require(queue.advance(false) && currentId(queue) == 20, "the album did not play next");
}

int main()
{
    testNavigation();
    testPreviousRestarts();
    testPeekAdvance();
    testMove();
    testEdits();
    testMoveToNext();
    testAddAlbum();
    testShuffle();
    testKeepOnlyCurrent();
    testStore();
    std::cout << "play queue tests passed\n";
    return 0;
}
