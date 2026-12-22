#include "models/battery_saver.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

using music::BatterySaver;
using music::BatterySaverStatus;
using music::WifiState;

void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

// A pretend radio: Wi-Fi state, whether switching works, and whether SSH is connected.
struct FakeRadio {
    WifiState wifi = WifiState::On;
    bool can_switch = true;
    bool ssh = false;
    int switches = 0;

    BatterySaver::Radio radio()
    {
        return {[this] { return wifi; },
                [this](bool on) {
                    if (!can_switch) {
                        return false;
                    }
                    ++switches;
                    wifi = on ? WifiState::On : WifiState::Off;
                    return true;
                },
                [this] { return ssh; }};
    }
};

std::filesystem::path marker(const char* name)
{
    const auto path = std::filesystem::temp_directory_path() / ("music_battery_saver_" + std::string(name));
    std::filesystem::remove(path);
    return path;
}

void step(BatterySaver& saver, std::uint32_t now)
{
    saver.update(now);
    saver.finishPending();
}

void testOnOffAndQuit()
{
    FakeRadio fake;
    const auto path = marker("on_off");
    BatterySaver saver(path, fake.radio());
    step(saver, 0);
    require(fake.wifi == WifiState::On && saver.status() == BatterySaverStatus::Off, "Wi-Fi changed while off");

    saver.setEnabled(true);
    step(saver, 100);
    require(fake.wifi == WifiState::Off && saver.status() == BatterySaverStatus::WifiOff, "turning on kept Wi-Fi on");
    require(std::filesystem::exists(path), "the marker was not written");
    step(saver, 20'000);
    require(fake.switches == 1, "Wi-Fi was switched more than once");

    saver.setEnabled(false);
    step(saver, 20'100);
    require(fake.wifi == WifiState::On && !std::filesystem::exists(path), "turning off left Wi-Fi off");

    saver.setEnabled(true);
    step(saver, 20'200);
    saver.shutdown();
    require(fake.wifi == WifiState::On && !std::filesystem::exists(path), "quitting left Wi-Fi off");
}

void testWaitsForSsh()
{
    FakeRadio fake;
    fake.ssh = true;
    BatterySaver saver(marker("ssh"), fake.radio());
    saver.setEnabled(true);
    step(saver, 0);
    require(fake.wifi == WifiState::On && saver.status() == BatterySaverStatus::Waiting, "SSH was cut off");
    fake.ssh = false;
    step(saver, BatterySaver::kRecheckMs - 1);
    require(fake.wifi == WifiState::On, "it checked again too soon");
    step(saver, BatterySaver::kRecheckMs);
    require(fake.wifi == WifiState::Off, "Wi-Fi stayed on after SSH disconnected");
}

void testLeavesUsersWifiAlone()
{
    FakeRadio fake;
    fake.wifi = WifiState::Off;
    BatterySaver saver(marker("users"), fake.radio());
    saver.setEnabled(true);
    step(saver, 0);
    saver.setEnabled(false);
    step(saver, 100);
    saver.shutdown();
    require(fake.wifi == WifiState::Off && fake.switches == 0, "Wi-Fi the user had turned off came back on");
}

void testCrashIsUndone()
{
    FakeRadio fake;
    const auto path = marker("crash");
    {
        BatterySaver crashed(path, fake.radio());
        crashed.setEnabled(true);
        step(crashed, 0);
    }  // no shutdown(): Music+ crashed with Wi-Fi off
    require(fake.wifi == WifiState::Off && std::filesystem::exists(path), "the test setup did not leave Wi-Fi off");
    BatterySaver restarted(path, fake.radio());
    restarted.setEnabled(false);
    step(restarted, 0);
    require(fake.wifi == WifiState::On && !std::filesystem::exists(path), "a crash left Wi-Fi off");
}

void testUnavailable()
{
    FakeRadio fake;
    fake.wifi = WifiState::Unknown;  // the desktop, or no permission to ask
    BatterySaver saver(marker("unavailable"), fake.radio());
    saver.setEnabled(true);
    step(saver, 0);
    require(saver.status() == BatterySaverStatus::Unavailable, "an unknown radio was not reported");
    step(saver, 60'000);
    require(fake.switches == 0, "it kept trying");
}

void testRemoteSessions()
{
    const char* header = "  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid\n";
    const std::string ssh = std::string(header) + "   0: 0A0000A2:0016 0A00000B:D431 01 00000000:00000000 00:00000000 00000000 0\n";
    const std::string listening =
        std::string(header) + "   0: 00000000:0016 00000000:0000 0A 00000000:00000000 00:00000000 00000000 0\n";
    const std::string vnc = std::string(header) + "   1: 0A0000A2:170D 0A00000B:C001 01 00000000:00000000 00:00000000 00000000 0\n";
    const std::string web = std::string(header) + "   2: 0A0000A2:9C40 8EFA4B0E:01BB 01 00000000:00000000 00:00000000 00000000 0\n";
    require(music::hasRemoteSession(ssh), "an SSH connection was missed");
    require(!music::hasRemoteSession(listening), "a listening SSH server counted as a session");
    require(music::hasRemoteSession(vnc), "a VNC connection was missed");
    require(!music::hasRemoteSession(web), "an outgoing HTTPS connection counted as a session");
}

}  // namespace

int main()
{
    testOnOffAndQuit();
    testWaitsForSsh();
    testLeavesUsersWifiAlone();
    testCrashIsUndone();
    testUnavailable();
    testRemoteSessions();
    std::cout << "battery saver tests passed\n";
    return 0;
}
