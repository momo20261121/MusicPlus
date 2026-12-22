#include "hal/motion_sensor.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>

#include <fcntl.h>
#include <unistd.h>

namespace music {
namespace {

constexpr float kStandardGravity = 9.80665f;
// 20 samples a second. Each sample is three reads on the I2C bus the audio chip shares, so
// reading no faster than tilt and shake need keeps that bus quiet.
constexpr std::uint32_t kSampleIntervalMs = 50;

// How quickly the gravity estimate follows the samples: the share of the gap it closes in
// kGravityStepMs, so it follows at the same speed at any sample rate.
constexpr float kGravitySmoothing = 0.2f;
constexpr float kGravityStepMs = 20.0f;
// The tilt follows faster, closing about 78% of a change each 50 ms sample, so leveling the
// device stops a slide within about a tenth of a second. A tilt is held still long enough that
// the extra jitter doesn't matter, and the tilt thresholds have a gap besides.
constexpr float kTiltSmoothing = 0.45f;

// A jolt is a sample this far from gravity. Four within the window make a shake.
constexpr float kJoltG = 1.0f;
constexpr std::uint32_t kJoltSpacingMs = 60;
constexpr int kJoltsPerShake = 4;
constexpr std::uint32_t kShakeWindowMs = 800;
constexpr std::uint32_t kShakeCooldownMs = 1500;
// After a jolt the tilt is unreliable until gravity settles again.
constexpr std::uint32_t kSteadyAfterMs = 400;

// The CardputerZero's BMI270 reads y as its sideways axis: tilting the right edge down lowers y.
constexpr int kSidewaysAxis = 1;
constexpr float kSidewaysSign = -1.0f;

std::filesystem::path findAccelerometer()
{
    namespace fs = std::filesystem;
    if (const char* override_dir = std::getenv("MUSIC_ACCEL_DIR"); override_dir && *override_dir) {
        return override_dir;
    }
    std::error_code error;
    for (fs::directory_iterator device("/sys/bus/iio/devices", error), end; !error && device != end;
         device.increment(error)) {
        if (fs::exists(device->path() / "in_accel_x_raw", error)) {
            return device->path();
        }
    }
    return {};
}

std::optional<float> readNumber(int file)
{
    char text[32];
    const ssize_t length = pread(file, text, sizeof(text) - 1, 0);
    if (length <= 0) {
        return std::nullopt;
    }
    text[length] = '\0';
    char* end = nullptr;
    const float value = std::strtof(text, &end);
    return end == text ? std::nullopt : std::optional{value};
}

}  // namespace

void MotionTracker::add(float x, float y, float z, std::uint32_t now_ms)
{
    const std::array<float, 3> sample{x, y, z};
    if (!_started) {
        _gravity = sample;
        _tilt_gravity = sample;
        _started = true;
        _last_sample_at = now_ms;
    }
    const float elapsed = static_cast<float>(now_ms - _last_sample_at);
    _last_sample_at = now_ms;
    const float steps = std::max(elapsed, 1.0f) / kGravityStepMs;
    const float follow = 1.0f - std::pow(1.0f - kGravitySmoothing, steps);
    const float tilt_follow = 1.0f - std::pow(1.0f - kTiltSmoothing, steps);

    float jolt = 0.0f;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const float difference = sample[axis] - _gravity[axis];
        jolt += difference * difference;
        _gravity[axis] += difference * follow;
        _tilt_gravity[axis] += (sample[axis] - _tilt_gravity[axis]) * tilt_follow;
    }
    jolt = std::sqrt(jolt);

    if (jolt > kJoltG && (!_ever_jolted || now_ms - _last_jolt_at >= kJoltSpacingMs)) {
        if (_jolts == 0 || now_ms - _first_jolt_at > kShakeWindowMs) {
            _jolts = 0;
            _first_jolt_at = now_ms;
        }
        ++_jolts;
        _last_jolt_at = now_ms;
        _ever_jolted = true;
        if (_jolts >= kJoltsPerShake && (!_ever_shaken || now_ms - _last_shake_at >= kShakeCooldownMs)) {
            ++_reading.shakes;
            _last_shake_at = now_ms;
            _ever_shaken = true;
            _jolts = 0;
        }
    }

    const float magnitude =
        std::sqrt(_gravity[0] * _gravity[0] + _gravity[1] * _gravity[1] + _gravity[2] * _gravity[2]);
    _reading.available = true;
    _reading.steady = magnitude > 0.5f && (!_ever_jolted || now_ms - _last_jolt_at >= kSteadyAfterMs);
    const float tilt_magnitude = std::sqrt(_tilt_gravity[0] * _tilt_gravity[0] + _tilt_gravity[1] * _tilt_gravity[1] +
                                           _tilt_gravity[2] * _tilt_gravity[2]);
    if (magnitude > 0.5f && tilt_magnitude > 0.5f) {
        const float sideways =
            std::clamp(kSidewaysSign * _tilt_gravity[kSidewaysAxis] / tilt_magnitude, -1.0f, 1.0f);
        _reading.tilt_degrees = std::asin(sideways) * 180.0f / static_cast<float>(M_PI);
    }
}

MotionSensor::~MotionSensor() { setActive(false); }

void MotionSensor::setActive(bool active)
{
    if (active == _running.load()) {
        return;
    }
    if (active) {
        std::filesystem::path directory = findAccelerometer();
        if (directory.empty()) {
            return;
        }
        _running = true;
        _thread = std::thread(&MotionSensor::run, this, std::move(directory));
        return;
    }
    _running = false;
    if (_thread.joinable()) {
        _thread.join();
    }
    std::lock_guard lock(_mutex);
    _reading = {};
}

MotionReading MotionSensor::reading() const
{
    std::lock_guard lock(_mutex);
    return _reading;
}

void MotionSensor::run(std::filesystem::path directory)
{
    float scale = 0.0f;
    std::ifstream(directory / "in_accel_scale") >> scale;
    std::array<int, 3> files{-1, -1, -1};
    const char* names[] = {"in_accel_x_raw", "in_accel_y_raw", "in_accel_z_raw"};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        files[axis] = open((directory / names[axis]).c_str(), O_RDONLY | O_CLOEXEC);
    }
    const bool usable = scale > 0.0f && std::all_of(files.begin(), files.end(), [](int file) { return file >= 0; });

    MotionTracker tracker;
    const auto started = std::chrono::steady_clock::now();
    while (usable && _running) {
        std::array<float, 3> sample{};
        bool complete = true;
        for (std::size_t axis = 0; axis < 3 && complete; ++axis) {
            const std::optional<float> raw = readNumber(files[axis]);
            complete = raw.has_value();
            sample[axis] = raw.value_or(0.0f) * scale / kStandardGravity;
        }
        if (complete) {
            const auto elapsed = std::chrono::steady_clock::now() - started;
            tracker.add(
                sample[0], sample[1], sample[2],
                static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()));
            std::lock_guard lock(_mutex);
            _reading = tracker.reading();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(kSampleIntervalMs));
    }
    for (int file : files) {
        if (file >= 0) {
            close(file);
        }
    }
}

}  // namespace music
