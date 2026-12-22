#include "camera_switch.hpp"
#include <iostream>

namespace {
class Mock final : public retro::Camera {
public:
    explicit Mock(int id) : id(id) {}
    std::pair<retro::Frame, std::string> latest() override
    {
        if (!id) return {};
        return {{1, 1, {static_cast<std::uint8_t>(id), 0, 0}}, {}};
    }
private:
    int id;
};
std::unique_ptr<retro::Camera> backend(const std::string& source)
{
    return std::make_unique<Mock>(source == "/dev/video0" ? 1 : source == "csi" ? 2 : 0);
}
}

int main()
{
    using Switch = retro::CameraSwitch;
    using namespace std::chrono_literals;
    const auto now = Switch::Clock::now();
    Switch failed("/dev/video0", backend);
    Switch good("/dev/video0", backend);
    const bool ok = !failed.request("", now) && !failed.request("/dev/video0", now) &&
        failed.request("/dev/no-frame", now) && !failed.request("csi", now) &&
        failed.poll(now) == Switch::Result::Pending && failed.latest().first.rgb[0] == 1 &&
        failed.poll(now + 6s) == Switch::Result::NoFrames &&
        failed.source() == "/dev/video0" && failed.latest().first.rgb[0] == 1 &&
        good.request("csi", now) && good.source() == "/dev/video0" &&
        good.poll(now) == Switch::Result::Changed && good.source() == "csi" &&
        good.latest().first.rgb[0] == 2 && !good.pending();
    if (!ok) std::cerr << "Camera switch invariant failed\n";
    return ok ? 0 : 1;
}
