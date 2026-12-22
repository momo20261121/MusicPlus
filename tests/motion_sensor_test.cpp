#include "hal/motion_sensor.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

constexpr float kPi = 3.14159265f;

// The device samples every 50 ms.
constexpr std::uint32_t kStep = 50;

// Holds the device tilted sideways by `degrees` (positive: right edge lower) for `ms`.
void hold(music::MotionTracker& tracker, float degrees, std::uint32_t& now, std::uint32_t ms)
{
    const float radians = degrees * kPi / 180.0f;
    for (std::uint32_t end = now + ms; now < end; now += kStep) {
        tracker.add(0.0f, -std::sin(radians), std::cos(radians), now);
    }
}

void testTilt()
{
    music::MotionTracker tracker;
    std::uint32_t now = 0;
    hold(tracker, 0.0f, now, 500);
    require(tracker.reading().available && tracker.reading().steady, "a still device should read steady");
    require(std::abs(tracker.reading().tilt_degrees) < 0.5f, "flat should read no tilt");
    hold(tracker, 30.0f, now, 500);
    require(std::abs(tracker.reading().tilt_degrees - 30.0f) < 1.0f, "tilting right should read positive");
    hold(tracker, -20.0f, now, 500);
    require(std::abs(tracker.reading().tilt_degrees + 20.0f) < 1.0f, "tilting left should read negative");
    require(tracker.reading().shakes == 0, "slow tilting should not count as a shake");
    // Leveling shows up within two samples, so a slide stops promptly.
    hold(tracker, 0.0f, now, 2 * kStep);
    require(std::abs(tracker.reading().tilt_degrees) < 2.0f, "the tilt was slow to follow the device back to level");
}

void testShake()
{
    music::MotionTracker tracker;
    std::uint32_t now = 0;
    hold(tracker, 0.0f, now, 500);

    // One bump, such as setting the device down, is not a shake.
    tracker.add(0.0f, 2.0f, 1.0f, now);
    now += kStep;
    require(!tracker.reading().steady, "a jolt should make the tilt unsteady");
    hold(tracker, 0.0f, now, 600);
    require(tracker.reading().shakes == 0 && tracker.reading().steady, "a single bump should not be a shake");

    // Shaking side to side at about 6 Hz.
    for (int swing = 0; swing < 6; ++swing) {
        tracker.add(0.0f, swing % 2 == 0 ? 2.0f : -2.0f, 1.0f, now);
        now += kStep;
        hold(tracker, 0.0f, now, kStep);
    }
    require(tracker.reading().shakes == 1, "shaking should count one shake");
    hold(tracker, 0.0f, now, 600);
    require(tracker.reading().steady, "the tilt should be steady again after shaking");

    // Shaking again once the cooldown has passed counts again.
    hold(tracker, 0.0f, now, 1500);
    for (int swing = 0; swing < 6; ++swing) {
        tracker.add(0.0f, swing % 2 == 0 ? 2.0f : -2.0f, 1.0f, now);
        now += kStep;
        hold(tracker, 0.0f, now, kStep);
    }
    require(tracker.reading().shakes == 2, "a second shake should count after the cooldown");
}

}  // namespace

int main()
{
    testTilt();
    testShake();
    std::cout << "motion_sensor_test: PASS\n";
    return 0;
}
