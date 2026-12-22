#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace music::audio {

constexpr double kLoudnessLowHz = 500.0;
constexpr double kLoudnessHighHz = 2000.0;

// Integrated loudness of the 500 Hz to 2 kHz band, measured with BS.1770-style K-weighting
// and gating: 400 ms blocks every 100 ms, gated at -70 and then 10 LU below the ungated level.
// Feed it interleaved stereo at 48 kHz.
class LoudnessMeter {
public:
    void add(const float* interleaved_stereo, std::size_t frames);
    // Band-limited loudness in dB, or a very low value for silence.
    double integratedLufs() const;
    // The largest sample, 1.0 being full scale.
    float peak() const noexcept { return _peak; }

    static constexpr double kSilence = -70.0;

private:
    struct Biquad {
        double z1 = 0.0;
        double z2 = 0.0;
        double process(double input, const double (&b)[3], const double (&a)[2]);
    };

    std::array<Biquad, 2> _shelf{};
    std::array<Biquad, 2> _high_pass{};
    std::array<std::array<Biquad, 4>, 2> _band_pass{};
    double _hop_energy = 0.0;  // the current 100 ms, summed over both channels
    std::size_t _hop_frames = 0;
    std::array<double, 4> _hops{};  // the last four 100 ms hops make a 400 ms block
    std::size_t _hop_count = 0;
    std::vector<double> _blocks;  // each block's mean square
    float _peak = 0.0f;
};

}  // namespace music::audio
