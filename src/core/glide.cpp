#include "core/glide.hpp"

#include <algorithm>
#include <cmath>

namespace music {

float glideSpeed(const GlideCurve& curve, std::uint32_t sliding_ms)
{
    return std::min(curve.top_speed,
                    curve.start_speed + curve.speed_gain * static_cast<float>(sliding_ms) / 1000.0f);
}

std::uint32_t TiltGesture::repeatMsAt(float degrees)
{
    const float lean =
        std::clamp((std::abs(degrees) - kStartDegrees) / (kGlideDegrees - kStartDegrees), 0.0f, 1.0f);
    return kSlowRepeatMs - static_cast<std::uint32_t>(lean * static_cast<float>(kSlowRepeatMs - kFastRepeatMs));
}

float TiltGesture::glideSpeedAt(float degrees)
{
    if (std::abs(degrees) < kGlideDegrees) {
        return 0.0f;
    }
    // Picks up where the fastest steps leave off.
    const float fastest_steps = 1000.0f / static_cast<float>(kFastRepeatMs);
    const float lean =
        std::clamp((std::abs(degrees) - kGlideDegrees) / (kFullDegrees - kGlideDegrees), 0.0f, 1.0f);
    return fastest_steps + (kTopSpeed - fastest_steps) * lean;
}

void TiltGesture::reset() noexcept
{
    _direction = 0;
    _waiting_for_level = false;
    _recent_count = 0;
}

void TiltGesture::remember(float degrees, std::uint32_t now_ms)
{
    _recent[_recent_next] = {now_ms, degrees};
    _recent_next = (_recent_next + 1) % _recent.size();
    _recent_count = std::min(_recent_count + 1, _recent.size());
}

bool TiltGesture::turningBack(float degrees, std::uint32_t now_ms) const
{
    float peak = degrees;
    for (std::size_t index = 0; index < _recent_count; ++index) {
        if (now_ms - _recent[index].at <= kReturnWindowMs) {
            peak = std::max(peak, _recent[index].degrees);
        }
    }
    return peak - degrees >= kReturnDegrees;
}

TiltGesture::Step TiltGesture::update(float tilt_degrees, bool usable, bool reversed, std::uint32_t now_ms)
{
    Step step;
    if (!usable) {
        reset();
        return step;
    }
    const float degrees = std::abs(tilt_degrees);
    // On, a reading below zero goes forward; Reversed goes back.
    const int side = (tilt_degrees < 0.0f) != reversed ? 1 : -1;
    const bool turning_back = turningBack(degrees, now_ms);
    remember(degrees, now_ms);

    if (_waiting_for_level) {
        _waiting_for_level = degrees >= kStopDegrees;
        return step;
    }
    if (_direction == 0) {
        if (degrees >= kStartDegrees) {
            _direction = side;
            _last_step_at = now_ms;
            _repeating = false;
            step.move = side;  // a fresh tilt moves one card, like an arrow press
        }
        return step;
    }
    if (degrees < kStopDegrees || side != _direction || turning_back) {
        _waiting_for_level = degrees >= kStopDegrees;
        _direction = 0;
        return step;
    }
    if (!_repeating) {
        if (now_ms - _last_step_at < kFirstRepeatMs) {
            return step;
        }
        _repeating = true;
        _last_step_at = now_ms - repeatMsAt(degrees);  // the first repeat moves now
    }
    if (const float glide = glideSpeedAt(degrees); glide > 0.0f) {
        step.speed = static_cast<float>(_direction) * glide;
        _last_step_at = now_ms;  // easing back under the glide angle waits a full step
        return step;
    }
    // Measured from the last step, so leaning further brings the next one sooner.
    if (now_ms - _last_step_at >= repeatMsAt(degrees)) {
        step.move = _direction;
        _last_step_at = now_ms;
    }
    return step;
}

}  // namespace music
