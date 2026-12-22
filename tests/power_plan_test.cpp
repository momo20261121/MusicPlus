#include "core/power_plan.hpp"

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

void testScreenTimeout()
{
    require(!music::planPower(30, 10'000, true, true, false).screen_off, "the screen went off early");
    require(music::planPower(30, 30'000, true, true, false).screen_off, "the screen timeout did not apply");
    require(!music::planPower(0, 3'600'000, true, true, false).screen_off, "Never turned the screen off");
}

void testRest()
{
    require(music::planPower(0, 0, true, true, false).rest_ms == 50, "the screen on should run 20 passes a second");
    require(music::planPower(60, 10'000, false, true, false).rest_ms == 100,
            "playing with the screen off should rest a little");
    require(music::planPower(60, 10'000, false, false, false).rest_ms == 1000,
            "paused with the screen off should rest the most");
    require(music::planPower(15, 20'000, true, false, false).rest_ms == 1000,
            "once the timeout passes, the plan should rest as if the screen were off");
    require(music::planPower(60, 10'000, false, false, true).rest_ms == 50, "a held key should keep the loop on time");
}

}  // namespace

int main()
{
    testScreenTimeout();
    testRest();
    std::cout << "power_plan_test: PASS\n";
    return 0;
}
