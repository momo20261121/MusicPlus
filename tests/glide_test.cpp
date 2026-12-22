#include "core/glide.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

using music::TiltGesture;

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

bool near(float a, float b) { return std::abs(a - b) < 0.01f; }

constexpr std::uint32_t kSample = 50;  // the sensor reads 20 times a second
constexpr std::uint32_t kFirst = TiltGesture::kFirstRepeatMs;

// Holds the device at `degrees` from `from` to `to` ms, one reading per sample; returns the last
// step and adds up the cards moved in `moves`.
TiltGesture::Step hold(TiltGesture& tilt, float degrees, std::uint32_t from, std::uint32_t to, int* moves = nullptr)
{
    TiltGesture::Step step;
    for (std::uint32_t now = from; now <= to; now += kSample) {
        step = tilt.update(degrees, true, false, now);
        if (moves) {
            *moves += step.move;
        }
    }
    return step;
}

void testKeyGlide()
{
    require(near(music::glideSpeed(music::kKeyGlide, 0), 5.0f), "a key slide should start at 5 cards a second");
    require(near(music::glideSpeed(music::kKeyGlide, 1000), 15.0f), "a key slide should speed up the longer it is held");
    require(near(music::glideSpeed(music::kKeyGlide, 10'000), 30.0f), "a key slide should stop at its top speed");
}

void testQuickTiltMovesOneCard()
{
    TiltGesture tilt;
    int moves = 0;
    hold(tilt, -25.0f, 0, 300, &moves);
    const auto step = hold(tilt, 0.0f, 350, 500, &moves);
    require(moves == 1 && step.speed == 0.0f, "a quick tilt did not move exactly one card");
}

void testHoldingRepeatsSteps()
{
    TiltGesture tilt;
    int moves = 0;
    hold(tilt, 12.0f, 0, kFirst - kSample, &moves);
    require(moves == -1, "a held tilt repeated before the first repeat's wait");
    // At the start angle: a repeat at 500 ms, then one every 400 ms (900, 1300, 1700).
    const auto step = hold(tilt, 12.0f, kFirst, 1700, &moves);
    require(moves == -5 && step.speed == 0.0f, "a slight lean did not step one card every 400 ms");
}

void testLeaningFurtherStepsFaster()
{
    require(TiltGesture::repeatMsAt(12.0f) == 400 && TiltGesture::repeatMsAt(22.0f) == 250 &&
                TiltGesture::repeatMsAt(32.0f) == 100,
            "the step interval did not shorten with the lean");
    TiltGesture tilt;
    int moves = 0;
    hold(tilt, 25.0f, 0, kFirst, &moves);  // the first move and the first repeat
    hold(tilt, 25.0f, kFirst + kSample, kFirst + 150, &moves);
    require(moves == -2, "a step came too soon at a 25 degree lean");
    // Leaning further right after a step brings the next one sooner, measured from that step.
    hold(tilt, 31.0f, kFirst + 200, kFirst + 200, &moves);
    require(moves == -3, "leaning further did not bring the next step sooner");
}

void testFarLeanGlides()
{
    require(TiltGesture::glideSpeedAt(31.0f) == 0.0f, "a lean under the glide angle slid");
    require(near(TiltGesture::glideSpeedAt(32.0f), 10.0f) && near(TiltGesture::glideSpeedAt(40.0f), 30.0f),
            "the glide did not run from the fastest steps to the top speed");
    TiltGesture tilt;
    require(hold(tilt, 33.0f, 0, kFirst - kSample).speed == 0.0f, "the glide started before the first repeat's wait");
    require(near(hold(tilt, 33.0f, kFirst, kFirst).speed, -12.5f), "a far lean did not glide");
    // Easing back under the glide angle stops the glide and waits a full step (115 ms at 31
    // degrees) before stepping.
    int moves = 0;
    const auto step = hold(tilt, 31.0f, kFirst + 50, kFirst + 100, &moves);
    require(step.speed == 0.0f && moves == 0, "easing out of the glide stepped too soon");
    hold(tilt, 31.0f, kFirst + 150, kFirst + 150, &moves);
    require(moves == -1, "easing out of the glide did not go back to steps");
}

void testTurningBackStopsAtOnce()
{
    TiltGesture tilt;
    hold(tilt, 30.0f, 0, kFirst + 500);
    // A quick turn back: 30 to 22 degrees in one sample, still above the stop angle.
    auto step = tilt.update(22.0f, true, false, kFirst + 550);
    require(step.speed == 0.0f && step.move == 0, "turning back quickly did not stop the steps");
    // Still tilted, it doesn't start again until the device comes back near level.
    int moves = 0;
    step = hold(tilt, 22.0f, kFirst + 600, kFirst + 2000, &moves);
    require(moves == 0 && step.speed == 0.0f, "the tilt started again without coming back to level");
    hold(tilt, 5.0f, kFirst + 2050, kFirst + 2100);
    moves = 0;
    hold(tilt, 25.0f, kFirst + 2150, kFirst + 2200, &moves);
    require(moves == -1, "a fresh tilt after leveling did not count");
}

void testDeadZone()
{
    TiltGesture tilt;
    int moves = 0;
    hold(tilt, 11.0f, 0, 1000, &moves);
    require(moves == 0, "a tilt under the start angle moved");
    hold(tilt, 13.0f, 1050, 1050, &moves);
    require(moves == -1, "a tilt past the start angle did not move");
    hold(tilt, 11.0f, 1100, 1050 + kFirst, &moves);
    require(moves == -2, "easing into the gap stopped the steps");
    hold(tilt, 9.0f, 1600, 3000, &moves);
    require(moves == -2, "coming back under the stop angle kept stepping");
}

void testReversedAndUnusable()
{
    TiltGesture tilt;
    require(tilt.update(-25.0f, true, true, 0).move == -1, "Reversed did not flip the direction");
    require(tilt.update(-25.0f, false, true, 50).move == 0, "an unusable reading moved a card");
    require(tilt.update(-25.0f, false, true, 1000).speed == 0.0f, "an unusable reading kept sliding");
    require(tilt.update(-25.0f, true, true, 1050).move == -1, "a tilt after a shake did not count as fresh");
}

}  // namespace

int main()
{
    testKeyGlide();
    testQuickTiltMovesOneCard();
    testHoldingRepeatsSteps();
    testLeaningFurtherStepsFaster();
    testFarLeanGlides();
    testTurningBackStopsAtOnce();
    testDeadZone();
    testReversedAndUnusable();
    std::cout << "glide tests passed\n";
    return 0;
}
