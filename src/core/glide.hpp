#pragma once

#include <array>
#include <cstdint>

namespace music {

// How holding an arrow slides Cover Flow. A hold shorter than `after_ms` moves a single card; a
// longer one slides, starting at `start_speed` and speeding up by `speed_gain` each second, up to
// `top_speed`. Speeds are in cards per second.
struct GlideCurve {
    std::uint32_t after_ms;
    float start_speed;
    float speed_gain;
    float top_speed;
};

constexpr GlideCurve kKeyGlide{350, 5.0f, 10.0f, 30.0f};  // top speed after 2.5 s

// How fast a key slide goes once it has been sliding for `sliding_ms`.
float glideSpeed(const GlideCurve& curve, std::uint32_t sliding_ms);

// Tilting Cover Flow, stepping like a game controller's stick. Tilting past kStartDegrees moves
// one card. Staying tilted repeats that, one card at a time: the first repeat after
// kFirstRepeatMs, then one every kSlowRepeatMs near the start angle, down to kFastRepeatMs at
// kGlideDegrees, so every stop lands on a card. Leaning past kGlideDegrees slides smoothly
// instead, up to kTopSpeed at kFullDegrees, for long distances. Tilting stops at once when the
// device turns back toward level quickly (kReturnDegrees within kReturnWindowMs), or comes back
// under kStopDegrees; after a quick stop, tilting counts again only once the device is back under
// kStopDegrees.
class TiltGesture {
public:
    static constexpr float kStartDegrees = 12.0f;
    static constexpr float kStopDegrees = 10.0f;
    static constexpr std::uint32_t kFirstRepeatMs = 500;
    static constexpr std::uint32_t kSlowRepeatMs = 400;
    static constexpr std::uint32_t kFastRepeatMs = 100;
    static constexpr float kGlideDegrees = 32.0f;
    static constexpr float kFullDegrees = 40.0f;
    static constexpr float kTopSpeed = 30.0f;  // cards per second
    static constexpr float kReturnDegrees = 5.0f;
    static constexpr std::uint32_t kReturnWindowMs = 150;

    struct Step {
        int move = 0;        // a single card to move now: -1, 0, or 1
        float speed = 0.0f;  // the smooth slide, in cards per second; negative goes back
    };

    // `usable` is false while the reading can't be trusted, such as during a shake. `reversed`
    // flips which way a tilt goes.
    Step update(float tilt_degrees, bool usable, bool reversed, std::uint32_t now_ms);
    void reset() noexcept;

    // The time between repeated steps when the device leans `degrees` either way.
    static std::uint32_t repeatMsAt(float degrees);
    // The smooth slide's speed at `degrees` either way; 0 below kGlideDegrees.
    static float glideSpeedAt(float degrees);

private:
    struct Sample {
        std::uint32_t at = 0;
        float degrees = 0.0f;  // how far it leaned, either way
    };

    int _direction = 0;  // -1 or 1 while tilted
    std::uint32_t _last_step_at = 0;  // the last card moved, or the last moment of a smooth slide
    bool _repeating = false;          // past the first repeat's wait
    bool _waiting_for_level = false;  // stopped by a quick turn back; waiting to come back near level
    std::array<Sample, 8> _recent{};  // the last few readings, for spotting a quick turn back
    std::size_t _recent_count = 0;
    std::size_t _recent_next = 0;

    void remember(float degrees, std::uint32_t now_ms);
    bool turningBack(float degrees, std::uint32_t now_ms) const;
};

}  // namespace music
