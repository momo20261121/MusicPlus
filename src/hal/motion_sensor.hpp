#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <thread>

namespace music {

// What the accelerometer says about how the device is held.
struct MotionReading {
    bool available = false;
    // Sideways tilt in degrees: positive with the right edge lower, negative with the left lower.
    float tilt_degrees = 0.0f;
    // False for a moment after a jolt, while the tilt can't be trusted.
    bool steady = false;
    // Counts shakes since the sensor started; compare with an earlier reading to see new ones.
    std::uint32_t shakes = 0;
};

// Turns accelerometer samples into a tilt and shakes. Kept apart from the sensor so tests can
// feed it samples.
class MotionTracker {
public:
    // One sample in g, in the sensor's axes, at `now_ms`.
    void add(float x, float y, float z, std::uint32_t now_ms);
    MotionReading reading() const noexcept { return _reading; }

private:
    std::array<float, 3> _gravity{};       // slow: what jolts and shakes are measured against
    std::array<float, 3> _tilt_gravity{};  // quick: what the tilt is read from, so it answers fast
    bool _started = false;
    std::uint32_t _last_sample_at = 0;
    std::uint32_t _last_jolt_at = 0;
    std::uint32_t _first_jolt_at = 0;
    std::uint32_t _last_shake_at = 0;
    int _jolts = 0;
    bool _ever_jolted = false;
    bool _ever_shaken = false;
    MotionReading _reading;
};

// The device's BMI270 accelerometer, read through Linux IIO sysfs 20 times a second on a
// background thread while active. Elsewhere, such as in the desktop build, it reads as unavailable. MUSIC_ACCEL_DIR
// can name a directory with in_accel_{x,y,z}_raw and in_accel_scale files to stand in for it.
class MotionSensor {
public:
    MotionSensor() = default;
    ~MotionSensor();

    MotionSensor(const MotionSensor&) = delete;
    MotionSensor& operator=(const MotionSensor&) = delete;

    // Starts or stops reading; stopped, it uses no I/O or CPU.
    void setActive(bool active);
    MotionReading reading() const;

private:
    std::thread _thread;
    std::atomic<bool> _running{false};
    mutable std::mutex _mutex;
    MotionReading _reading;

    void run(std::filesystem::path directory);
};

}  // namespace music
