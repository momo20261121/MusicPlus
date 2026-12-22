#pragma once

#include "models/app_settings.hpp"

#include <array>
#include <cstddef>

namespace music::audio {

// ISO octave centers for the 10-band graphic equalizer.
constexpr std::array<double, kEqBandCount> kEqBandFrequencies{31.0,   62.0,   125.0,  250.0,  500.0,
                                                              1000.0, 2000.0, 4000.0, 8000.0, 16000.0};
constexpr std::array<const char*, kEqBandCount> kEqBandLabels{"31", "62", "125", "250", "500",
                                                              "1k", "2k", "4k", "8k", "16k"};

struct BiquadCoefficients {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
};

// RBJ Audio EQ Cookbook peaking filter. One octave wide (Q = sqrt(2)).
BiquadCoefficients peakingFilter(double frequency, double gain_db, double sample_rate);
double magnitudeDb(const BiquadCoefficients& filter, double frequency, double sample_rate);

// A standard graphic equalizer: a manual preamp followed by 10 peaking bands.
struct EqualizerDesign {
    bool active = false;  // false when disabled or flat: audio passes through untouched
    std::array<bool, kEqBandCount> band_active{};
    std::array<BiquadCoefficients, kEqBandCount> bands{};
    double preamp_db = 0.0;
    double preamp_gain = 1.0;
    // Highest gain of preamp plus bands across 20 Hz to 20 kHz. Above 0 dB, loud
    // passages can clip, so Settings shows a warning.
    double peak_db = 0.0;
};

EqualizerDesign designEqualizer(const std::array<int, kEqBandCount>& gains_db, int preamp_db, bool enabled,
                                double sample_rate);
// Combined response of every active band, without the pre-gain.
double responseDb(const EqualizerDesign& design, double frequency, double sample_rate);

// The preamp that keeps the bands from clipping: minus their peak boost, rounded up to whole dB.
// 0 when nothing is boosted; never below kEqMinAutoPreampDb, which covers every curve.
int autoPreampDb(const std::array<int, kEqBandCount>& gains_db);
// The preamp in use: the automatic one, or the one set by hand.
int effectivePreampDb(const AppSettings& settings);
// How much louder the bands make music, in LU: the change in K-weighted loudness of pink
// noise between 500 Hz and 2 kHz, whose equal energy per octave music's spectrum roughly follows.
double loudnessGainDb(const std::array<int, kEqBandCount>& gains_db);
// How much EQ loudness match changes the system volume so music sounds as loud as with the
// equalizer off: it cancels the preamp and the bands' loudness. 0 when the equalizer or
// EQ loudness match is off.
double loudnessMatchDb(const AppSettings& settings);

// Real-time processor. Runs on the audio thread; it never allocates or locks.
class GraphicEqualizer {
public:
    static constexpr std::size_t kMaxChannels = 2;

    void apply(const EqualizerDesign& design);
    bool active() const noexcept { return _design.active; }
    void process(float* interleaved, std::size_t frames, std::size_t channels);
    void reset();

private:
    struct State {
        double z1 = 0.0;
        double z2 = 0.0;
    };

    EqualizerDesign _design;
    std::array<std::array<State, kMaxChannels>, kEqBandCount> _state{};
};

}  // namespace music::audio
