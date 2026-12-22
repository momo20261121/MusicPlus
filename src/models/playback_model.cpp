#include "models/playback_model.hpp"

#include "audio/graphic_equalizer.hpp"

#include <miniaudio.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

namespace music {
namespace {

constexpr ma_uint32 kPlaybackChannels = 2;
constexpr ma_uint32 kPlaybackSampleRate = 48000;
constexpr ma_format kPlaybackFormat = ma_format_f32;
constexpr std::size_t kWaveformSamples = 192;
constexpr float kSpectrumAttack = 0.42f;
constexpr float kSpectrumRelease = 0.16f;
// The next track opens this long before the current one ends, so it follows without a gap.
constexpr std::int64_t kPreloadAheadMs = 15000;

const char* maResultName(ma_result result)
{
    switch (result) {
        case MA_SUCCESS:
            return "MA_SUCCESS";
        case MA_NO_BACKEND:
            return "MA_NO_BACKEND";
        case MA_NO_DEVICE:
            return "MA_NO_DEVICE";
        case MA_DEVICE_NOT_INITIALIZED:
            return "MA_DEVICE_NOT_INITIALIZED";
        case MA_FAILED_TO_INIT_BACKEND:
            return "MA_FAILED_TO_INIT_BACKEND";
        case MA_FAILED_TO_OPEN_BACKEND_DEVICE:
            return "MA_FAILED_TO_OPEN_BACKEND_DEVICE";
        default:
            return "MA_ERROR";
    }
}

std::string playbackError(const char* operation, ma_result result)
{
    return std::string(operation) + " failed (" + maResultName(result) + ")";
}

}  // namespace

double levellingGainDb(double lufs, float peak)
{
    double gain = kLevellingTargetLufs - lufs;
    if (peak > 0.0f) {
        gain = std::min(gain, -20.0 * std::log10(static_cast<double>(peak)));
    }
    return std::min(gain, 12.0);
}

class PlaybackModel::Impl {
public:
    Impl()
    {
        for (auto& sample : _waveform) {
            sample.store(0.0f, std::memory_order_relaxed);
        }
    }

    ~Impl() { cleanup(); }

    void playList(std::vector<Track> tracks, std::size_t start, std::string source_name, bool toggle_current)
    {
        if (start >= tracks.size()) {
            return;
        }
        if (_queue.hasSource(tracks)) {
            if (const QueueEntry* entry = _queue.sourceEntry(start)) {
                const bool current = entry == _queue.current() && isLoaded(entry->track);
                if (current && toggle_current) {
                    toggle(entry->track);
                } else if (current) {
                    if (_snapshot.state != PlaybackState::Playing) {
                        toggle(entry->track);
                    }
                } else {
                    _queue.jump(entry->id);
                    playCurrent(false);
                }
                return;
            }
        }
        _queue.replace(std::move(tracks), start, std::move(source_name));
        playCurrent(false);
    }

    void playShuffled(std::vector<Track> tracks, std::string source_name)
    {
        if (tracks.empty()) {
            return;
        }
        _queue.replaceShuffled(std::move(tracks), std::move(source_name));
        playCurrent(false);
    }

    void playNext(const Track& track) { addTrack(track, true); }

    void addToQueue(const Track& track) { addTrack(track, false); }

    void addTracks(const std::vector<Track>& tracks, bool next, const std::string& source)
    {
        if (tracks.empty()) {
            return;
        }
        if (_queue.empty()) {
            playList(tracks, 0, source, false);
            return;
        }
        if (next) {
            _queue.playNext(tracks);
        } else {
            _queue.addToQueue(tracks);
        }
    }

    void playNow(const std::vector<Track>& tracks, const std::string& source)
    {
        if (tracks.empty()) {
            return;
        }
        if (_queue.empty()) {
            playList(tracks, 0, source, false);
            return;
        }
        _queue.playNext(tracks);
        if (_queue.advance(false)) {
            _pending_seek_ms = 0;
            playCurrentOrSkip(false, false, 1);  // plays even when paused, unlike Next
        }
    }

    void playNow(const Track& track)
    {
        if (_queue.empty()) {
            addTrack(track, true);  // starts playing it
            return;
        }
        _queue.playNext(track);
        if (_queue.advance(false)) {
            _pending_seek_ms = 0;
            playCurrentOrSkip(false, false, 1);  // plays even when paused, unlike Next
        }
    }

    void removeEntry(std::uint64_t entry_id)
    {
        const bool keep_paused = _snapshot.state == PlaybackState::Paused;
        if (!_queue.remove(entry_id)) {
            return;
        }
        // The removed entry was playing: go on to the next one, or stop at the end.
        if (_queue.current()) {
            playCurrent(keep_paused);
        } else {
            unload();
        }
    }

    void clearQueue(bool keep_current)
    {
        if (keep_current) {
            _queue.keepOnlyCurrent();
        } else {
            _queue.clear();
            unload();
        }
    }

    void moveEntryToNext(std::uint64_t entry_id) { _queue.moveToNext(entry_id); }

    void moveEntry(std::uint64_t entry_id, int offset) { _queue.move(entry_id, offset); }

    void seekBy(std::int64_t delta_ms)
    {
        if (!_snapshot.hasTrack()) {
            return;
        }
        // Stop just short of the end so the track still finishes and moves on by itself.
        const std::int64_t last = std::max<std::int64_t>(0, _snapshot.duration_ms - 250);
        const std::int64_t target = std::clamp<std::int64_t>(_snapshot.position_ms + delta_ms, 0, last);
        {
            std::lock_guard<std::mutex> lock(_decoder_mutex);
            if (_slots[_active] == Slot::Active) {
                const auto frame = static_cast<ma_uint64>(target) * kPlaybackSampleRate / 1000ULL;
                if (ma_decoder_seek_to_pcm_frame(&_decoders[_active], frame) == MA_SUCCESS) {
                    _snapshot.position_ms = target;
                    _finished.store(false, std::memory_order_release);
                    markRevised();
                }
                return;
            }
        }
        // A restored track opens its decoder when it plays; it starts from here then.
        _pending_seek_ms = target;
        _snapshot.position_ms = target;
        markRevised();
    }

    void playEntry(std::uint64_t entry_id)
    {
        if (_queue.jump(entry_id)) {
            playCurrent(false);
        }
    }

    const PlayQueue& queue() const { return _queue; }

    SavedQueue savedQueue() const
    {
        const bool loaded = _queue.current() && isLoaded(_queue.current()->track);
        return {_queue.state(), loaded ? _snapshot.position_ms : 0};
    }

    void restoreQueue(SavedQueue saved)
    {
        // Tracks deleted since the queue was saved are dropped.
        auto& entries = saved.queue.entries;
        std::size_t current = saved.queue.current;
        for (std::size_t index = entries.size(); index-- > 0;) {
            std::error_code error;
            if (!std::filesystem::exists(entries[index].track.path, error)) {
                entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(index));
                if (current != PlayQueue::kNone && index < current) {
                    --current;
                } else if (index == current) {
                    current = PlayQueue::kNone;
                    saved.position_ms = 0;
                }
            }
        }
        saved.queue.current = current;
        _queue.restore(std::move(saved.queue));
        const QueueEntry* entry = _queue.current();
        if (!entry) {
            return;
        }
        // Show the track as paused without opening it; the decoder starts on play.
        loadSnapshot(entry->track);
        _snapshot.state = PlaybackState::Paused;
        _snapshot.position_ms = saved.position_ms;
        _pending_seek_ms = saved.position_ms;
        markRevised();
    }

    bool playTrack(const Track& track, bool start_paused)
    {
        const Track next_track = track;
        cleanupDecoder();
        resetWaveform();
        loadSnapshot(next_track);
        markRevised();

        _last_unplayable = false;
        ma_decoder& decoder = _decoders[0];  // cleanupDecoder() emptied both slots
        const ma_result decoder_result = openDecoder(next_track, decoder);
        if (decoder_result != MA_SUCCESS) {
            _last_unplayable = true;
            setError(playbackError("Decoder", decoder_result));
            spdlog::error("Playback: cannot decode '{}': {} {}", next_track.path.string(),
                          static_cast<int>(decoder_result), maResultName(decoder_result));
            return false;
        }

        ma_uint64 total_frames = 0;
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames) == MA_SUCCESS && total_frames > 0) {
            _snapshot.duration_ms = static_cast<std::int64_t>(total_frames * 1000ULL / kPlaybackSampleRate);
        }

        if (_pending_seek_ms > 0) {
            const auto frame = static_cast<ma_uint64>(_pending_seek_ms) * kPlaybackSampleRate / 1000ULL;
            if (ma_decoder_seek_to_pcm_frame(&decoder, frame) == MA_SUCCESS) {
                _snapshot.position_ms = _pending_seek_ms;
            }
            _pending_seek_ms = 0;
        }
        const QueueEntry* entry = _queue.current();
        const float gain = entry && entry->track.path == next_track.path ? levelGain(*entry) : 1.0f;
        {
            std::lock_guard<std::mutex> lock(_decoder_mutex);
            _active = 0;
            _slots[0] = Slot::Active;
            _slot_gain[0] = gain;
            _applied_gain = gain;  // a new track starts at its own level
        }

        if (!ensureDevice()) {
            cleanupDecoder();
            return false;
        }

        _finished.store(false, std::memory_order_release);
        if (start_paused) {
            _playing.store(false, std::memory_order_release);
            _snapshot.state = PlaybackState::Paused;
            markRevised();
            spdlog::info("Playback: loaded paused '{}' ({})", _snapshot.title, next_track.path.string());
            return true;
        }

        _playing.store(true, std::memory_order_release);
        const ma_result start_result = ma_device_start(&_device);
        if (start_result != MA_SUCCESS) {
            _playing.store(false, std::memory_order_release);
            setError(playbackError("Audio device", start_result));
            spdlog::error("Playback: cannot start device: {} {}", static_cast<int>(start_result),
                          maResultName(start_result));
            return false;
        }

        _snapshot.state = PlaybackState::Playing;
        markRevised();
        spdlog::info("Playback: playing '{}' ({})", _snapshot.title, next_track.path.string());
        return true;
    }

    bool toggle(const Track& track)
    {
        if (!isLoaded(track)) {
            return playTrack(track, false);
        }
        if (_snapshot.state == PlaybackState::Playing) {
            pause();
            return true;
        }
        if (_snapshot.state != PlaybackState::Paused || !decoderOpen() || !ensureDevice()) {
            return playTrack(track, false);  // also opens a restored queue's track at its position
        }

        _finished.store(false, std::memory_order_release);
        _playing.store(true, std::memory_order_release);
        const ma_result start_result = ma_device_start(&_device);
        if (start_result != MA_SUCCESS) {
            _playing.store(false, std::memory_order_release);
            setError(playbackError("Audio device", start_result));
            return false;
        }
        _snapshot.state = PlaybackState::Playing;
        markRevised();
        return true;
    }

    bool toggleCurrent()
    {
        const QueueEntry* entry = _queue.current();
        return entry ? toggle(entry->track) : false;
    }

    bool previous()
    {
        if (_snapshot.hasTrack() && _queue.previousRestarts(_snapshot.position_ms)) {
            if (_snapshot.state == PlaybackState::Stopped) {
                // Finished or stopped: play it again from the start.
                _pending_seek_ms = 0;
                return playTrack(_queue.current()->track, false);
            }
            seekBy(-_snapshot.position_ms);
            return true;
        }
        return playRelative(-1, false);
    }

    bool next() { return playRelative(1, false); }

    void toggleShuffle()
    {
        _queue.toggleShuffle();
        markRevised();
    }

    void cycleRepeat()
    {
        _queue.cycleRepeat();
        markRevised();
    }

    void pause()
    {
        if (_snapshot.state != PlaybackState::Playing) {
            return;
        }
        _playing.store(false, std::memory_order_release);
        stopDevice();
        _snapshot.state = PlaybackState::Paused;
        markRevised();
    }

    void stop()
    {
        _playing.store(false, std::memory_order_release);
        stopDevice();
        cleanupDecoder();
        resetWaveform();
        _snapshot = {};
        _queue.clear();
        markRevised();
    }

    void update(float delta_seconds)
    {
        if (_advanced.exchange(false, std::memory_order_acq_rel)) {
            finishAdvance();
        }
        updatePosition();
        if (_spectrum_shown) {
            updateSpectrum(std::clamp(delta_seconds, 0.0f, 0.1f));
        }
        if (_finished.exchange(false, std::memory_order_acq_rel)) {
            _playing.store(false, std::memory_order_release);
            stopDevice();
            if (_stop_after_current) {
                // The sleep timer: the next track waits, paused, for the morning.
                _stop_after_current = false;
                if (_queue.advance(true)) {
                    _pending_seek_ms = 0;
                    if (playCurrentOrSkip(true, true, 1)) {
                        return;
                    }
                }
                _snapshot.state = PlaybackState::Stopped;
                _snapshot.position_ms = _snapshot.duration_ms;
                markRevised();
                return;
            }
            if (!playRelative(1, true)) {
                _snapshot.state = PlaybackState::Stopped;
                _snapshot.position_ms = _snapshot.duration_ms;
                markRevised();
            }
        }
        releaseSpentDecoders();
        preloadNext();
    }

    PlaybackSnapshot snapshot() const { return _snapshot; }

    void setEqualizer(const std::array<int, kEqBandCount>& gains_db, int preamp_db, bool enabled)
    {
        const audio::EqualizerDesign design =
            audio::designEqualizer(gains_db, preamp_db, enabled, kPlaybackSampleRate);
        {
            std::lock_guard<std::mutex> lock(_equalizer_mutex);
            _pending_equalizer = design;
        }
        _equalizer_pending.store(true, std::memory_order_release);
    }

    // Longer audio buffers wake the audio stack about ten times less often. The device is
    // rebuilt at once, so playback carries on with a short gap.
    void setFadeVolume(float volume) { _fade.store(std::clamp(volume, 0.0f, 1.0f), std::memory_order_release); }

    void setStopAfterCurrent(bool stop) { _stop_after_current = stop; }

    void setLevelling(bool on, LoudnessLookup lookup)
    {
        _levelling = on;
        _loudness_lookup = std::move(lookup);
        // The playing track and the preloaded one follow at once.
        std::lock_guard<std::mutex> lock(_decoder_mutex);
        if (_slots[_active] == Slot::Active) {
            if (const QueueEntry* current = _queue.current()) {
                _slot_gain[_active] = levelGain(*current);
            }
        }
        if (_slots[1 - _active] == Slot::Next) {
            const std::size_t next = _queue.indexOf(_next_entry_id);
            _slot_gain[1 - _active] = next == PlayQueue::kNone ? 1.0f : levelGain(_queue.entries()[next]);
        }
    }
    bool stopAfterCurrent() const { return _stop_after_current; }

    void setSpectrumShown(bool shown) { _spectrum_shown = shown; }

private:
    bool _spectrum_shown = false;
    ma_context _context{};
    ma_device _device{};
    bool _context_initialized = false;
    bool _device_initialized = false;
    // Two decoder slots: the playing track, and the next one, opened ahead so the audio thread can
    // go straight on to it. The audio thread marks the finished slot Spent; the main thread closes it.
    enum class Slot : std::uint8_t { Empty, Active, Next, Spent };
    std::array<ma_decoder, 2> _decoders{};
    std::array<Slot, 2> _slots{Slot::Empty, Slot::Empty};  // guarded by _decoder_mutex, as is _active
    std::size_t _active = 0;
    std::uint64_t _next_entry_id = 0;  // the queue entry in the Next slot
    ma_uint64 _next_frames = 0;        // its length
    // The current and next entries the last preload was for, so a file that fails isn't retried.
    std::pair<std::uint64_t, std::uint64_t> _preload_tried{0, 0};
    std::atomic<bool> _advanced{false};  // the audio thread went on to the Next slot
    bool _last_unplayable = false;       // the last playTrack() failed because the file can't be decoded
    bool _stop_after_current = false;
    std::atomic<float> _fade{1.0f};
    // Loudness levelling: each slot's gain, guarded by _decoder_mutex, and the gain the audio
    // thread last applied, which it ramps from so a change doesn't click.
    bool _levelling = false;
    LoudnessLookup _loudness_lookup;
    std::array<float, 2> _slot_gain{1.0f, 1.0f};
    float _applied_gain = 1.0f;
    std::mutex _decoder_mutex;
    std::atomic<bool> _playing{false};
    std::atomic<bool> _finished{false};
    std::array<std::atomic<float>, kWaveformSamples> _waveform;
    std::atomic<std::uint64_t> _waveform_cursor{0};
    // The main thread designs the filters; the audio thread picks them up without blocking.
    std::mutex _equalizer_mutex;
    audio::EqualizerDesign _pending_equalizer;
    std::atomic<bool> _equalizer_pending{false};
    audio::GraphicEqualizer _equalizer;
    PlaybackSnapshot _snapshot;
    PlayQueue _queue;
    std::int64_t _pending_seek_ms = 0;  // where a restored track resumes
    std::uint64_t _revision_counter = 0;

    void markRevised() { _snapshot.revision = ++_revision_counter; }

    bool isLoaded(const Track& track) const { return _snapshot.track_id == track.id && _snapshot.path == track.path; }

    void loadSnapshot(const Track& track)
    {
        _snapshot = {};
        _snapshot.track_id = track.id;
        _snapshot.path = track.path;
        _snapshot.title = track.title.empty() ? track.path.stem().string() : track.title;
        _snapshot.artist = track.artist;
        _snapshot.album = track.album;
        _snapshot.duration_ms = track.duration_ms;
    }

    bool playCurrent(bool start_paused)
    {
        _pending_seek_ms = 0;
        return playCurrentOrSkip(start_paused, false, 1);
    }

    // Plays the current entry. A file that can't be decoded is skipped, moving on in `direction`
    // (as Next or Previous would) until a track plays, at most once around the queue.
    bool playCurrentOrSkip(bool start_paused, bool automatic, int direction)
    {
        const std::size_t attempts = _queue.entries().size();
        for (std::size_t attempt = 0; attempt < attempts; ++attempt) {
            const QueueEntry* entry = _queue.current();
            if (!entry) {
                return false;
            }
            if (attempt > 0) {
                _pending_seek_ms = 0;
            }
            if (playTrack(entry->track, start_paused)) {
                return true;
            }
            if (!_last_unplayable) {
                return false;  // the audio device failed; another track won't help
            }
            spdlog::warn("Playback: skipping '{}', which cannot be played", entry->track.path.string());
            // Repeat One would only try the same file again.
            const bool stop_at_end = automatic && _queue.repeat() != RepeatMode::One;
            if (!(direction < 0 ? _queue.retreat() : _queue.advance(stop_at_end))) {
                return false;
            }
        }
        return false;
    }

    std::optional<TrackLoudness> loudnessOf(const Track& track) const
    {
        return _loudness_lookup ? _loudness_lookup(track.path) : std::nullopt;
    }

    // The levelling gain for an entry. In order, next to tracks of its album, the album's loudness
    // and peak set it, so the album keeps its balance; otherwise the track's own.
    float levelGain(const QueueEntry& entry) const
    {
        if (!_levelling) {
            return 1.0f;
        }
        const auto& entries = _queue.entries();
        const std::size_t index = _queue.indexOf(entry.id);
        const auto same_album = [&entry](const QueueEntry& other) {
            return !entry.track.album.empty() && other.track.album == entry.track.album &&
                   other.track.album_artist == entry.track.album_artist;
        };
        std::size_t first = index;
        std::size_t last = index;
        if (index != PlayQueue::kNone && !_queue.shuffle()) {
            while (first > 0 && same_album(entries[first - 1])) {
                --first;
            }
            while (last + 1 < entries.size() && same_album(entries[last + 1])) {
                ++last;
            }
        }
        std::optional<TrackLoudness> level;
        if (index != PlayQueue::kNone && last > first) {
            // The album as one: its tracks' energy, weighted by length, and its loudest peak.
            double energy = 0.0;
            double weight = 0.0;
            float peak = 0.0f;
            for (std::size_t other = first; other <= last; ++other) {
                if (const auto loudness = loudnessOf(entries[other].track)) {
                    const double seconds = std::max<double>(1.0, entries[other].track.duration_ms / 1000.0);
                    energy += seconds * std::pow(10.0, loudness->lufs / 10.0);
                    weight += seconds;
                    peak = std::max(peak, loudness->peak);
                }
            }
            if (weight > 0.0) {
                level = TrackLoudness{10.0 * std::log10(energy / weight), peak};
            }
        } else {
            level = loudnessOf(entry.track);
        }
        if (!level) {
            return 1.0f;
        }
        return static_cast<float>(std::pow(10.0, levellingGainDb(level->lufs, level->peak) / 20.0));
    }

    ma_result openDecoder(const Track& track, ma_decoder& decoder)
    {
        ma_decoder_config config = ma_decoder_config_init(kPlaybackFormat, kPlaybackChannels, kPlaybackSampleRate);
        return ma_decoder_init_file(track.path.string().c_str(), &config, &decoder);
    }

    bool decoderOpen()
    {
        std::lock_guard<std::mutex> lock(_decoder_mutex);
        return _slots[_active] == Slot::Active;
    }

    // Opens the track that plays next once the current one nears its end.
    void preloadNext()
    {
        const QueueEntry* current = _queue.current();
        if (_snapshot.state != PlaybackState::Playing || !current) {
            return;
        }
        // Stopping after this track: nothing plays next, so drop anything opened for it.
        const QueueEntry* next = _stop_after_current ? nullptr : _queue.peekAdvance(true);
        std::size_t spare = 0;
        {
            std::lock_guard<std::mutex> lock(_decoder_mutex);
            if (_slots[_active] != Slot::Active) {
                return;
            }
            spare = 1 - _active;
            // The queue changed: the preloaded track no longer plays next.
            if (_slots[spare] == Slot::Next && (!next || next->id != _next_entry_id)) {
                ma_decoder_uninit(&_decoders[spare]);
                _slots[spare] = Slot::Empty;
                _next_entry_id = 0;
            }
            if (_slots[spare] != Slot::Empty) {
                return;
            }
        }
        if (!next || _snapshot.duration_ms - _snapshot.position_ms > kPreloadAheadMs ||
            _preload_tried == std::make_pair(current->id, next->id)) {
            return;
        }
        _preload_tried = {current->id, next->id};
        // The audio thread leaves an Empty slot alone, so it opens outside the lock.
        ma_decoder& decoder = _decoders[spare];
        if (openDecoder(next->track, decoder) != MA_SUCCESS) {
            return;  // the end of the track moves on the usual way, skipping it
        }
        // Measuring an MP3 reads through the file, so it happens here, not at the handover.
        ma_uint64 total_frames = 0;
        ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);
        const float gain = levelGain(*next);
        std::lock_guard<std::mutex> lock(_decoder_mutex);
        _slots[spare] = Slot::Next;
        _slot_gain[spare] = gain;
        _next_entry_id = next->id;
        _next_frames = total_frames;
    }

    // The audio thread went on to the preloaded track: catch the queue and snapshot up.
    void finishAdvance()
    {
        releaseSpentDecoders();
        const std::uint64_t expected = _next_entry_id;
        _next_entry_id = 0;
        const QueueEntry* entry = _queue.advance(true);
        if (!entry || entry->id != expected) {
            // The queue changed as the track ended: play what it says now, or stop.
            if (!entry || !playCurrentOrSkip(false, true, 1)) {
                unload();
            }
            return;
        }
        loadSnapshot(entry->track);
        if (_next_frames > 0) {
            _snapshot.duration_ms = static_cast<std::int64_t>(_next_frames * 1000ULL / kPlaybackSampleRate);
        }
        _next_frames = 0;
        _snapshot.state = PlaybackState::Playing;
        markRevised();
        spdlog::info("Playback: playing '{}' without a gap ({})", _snapshot.title, entry->track.path.string());
    }

    void releaseSpentDecoders()
    {
        std::lock_guard<std::mutex> lock(_decoder_mutex);
        for (std::size_t slot = 0; slot < _slots.size(); ++slot) {
            if (_slots[slot] == Slot::Spent) {
                ma_decoder_uninit(&_decoders[slot]);
                _slots[slot] = Slot::Empty;
            }
        }
    }

    void addTrack(const Track& track, bool next)
    {
        const bool was_empty = _queue.empty();
        if (next) {
            _queue.playNext(track);
        } else {
            _queue.addToQueue(track);
        }
        if (was_empty) {
            playCurrent(false);
        }
    }

    // Closes the track but keeps the queue, for when the last entry was removed.
    void unload()
    {
        _playing.store(false, std::memory_order_release);
        stopDevice();
        cleanupDecoder();
        resetWaveform();
        _snapshot = {};
        markRevised();
    }

    bool playRelative(int offset, bool automatic)
    {
        const bool keep_paused = !automatic && _snapshot.state == PlaybackState::Paused;
        const QueueEntry* entry = offset > 0 ? _queue.advance(automatic) : _queue.retreat();
        if (!entry) {
            return false;
        }
        _pending_seek_ms = 0;
        return playCurrentOrSkip(keep_paused, automatic, offset < 0 ? -1 : 1);
    }

    bool ensureDevice()
    {
        if (_device_initialized) {
            return true;
        }
        if (!_context_initialized) {
#if MUSIC_USE_PULSEAUDIO
            ma_backend backends[] = {ma_backend_pulseaudio};
            const ma_result context_result = ma_context_init(backends, 1, nullptr, &_context);
            if (context_result != MA_SUCCESS) {
                setError(playbackError("PulseAudio context", context_result));
                spdlog::error("Playback: PulseAudio context initialization failed: {} {}",
                              static_cast<int>(context_result), maResultName(context_result));
                return false;
            }
            spdlog::info("Playback: miniaudio context initialized with PulseAudio backend");
#else
            const ma_result context_result = ma_context_init(nullptr, 0, nullptr, &_context);
            if (context_result != MA_SUCCESS) {
                setError(playbackError("Audio context", context_result));
                return false;
            }
            spdlog::info("Playback: miniaudio context initialized with default backend");
#endif
            _context_initialized = true;
        }

        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = kPlaybackFormat;
        config.playback.channels = kPlaybackChannels;
        config.sampleRate = kPlaybackSampleRate;
        config.dataCallback = dataCallback;
        config.pUserData = this;
        // About 100 ms periods, so the audio thread wakes about ten times less often.
        config.performanceProfile = ma_performance_profile_conservative;
        const ma_result device_result = ma_device_init(&_context, &config, &_device);
        if (device_result != MA_SUCCESS) {
            setError(playbackError("Audio device", device_result));
            return false;
        }
        _device_initialized = true;
        return true;
    }

    void setError(std::string message)
    {
        _snapshot.state = PlaybackState::Error;
        _snapshot.error = std::move(message);
        markRevised();
    }

    void cleanup()
    {
        _playing.store(false, std::memory_order_release);
        stopDevice();
        cleanupDecoder();
        if (_device_initialized) {
            ma_device_uninit(&_device);
            _device_initialized = false;
        }
        if (_context_initialized) {
            ma_context_uninit(&_context);
            _context_initialized = false;
        }
    }

    void cleanupDecoder()
    {
        stopDevice();
        std::lock_guard<std::mutex> lock(_decoder_mutex);
        for (std::size_t slot = 0; slot < _slots.size(); ++slot) {
            if (_slots[slot] != Slot::Empty) {
                ma_decoder_uninit(&_decoders[slot]);
                _slots[slot] = Slot::Empty;
            }
        }
        _active = 0;
        _next_entry_id = 0;
        _preload_tried = {0, 0};
        _advanced.store(false, std::memory_order_release);
    }

    void stopDevice()
    {
        if (_device_initialized && ma_device_get_state(&_device) != ma_device_state_stopped) {
            ma_device_stop(&_device);
        }
    }

    void resetWaveform()
    {
        _waveform_cursor.store(0, std::memory_order_release);
        for (auto& sample : _waveform) {
            sample.store(0.0f, std::memory_order_relaxed);
        }
        _snapshot.spectrum.fill(0.0f);
    }

    void updatePosition()
    {
        std::lock_guard<std::mutex> lock(_decoder_mutex);
        if (_slots[_active] != Slot::Active) {
            return;
        }
        ma_uint64 cursor = 0;
        if (ma_decoder_get_cursor_in_pcm_frames(&_decoders[_active], &cursor) == MA_SUCCESS) {
            _snapshot.position_ms = static_cast<std::int64_t>(cursor * 1000ULL / kPlaybackSampleRate);
        }
    }

    void updateSpectrum(float delta_seconds)
    {
        std::array<float, kWaveformSamples> samples{};
        const std::uint64_t cursor = _waveform_cursor.load(std::memory_order_acquire);
        for (std::size_t index = 0; index < samples.size(); ++index) {
            const std::size_t source = static_cast<std::size_t>((cursor + index) % kWaveformSamples);
            samples[index] = _waveform[source].load(std::memory_order_relaxed);
        }

        constexpr std::size_t kSamplesPerBar = kWaveformSamples / std::tuple_size<decltype(_snapshot.spectrum)>::value;
        for (std::size_t bar = 0; bar < _snapshot.spectrum.size(); ++bar) {
            float energy = 0.0f;
            for (std::size_t index = 0; index < kSamplesPerBar; ++index) {
                const float sample = samples[bar * kSamplesPerBar + index];
                energy += sample * sample;
            }
            const float rms = std::sqrt(energy / static_cast<float>(kSamplesPerBar));
            const float target =
                _snapshot.state == PlaybackState::Playing ? std::clamp(rms * 3.2f, 0.06f, 1.0f) : 0.06f;
            const float response = target > _snapshot.spectrum[bar] ? kSpectrumAttack : kSpectrumRelease;
            const float frame_response = 1.0f - std::pow(1.0f - response, std::max(1.0f, delta_seconds * 60.0f));
            _snapshot.spectrum[bar] += (target - _snapshot.spectrum[bar]) * frame_response;
        }
    }

    static void dataCallback(ma_device* device, void* output, const void* input, ma_uint32 frame_count)
    {
        (void)input;
        auto* self = static_cast<Impl*>(device->pUserData);
        auto* out = static_cast<float*>(output);
        if (!self || !out || frame_count == 0) {
            return;
        }

        std::memset(out, 0, static_cast<std::size_t>(frame_count) * kPlaybackChannels * sizeof(float));
        if (!self->_playing.load(std::memory_order_acquire)) {
            return;
        }

        ma_uint64 frames_read = 0;
        ma_uint64 first_part = 0;  // frames from the track that was playing; the rest are the next one's
        float first_gain = 1.0f;
        float second_gain = 1.0f;
        {
            std::lock_guard<std::mutex> lock(self->_decoder_mutex);
            if (self->_slots[self->_active] != Slot::Active) {
                return;
            }
            ma_decoder_read_pcm_frames(&self->_decoders[self->_active], out, frame_count, &frames_read);
            first_part = frames_read;
            first_gain = self->_slot_gain[self->_active];
            // The track ended: go straight on to the preloaded one, within this buffer.
            const std::size_t next = 1 - self->_active;
            if (frames_read < frame_count && self->_slots[next] == Slot::Next) {
                self->_slots[self->_active] = Slot::Spent;
                self->_slots[next] = Slot::Active;
                self->_active = next;
                ma_uint64 more = 0;
                ma_decoder_read_pcm_frames(&self->_decoders[next], out + frames_read * kPlaybackChannels,
                                           frame_count - frames_read, &more);
                frames_read += more;
                second_gain = self->_slot_gain[next];
                self->_advanced.store(true, std::memory_order_release);
            }
        }

        if (self->_equalizer_pending.load(std::memory_order_acquire)) {
            std::unique_lock<std::mutex> lock(self->_equalizer_mutex, std::try_to_lock);
            if (lock.owns_lock()) {
                self->_equalizer.apply(self->_pending_equalizer);
                self->_equalizer_pending.store(false, std::memory_order_release);
            }
        }
        self->_equalizer.process(out, static_cast<std::size_t>(frames_read), kPlaybackChannels);
        // Levelling and the sleep timer's fade. Within a track the gain ramps across the buffer from
        // the last one applied; the next track's frames start at its own gain.
        const float fade = self->_fade.load(std::memory_order_acquire);
        const float start_gain = self->_applied_gain;
        if (fade < 1.0f || start_gain != 1.0f || first_gain != 1.0f || first_part < frames_read) {
            for (ma_uint64 frame = 0; frame < frames_read; ++frame) {
                float gain = second_gain;
                if (frame < first_part) {
                    const float progress = static_cast<float>(frame + 1) / static_cast<float>(first_part);
                    gain = start_gain + (first_gain - start_gain) * progress;
                }
                const std::size_t offset = static_cast<std::size_t>(frame) * kPlaybackChannels;
                out[offset] *= gain * fade;
                out[offset + 1] *= gain * fade;
            }
        }
        self->_applied_gain = first_part < frames_read ? second_gain : first_gain;

        std::uint64_t cursor = self->_waveform_cursor.load(std::memory_order_relaxed);
        for (ma_uint64 frame = 0; frame < frames_read; ++frame) {
            const std::size_t offset = static_cast<std::size_t>(frame) * kPlaybackChannels;
            const float mono = (out[offset] + out[offset + 1]) * 0.5f;
            self->_waveform[static_cast<std::size_t>(cursor % kWaveformSamples)].store(mono, std::memory_order_relaxed);
            ++cursor;
        }
        self->_waveform_cursor.store(cursor, std::memory_order_release);

        if (frames_read < frame_count) {
            self->_playing.store(false, std::memory_order_release);
            self->_finished.store(true, std::memory_order_release);
        }
    }
};

PlaybackModel::PlaybackModel() : _impl(std::make_unique<Impl>()) {}

PlaybackModel::~PlaybackModel() = default;

void PlaybackModel::playList(std::vector<Track> tracks, std::size_t start, std::string source_name,
                             bool toggle_current)
{
    _impl->playList(std::move(tracks), start, std::move(source_name), toggle_current);
}

void PlaybackModel::playShuffled(std::vector<Track> tracks, std::string source_name)
{
    _impl->playShuffled(std::move(tracks), std::move(source_name));
}

void PlaybackModel::playNow(const Track& track) { _impl->playNow(track); }

void PlaybackModel::playNext(const Track& track) { _impl->playNext(track); }

void PlaybackModel::addToQueue(const Track& track) { _impl->addToQueue(track); }

void PlaybackModel::playNext(const std::vector<Track>& tracks, const std::string& source)
{
    _impl->addTracks(tracks, true, source);
}

void PlaybackModel::addToQueue(const std::vector<Track>& tracks, const std::string& source)
{
    _impl->addTracks(tracks, false, source);
}

void PlaybackModel::playNow(const std::vector<Track>& tracks, const std::string& source)
{
    _impl->playNow(tracks, source);
}

void PlaybackModel::removeEntry(std::uint64_t entry_id) { _impl->removeEntry(entry_id); }

void PlaybackModel::clearQueue(bool keep_current) { _impl->clearQueue(keep_current); }

void PlaybackModel::moveEntryToNext(std::uint64_t entry_id) { _impl->moveEntryToNext(entry_id); }

void PlaybackModel::moveEntry(std::uint64_t entry_id, int offset) { _impl->moveEntry(entry_id, offset); }

void PlaybackModel::seekBy(std::int64_t delta_ms) { _impl->seekBy(delta_ms); }

void PlaybackModel::playEntry(std::uint64_t entry_id) { _impl->playEntry(entry_id); }

bool PlaybackModel::toggleCurrent() { return _impl->toggleCurrent(); }

bool PlaybackModel::previous() { return _impl->previous(); }

bool PlaybackModel::next() { return _impl->next(); }

void PlaybackModel::toggleShuffle() { _impl->toggleShuffle(); }

void PlaybackModel::cycleRepeat() { _impl->cycleRepeat(); }

void PlaybackModel::pause() { _impl->pause(); }

void PlaybackModel::stop() { _impl->stop(); }

void PlaybackModel::setSpectrumShown(bool shown) { _impl->setSpectrumShown(shown); }

void PlaybackModel::setFadeVolume(float volume) { _impl->setFadeVolume(volume); }

void PlaybackModel::setLevelling(bool on, LoudnessLookup lookup) { _impl->setLevelling(on, std::move(lookup)); }

void PlaybackModel::setStopAfterCurrent(bool stop) { _impl->setStopAfterCurrent(stop); }

bool PlaybackModel::stopAfterCurrent() const { return _impl->stopAfterCurrent(); }

void PlaybackModel::setEqualizer(const std::array<int, kEqBandCount>& gains_db, int preamp_db, bool enabled)
{
    _impl->setEqualizer(gains_db, preamp_db, enabled);
}

void PlaybackModel::update(float delta_seconds) { _impl->update(delta_seconds); }

PlaybackSnapshot PlaybackModel::snapshot() const { return _impl->snapshot(); }

const PlayQueue& PlaybackModel::queue() const { return _impl->queue(); }

SavedQueue PlaybackModel::savedQueue() const { return _impl->savedQueue(); }

void PlaybackModel::restoreQueue(SavedQueue saved) { _impl->restoreQueue(std::move(saved)); }

}  // namespace music
