#include "models/sleep_timer.hpp"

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

}  // namespace

int main()
{
    music::SleepTimer timer;
    require(!timer.active() && timer.describe(0) == "Off" && timer.volume(0) == 1.0f, "a new timer was on");

    timer.choose(3, 1000);  // 30 min
    require(timer.active() && timer.describe(1000) == "30 min left", "30 minutes did not start");
    require(timer.describe(1000 + 29 * 60000 + 1) == "1 min left", "the last minute did not round up");
    require(timer.volume(1000 + 30 * 60000 - 20000) == 1.0f, "it faded too early");
    const float halfway = timer.volume(1000 + 30 * 60000 - music::SleepTimer::kFadeMs / 2);
    require(halfway > 0.45f && halfway < 0.55f, "it was not halfway faded 5 s before the end");
    require(!timer.expired(1000 + 30 * 60000 - 1) && timer.expired(1000 + 30 * 60000), "it did not end on time");

    timer.choose(music::SleepTimer::kEndOfSong, 5000);
    require(timer.endOfSong() && !timer.remainingMs(5000) && timer.describe(5000) == "End of song" &&
                !timer.expired(99999999),
            "End of song kept counting minutes");
    timer.cancel();
    require(!timer.active(), "cancel did not turn it off");
    require(music::SleepTimer::choiceName(6) == "90 min", "the longest choice was not 90 min");

    std::cout << "sleep timer tests passed\n";
    return 0;
}
