#include "audio/graphic_equalizer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

constexpr double kSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;
using Gains = std::array<int, music::kEqBandCount>;

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

std::vector<float> stereoSine(double frequency, double amplitude, std::size_t frames)
{
    std::vector<float> samples(frames * 2);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto value = static_cast<float>(amplitude * std::sin(2.0 * kPi * frequency * frame / kSampleRate));
        samples[frame * 2] = value;
        samples[frame * 2 + 1] = value;
    }
    return samples;
}

// Peak level of the second half, after the filters settle.
double settledPeak(const std::vector<float>& samples)
{
    double peak = 0.0;
    for (std::size_t i = samples.size() / 2; i < samples.size(); ++i) {
        peak = std::max(peak, static_cast<double>(std::abs(samples[i])));
    }
    return peak;
}

std::vector<float> run(const Gains& gains, int preamp_db, bool enabled, double frequency, double amplitude = 0.25)
{
    music::audio::GraphicEqualizer equalizer;
    equalizer.apply(music::audio::designEqualizer(gains, preamp_db, enabled, kSampleRate));
    auto samples = stereoSine(frequency, amplitude, 48000);
    // Process in device-sized buffers to cover state carried between callbacks.
    for (std::size_t offset = 0; offset < samples.size(); offset += 512 * 2) {
        const std::size_t frames = std::min<std::size_t>(512, (samples.size() - offset) / 2);
        equalizer.process(samples.data() + offset, frames, 2);
    }
    return samples;
}

double db(double ratio) { return 20.0 * std::log10(ratio); }

void testFlatAndDisabledAreBitExact()
{
    const auto original = stereoSine(440.0, 0.25, 48000);
    Gains boosted{};
    boosted[5] = 6;
    struct Case {
        Gains gains;
        int preamp;
        bool enabled;
    };
    for (const Case& item : {Case{Gains{}, 0, true}, Case{boosted, -6, false}}) {
        require(!music::audio::designEqualizer(item.gains, item.preamp, item.enabled, kSampleRate).active,
                "flat or disabled design is active");
        const auto processed = run(item.gains, item.preamp, item.enabled, 440.0);
        require(std::memcmp(processed.data(), original.data(), original.size() * sizeof(float)) == 0,
                "flat or disabled equalizer changed the samples");
    }
}

void testPreampIsAPlainGain()
{
    // The preamp alone scales every frequency by exactly its setting, like other equalizers.
    for (const int preamp : {-6, 3}) {
        require(music::audio::designEqualizer(Gains{}, preamp, true, kSampleRate).active, "preamp alone is inactive");
        for (const double frequency : {62.0, 1000.0, 12000.0}) {
            const double change = db(settledPeak(run(Gains{}, preamp, true, frequency)) / 0.25);
            require(std::abs(change - preamp) < 0.01, "preamp did not change the level by its setting");
        }
    }
}

void testBandResponse()
{
    Gains gains{};
    gains[5] = 6;  // 1 kHz
    const auto design = music::audio::designEqualizer(gains, 0, true, kSampleRate);
    require(design.active && design.band_active[5] && design.preamp_db == 0.0,
            "a band boost changed the preamp on its own");
    require(std::abs(music::audio::responseDb(design, 1000.0, kSampleRate) - 6.0) < 0.01,
            "1 kHz band does not reach +6 dB at its center");
    require(std::abs(music::audio::responseDb(design, 62.0, kSampleRate)) < 0.1, "1 kHz band leaks into 62 Hz");
    require(std::abs(db(settledPeak(run(gains, 0, true, 1000.0)) / 0.25) - 6.0) < 0.05,
            "1 kHz sine was not boosted by 6 dB");
    require(std::abs(db(settledPeak(run(gains, -6, true, 1000.0)) / 0.25)) < 0.05,
            "a -6 dB preamp did not offset a +6 dB band");
}

void testPeakAndClipping()
{
    Gains gains{};
    gains[1] = 12;
    gains[2] = 12;
    gains[3] = 12;
    // Neighbouring boosts add up past +12 dB, and the clip warning uses the real peak.
    const auto design = music::audio::designEqualizer(gains, 0, true, kSampleRate);
    require(design.peak_db > 12.5, "peak ignored the overlap between bands");
    require(music::audio::designEqualizer(gains, -12, true, kSampleRate).peak_db > 0.0,
            "a -12 dB preamp hid the overlap above +12 dB");
    Gains cut{};
    cut[4] = -6;
    require(music::audio::designEqualizer(cut, 0, true, kSampleRate).peak_db < 0.05, "cuts reported a boost");

    // Boosting a loud sine past full scale clips at exactly full scale, never beyond.
    const auto clipped = run(gains, 0, true, 125.0, 0.9);
    require(settledPeak(clipped) == 1.0, "a boost past full scale was not held at full scale");
}

void testReapplyKeepsRunningBands()
{
    Gains gains{};
    gains[4] = 3;
    music::audio::GraphicEqualizer equalizer;
    equalizer.apply(music::audio::designEqualizer(gains, 0, true, kSampleRate));
    auto samples = stereoSine(500.0, 0.5, 4800);
    equalizer.process(samples.data(), 2400, 2);
    gains[4] = 4;
    equalizer.apply(music::audio::designEqualizer(gains, 0, true, kSampleRate));
    equalizer.process(samples.data() + 4800, 2400, 2);
    const double step = std::abs(samples[4800] - samples[4798]);
    require(step < 0.1, "re-applying the design jumped at the seam");
    for (const float sample : samples) {
        require(std::isfinite(sample), "equalizer produced a non-finite sample");
    }
}

void testAutoPreampAndLoudness()
{
    using music::audio::autoPreampDb;
    using music::audio::loudnessGainDb;
    std::array<int, music::kEqBandCount> gains{};
    require(autoPreampDb(gains) == 0 && std::abs(loudnessGainDb(gains)) < 1e-9, "a flat equalizer needs nothing");

    gains[4] = 6;  // one band: the peak is that band
    require(autoPreampDb(gains) == -6, "one +6 dB band should get a -6 dB preamp");
    const double one_band = loudnessGainDb(gains);
    require(one_band > 0.0 && one_band < 6.0, "one boosted band should add some, not all, of its boost");

    gains[5] = 6;  // neighbors overlap and add up past either band
    require(autoPreampDb(gains) < -6, "overlapping boosts should get a lower preamp than either band");
    require(loudnessGainDb(gains) > one_band, "two boosted bands should be louder than one");

    gains.fill(-6);
    require(autoPreampDb(gains) == 0, "cuts alone should leave the preamp at 0 dB");
    require(loudnessGainDb(gains) < -5.0, "cutting every band should make music quieter");
    gains.fill(12);
    const int lowest = autoPreampDb(gains);
    require(lowest == -19 && lowest >= music::kEqMinAutoPreampDb, "every band at +12 dB should get a -19 dB preamp");
    require(music::audio::designEqualizer(gains, lowest, true, 48000.0).peak_db <= 0.0,
            "the auto preamp should keep even the most boosted curve from clipping");

    // Only the EQ response in the midrange should contribute to the estimate.
    std::array<int, music::kEqBandCount> bass{};
    bass[0] = 6;
    std::array<int, music::kEqBandCount> treble{};
    treble[9] = 6;
    std::array<int, music::kEqBandCount> midrange{};
    midrange[5] = 6;
    require(loudnessGainDb(bass) < 0.1 && loudnessGainDb(treble) < 0.1,
            "deep bass or high treble boosts should barely change matching");
    require(loudnessGainDb(midrange) > 2.0,
            "a 1 kHz boost should contribute substantially to matching");

    // EQ loudness match cancels the preamp and the bands: as loud as with the equalizer off.
    music::AppSettings settings;
    settings.eq_gains_db = {};
    settings.eq_gains_db[0] = 8;
    const double expected = -(autoPreampDb(settings.eq_gains_db) + loudnessGainDb(settings.eq_gains_db));
    require(std::abs(music::audio::loudnessMatchDb(settings) - expected) < 1e-9 && expected > 0.0,
            "EQ loudness match should make up for the preamp less what the bass boost adds");
    settings.eq_enabled = false;
    require(music::audio::loudnessMatchDb(settings) == 0.0, "with the equalizer off there is nothing to match");
    settings.eq_enabled = true;
    settings.eq_loudness_match = false;
    require(music::audio::loudnessMatchDb(settings) == 0.0, "EQ loudness match off should leave the volume alone");
    settings.eq_loudness_match = true;
    settings.eq_auto_preamp = false;
    settings.eq_preamp_db = -3;
    require(music::audio::effectivePreampDb(settings) == -3, "EQ auto preamp off should use the preamp set by hand");
}

}  // namespace

int main()
{
    testFlatAndDisabledAreBitExact();
    testPreampIsAPlainGain();
    testBandResponse();
    testPeakAndClipping();
    testReapplyKeepsRunningBands();
    testAutoPreampAndLoudness();
    std::cout << "graphic equalizer tests passed\n";
    return 0;
}
