#include "update.hpp"
#include "vision.hpp"

#include <chrono>
#include <stdexcept>

namespace {
void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}
}

int main(int argc, char** argv)
{
    using namespace std::chrono_literals;
    using retro::readUpdateVersion;
    check(readUpdateVersion("2.10.0\r\n", "2.9.0").message == "New version available", "Numeric version comparison");
    check(readUpdateVersion("2.1.0\n", "2.1.0").message == "Current version is up to date", "Same version");
    check(readUpdateVersion("2.0.0", "2.1.0").message == "Published version is older", "Old version");
    for (const auto* body : {"", "1.02.3", "1.2", "1.2.3.4", "1.2.3\n42", "1.2.3-beta"}) {
        check(readUpdateVersion(body, "2.1.0").version.empty(), "Reject malformed metadata");
    }
    check(retro::checkUpdate("http://invalid.example", "2.1.0", false).version.empty(), "Require HTTPS");

    retro::PalmShutter shutter;
    const auto initial = retro::PalmShutter::Clock::time_point(1s);
    const auto see = [&](bool palm, auto offset) { return shutter.observe(palm, initial + offset); };
    check(!see(true, 0ms) && !see(true, 300ms), "No premature capture");
    check(see(true, 600ms) && !see(true, 900ms), "Fire once while held");
    check(!see(false, 1200ms) && !see(true, 1500ms), "One missing observation cannot rearm");
    check(!see(false, 1800ms) && !see(false, 2100ms), "Release before rearming");
    check(!see(true, 2400ms) && !see(true, 2700ms) && see(true, 3000ms), "New held gesture");
    shutter.reset();
    check(!see(true, 3300ms) && !see(true, 4000ms) && !see(true, 6000ms), "Stale samples reset hold timer");

    if (argc == 2) {
        auto detector = retro::makeVision(argv[1], false);
        check(bool(detector), "OpenCV model runtime is present");
        const auto result = detector->detect({320,240,std::vector<std::uint8_t>(320*240*3, 127)}, true, true);
        check(!result.palm && !result.face, "Models load and reject a solid image");
    }
}
