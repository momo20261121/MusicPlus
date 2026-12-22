#include "audio/graphic_equalizer.hpp"
#include "audio/loudness_meter.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace music::audio {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kBandQ = 1.4142135623730951;
constexpr int kResponseSamples = 480;

}  // namespace

BiquadCoefficients peakingFilter(double frequency, double gain_db, double sample_rate)
{
    const double amplitude = std::pow(10.0, gain_db / 40.0);
    const double omega = 2.0 * kPi * frequency / sample_rate;
    const double alpha = std::sin(omega) / (2.0 * kBandQ);
    const double cos_omega = std::cos(omega);
    const double a0 = 1.0 + alpha / amplitude;

    BiquadCoefficients filter;
    filter.b0 = (1.0 + alpha * amplitude) / a0;
    filter.b1 = (-2.0 * cos_omega) / a0;
    filter.b2 = (1.0 - alpha * amplitude) / a0;
    filter.a1 = (-2.0 * cos_omega) / a0;
    filter.a2 = (1.0 - alpha / amplitude) / a0;
    return filter;
}

double magnitudeDb(const BiquadCoefficients& filter, double frequency, double sample_rate)
{
    const double omega = 2.0 * kPi * frequency / sample_rate;
    const std::complex<double> z1 = std::polar(1.0, -omega);
    const std::complex<double> z2 = z1 * z1;
    const std::complex<double> numerator = filter.b0 + filter.b1 * z1 + filter.b2 * z2;
    const std::complex<double> denominator = 1.0 + filter.a1 * z1 + filter.a2 * z2;
    return 20.0 * std::log10(std::abs(numerator / denominator));
}

EqualizerDesign designEqualizer(const std::array<int, kEqBandCount>& gains_db, int preamp_db, bool enabled,
                                double sample_rate)
{
    EqualizerDesign design;
    if (!enabled) {
        return design;
    }
    design.preamp_db = std::clamp(preamp_db, kEqMinAutoPreampDb, kEqMaxPreampDb);
    design.preamp_gain = std::pow(10.0, design.preamp_db / 20.0);
    design.active = design.preamp_db != 0.0;
    for (std::size_t band = 0; band < kEqBandCount; ++band) {
        const int gain = std::clamp(gains_db[band], kEqMinGainDb, kEqMaxGainDb);
        if (gain == 0) {
            continue;
        }
        design.band_active[band] = true;
        design.bands[band] = peakingFilter(kEqBandFrequencies[band], gain, sample_rate);
        design.active = true;
    }
    if (!design.active) {
        return design;
    }

    // Overlapping boosts add up between bands, so measure the combined curve.
    double peak_db = -1000.0;
    const double low = std::log(20.0);
    const double high = std::log(std::min(20000.0, sample_rate * 0.49));
    for (int i = 0; i <= kResponseSamples; ++i) {
        const double frequency = std::exp(low + (high - low) * i / kResponseSamples);
        peak_db = std::max(peak_db, responseDb(design, frequency, sample_rate));
    }
    for (const double frequency : kEqBandFrequencies) {
        peak_db = std::max(peak_db, responseDb(design, frequency, sample_rate));
    }
    design.peak_db = peak_db + design.preamp_db;
    return design;
}

int autoPreampDb(const std::array<int, kEqBandCount>& gains_db)
{
    const EqualizerDesign design = designEqualizer(gains_db, 0, true, 48000.0);
    if (!design.active || design.peak_db <= 0.0) {
        return 0;
    }
    // A hair of tolerance so a peak of exactly N dB doesn't round up to N + 1.
    return -std::clamp(static_cast<int>(std::ceil(design.peak_db - 0.01)), 0, -kEqMinAutoPreampDb);
}

int effectivePreampDb(const AppSettings& settings)
{
    return settings.eq_auto_preamp ? autoPreampDb(settings.eq_gains_db) : settings.eq_preamp_db;
}

double loudnessGainDb(const std::array<int, kEqBandCount>& gains_db)
{
    // ITU-R BS.1770-4 K-weighting at 48 kHz: a high shelf (+4 dB treble), then the RLB high-pass.
    constexpr double kSampleRate = 48000.0;
    constexpr BiquadCoefficients kShelf{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241,
                                        0.73248077421585};
    constexpr BiquadCoefficients kHighPass{1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621};

    const EqualizerDesign design = designEqualizer(gains_db, 0, true, kSampleRate);
    if (!design.active) {
        return 0.0;
    }
    const double low = std::log(kLoudnessLowHz);
    const double high = std::log(kLoudnessHighHz);
    double weighted = 0.0;
    double equalized = 0.0;
    for (int i = 0; i <= kResponseSamples; ++i) {
        // Log-spaced samples give each octave equal weight, as pink noise has.
        const double frequency = std::exp(low + (high - low) * i / kResponseSamples);
        const double weight = std::pow(
            10.0,
            (magnitudeDb(kShelf, frequency, kSampleRate) + magnitudeDb(kHighPass, frequency, kSampleRate)) / 10.0);
        weighted += weight;
        equalized += weight * std::pow(10.0, responseDb(design, frequency, kSampleRate) / 10.0);
    }
    return 10.0 * std::log10(equalized / weighted);
}

double loudnessMatchDb(const AppSettings& settings)
{
    if (!settings.eq_enabled || !settings.eq_loudness_match) {
        return 0.0;
    }
    return -(static_cast<double>(effectivePreampDb(settings)) + loudnessGainDb(settings.eq_gains_db));
}

double responseDb(const EqualizerDesign& design, double frequency, double sample_rate)
{
    double total = 0.0;
    for (std::size_t band = 0; band < kEqBandCount; ++band) {
        if (design.band_active[band]) {
            total += magnitudeDb(design.bands[band], frequency, sample_rate);
        }
    }
    return total;
}

void GraphicEqualizer::apply(const EqualizerDesign& design)
{
    const auto previous = _design.band_active;
    _design = design;
    // Keep the history of bands that stay on so slider moves don't click, and clear
    // bands that turn on so they don't replay stale samples.
    for (std::size_t band = 0; band < kEqBandCount; ++band) {
        if (!previous[band] || !_design.band_active[band]) {
            _state[band] = {};
        }
    }
}

void GraphicEqualizer::reset() { _state = {}; }

void GraphicEqualizer::process(float* interleaved, std::size_t frames, std::size_t channels)
{
    if (!_design.active || !interleaved || channels == 0 || channels > kMaxChannels) {
        return;
    }
    for (std::size_t frame = 0; frame < frames; ++frame) {
        for (std::size_t channel = 0; channel < channels; ++channel) {
            float& sample = interleaved[frame * channels + channel];
            double value = static_cast<double>(sample) * _design.preamp_gain;
            for (std::size_t band = 0; band < kEqBandCount; ++band) {
                if (!_design.band_active[band]) {
                    continue;
                }
                // Transposed direct form II in double precision.
                const BiquadCoefficients& filter = _design.bands[band];
                State& state = _state[band][channel];
                const double output = filter.b0 * value + state.z1;
                state.z1 = filter.b1 * value - filter.a1 * output + state.z2;
                state.z2 = filter.b2 * value - filter.a2 * output;
                value = output;
            }
            // Like any equalizer, boosts past full scale clip. Clip here, predictably,
            // instead of leaving it to the sound server.
            sample = static_cast<float>(std::clamp(value, -1.0, 1.0));
        }
    }
}

}  // namespace music::audio
