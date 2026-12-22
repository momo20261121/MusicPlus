#include "audio/loudness_meter.hpp"

#include <algorithm>
#include <cmath>

namespace music::audio {
namespace {

// ITU-R BS.1770-4 K-weighting at 48 kHz: a high shelf (+4 dB treble), then the RLB high-pass.
constexpr double kShelfB[3] = {1.53512485958697, -2.69169618940638, 1.19839281085285};
constexpr double kShelfA[2] = {-1.69065929318241, 0.73248077421585};
constexpr double kHighPassB[3] = {1.0, -2.0, 1.0};
constexpr double kHighPassA[2] = {-1.99004745483398, 0.99007225036621};
// Fourth-order Butterworth high-pass at 500 Hz and low-pass at 2 kHz, each made
// of two biquads at 48 kHz (Q = 0.5411961 and 1.306563).
constexpr double kBandPassB[4][3] = {
    {0.942008936688030, -1.884017873376061, 0.942008936688030},
    {0.974538047066236, -1.949076094132472, 0.974538047066236},
    {0.013749370199048, 0.027498740398095, 0.013749370199048},
    {0.015501708361147, 0.031003416722294, 0.015501708361147},
};
constexpr double kBandPassA[4][2] = {
    {-1.881998798435473, 0.886036948316649},
    {-1.946987297229548, 0.951164891035397},
    {-1.559054301141692, 0.614051781937882},
    {-1.757753609482727, 0.819760442927314},
};
constexpr std::size_t kHopFrames = 4800;  // 100 ms at 48 kHz

double lufs(double mean_square) { return -0.691 + 10.0 * std::log10(std::max(mean_square, 1e-20)); }

}  // namespace

double LoudnessMeter::Biquad::process(double input, const double (&b)[3], const double (&a)[2])
{
    // Transposed direct form II.
    const double output = b[0] * input + z1;
    z1 = b[1] * input - a[0] * output + z2;
    z2 = b[2] * input - a[1] * output;
    return output;
}

void LoudnessMeter::add(const float* interleaved_stereo, std::size_t frames)
{
    for (std::size_t frame = 0; frame < frames; ++frame) {
        for (std::size_t channel = 0; channel < 2; ++channel) {
            const float sample = interleaved_stereo[frame * 2 + channel];
            _peak = std::max(_peak, std::fabs(sample));
            double weighted = _high_pass[channel].process(
                _shelf[channel].process(sample, kShelfB, kShelfA), kHighPassB, kHighPassA);
            for (std::size_t stage = 0; stage < _band_pass[channel].size(); ++stage) {
                weighted = _band_pass[channel][stage].process(weighted, kBandPassB[stage], kBandPassA[stage]);
            }
            _hop_energy += weighted * weighted;
        }
        if (++_hop_frames == kHopFrames) {
            _hops[_hop_count % _hops.size()] = _hop_energy / static_cast<double>(kHopFrames);
            ++_hop_count;
            _hop_energy = 0.0;
            _hop_frames = 0;
            if (_hop_count >= _hops.size()) {
                double block = 0.0;
                for (const double hop : _hops) {
                    block += hop;
                }
                _blocks.push_back(block / static_cast<double>(_hops.size()));
            }
        }
    }
}

double LoudnessMeter::integratedLufs() const
{
    // Absolute gate, then a relative gate 10 LU below the loudness of what passed it.
    double sum = 0.0;
    std::size_t count = 0;
    for (const double block : _blocks) {
        if (lufs(block) > kSilence) {
            sum += block;
            ++count;
        }
    }
    if (count == 0) {
        return kSilence;
    }
    const double relative_gate = lufs(sum / static_cast<double>(count)) - 10.0;
    sum = 0.0;
    count = 0;
    for (const double block : _blocks) {
        if (lufs(block) > relative_gate) {
            sum += block;
            ++count;
        }
    }
    return count == 0 ? kSilence : lufs(sum / static_cast<double>(count));
}

}  // namespace music::audio
