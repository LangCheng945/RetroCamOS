#include "devices.hpp"
#include <atomic>
#include <chrono>
#include <thread>
#include <iostream>
#include <string_view>
namespace retro {
Frame simulatedFrame(unsigned tick) { return {1, 1, {static_cast<std::uint8_t>(tick), 1, 2}}; }
Frame::operator bool() const { return width > 0 && height > 0 && rgb.size() == std::size_t(width) * height * 3; }
}
int main(int argc, char** argv) {
    if (argc != 2) return 10;
    const std::string_view mode = argv[1];
    auto camera = retro::makeCamera(mode == "sim" ? "" : "csi");
    if (mode == "sim") {
        auto [frame, message] = camera->latest();
        if (!frame || frame.width != 1 || !message.empty()) return 11;
        std::cout << "Simulated backend unchanged\n";
        return 0;
    }
    for (int i = 0; i < 280; ++i) {
        auto [frame, status] = camera->latest();
        if (mode == "missing" && status == "CSI needs rpicam-vid") {
            std::cout << "Missing executable reported without crashing\n";
            return 0;
        }
        if (mode == "stall" && status == "CSI camera unavailable. Retrying...") {
            std::cout << "Stalled source times out\n";
            return 0;
        }
        if (mode == "color" && frame) {
            if (frame.width != 640 || frame.height != 480 ||
                frame.rgb.front() < 240 || frame.rgb[1] > 10 || frame.rgb[2] > 10 ||
                frame.rgb[frame.rgb.size() - 3] < 240) return 12;
            std::cout << "640x480 red I420 frame decoded through makeCamera(csi)\n";
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return 13;
}