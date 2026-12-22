#include "core/power_plan.hpp"

namespace music {
namespace {

constexpr std::uint32_t kAwakeRestMs = 50;
constexpr std::uint32_t kPlayingRestMs = 100;
constexpr std::uint32_t kIdleRestMs = 1000;

}  // namespace

PowerPlan planPower(int screen_off_seconds, std::uint32_t idle_ms, bool screen_on, bool playing, bool key_held)
{
    PowerPlan plan;
    plan.screen_off = screen_off_seconds > 0 && idle_ms >= static_cast<std::uint32_t>(screen_off_seconds) * 1000U;
    if (key_held || (screen_on && !plan.screen_off)) {
        plan.rest_ms = kAwakeRestMs;
    } else {
        plan.rest_ms = playing ? kPlayingRestMs : kIdleRestMs;
    }
    return plan;
}

}  // namespace music
