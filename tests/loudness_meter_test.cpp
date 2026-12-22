#include "audio/loudness_meter.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

// Interleaved stereo at 48 kHz.
std::vector<float> sine(double frequency, double amplitude, double seconds, bool both_channels = true)
{
    const std::size_t frames = static_cast<std::size_t>(seconds * 48000.0);
    std::vector<float> samples(frames * 2, 0.0f);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const float value = static_cast<float>(amplitude * std::sin(2.0 * M_PI * frequency * frame / 48000.0));
        samples[frame * 2] = value;
        samples[frame * 2 + 1] = both_channels ? value : 0.0f;
    }
    return samples;
}

double measure(const std::vector<float>& samples)
{
    music::audio::LoudnessMeter meter;
    meter.add(samples.data(), samples.size() / 2);
    return meter.integratedLufs();
}

}  // namespace

int main()
{
    // The 997 Hz reference is in the middle of the measurement band.
    require(std::fabs(measure(sine(997.0, 1.0, 5.0, false)) + 3.01) < 0.1, "the reference tone did not read -3.01 LUFS");
    // The same tone at -20 dBFS in both channels reads -20 LUFS.
    require(std::fabs(measure(sine(997.0, 0.1, 5.0)) + 20.0) < 0.1, "a -20 dBFS tone did not read -20 LUFS");
    const double midrange = measure(sine(997.0, 0.1, 5.0));
    require(measure(sine(125.0, 0.1, 5.0)) < midrange - 35.0, "bass was counted in the midrange loudness");
    require(measure(sine(8000.0, 0.1, 5.0)) < midrange - 35.0, "treble was counted in the midrange loudness");
    auto mixed = sine(997.0, 0.1, 5.0);
    for (double frequency : {125.0, 8000.0}) {
        const auto outside = sine(frequency, 0.4, 5.0);
        for (std::size_t i = 0; i < mixed.size(); ++i) {
            mixed[i] += outside[i];
        }
    }
    require(std::fabs(measure(mixed) - midrange) < 0.1, "out-of-band boosts changed the measured midrange");

    // Silence between loud parts doesn't pull the loudness down: the gates leave it out.
    std::vector<float> gapped = sine(997.0, 0.1, 5.0);
    gapped.insert(gapped.end(), 48000 * 2 * 5, 0.0f);
    require(std::fabs(measure(gapped) + 20.0) < 0.2, "silence was not gated out");

    music::audio::LoudnessMeter meter;
    const auto loud = sine(125.0, 0.5, 1.0);
    meter.add(loud.data(), loud.size() / 2);
    require(std::fabs(meter.peak() - 0.5f) < 0.01f, "the peak was wrong");
    require(music::audio::LoudnessMeter().integratedLufs() == music::audio::LoudnessMeter::kSilence,
            "nothing measured was not silence");

    std::cout << "loudness meter tests passed\n";
    return 0;
}
