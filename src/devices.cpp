#include "devices.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unistd.h>
#include <atomic>

namespace retro {
namespace {
template<class Write>
void atomicWrite(const fs::path& path, Write write)
{
    auto tmp = path;
    tmp += ".part";
    try {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        write(file);
        file.close();
        fs::rename(tmp, path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(tmp, ignored);
        throw;
    }
}
}

Frame simulatedFrame(unsigned tick)
{
    Frame frame{480, 320, std::vector<std::uint8_t>(480 * 320 * 3)};
    for (int x = 0; x < frame.width; ++x) {
        const int ridge = 127 + int(42 * std::sin(x * .017) + 24 * std::sin(x * .042));
        const int near = 218 + int(19 * std::sin(x * .024) + 8 * std::sin(x * .06));
        const int dx = x - 338 - int(12 * std::sin((tick % 500) * .0125663706));
        for (int y = 0; y < frame.height; ++y) {
            const int dy = y - 83;
            auto* p = &frame.rgb[(y * frame.width + x) * 3];
            const int grain = ((x * 17 + y * 29 + x * y) % 13) - 6;
            int r = 93 + y / 2, g = 126 + y / 5, b = 153 - y / 5;
            if (dx * dx + dy * dy < 38 * 38) { r = 251; g = 204; b = 136; }
            if (y > ridge) { r = 67 + y / 12; g = 89 + y / 10; b = 106 + y / 10; }
            if (y > near) { r = 35 + y / 11; g = 65 + y / 13; b = 67 + y / 13; }
            p[0] = std::clamp(r + grain, 0, 255);
            p[1] = std::clamp(g + grain, 0, 255);
            p[2] = std::clamp(b + grain, 0, 255);
        }
    }
    return frame;
}

std::string battery(const fs::path& capacity, bool simulated)
{
    if (simulated) return "SIM  82%";
    std::ifstream file(capacity);
    int percentage;
    if (file >> percentage && percentage >= 0 && percentage <= 100)
        return std::to_string(percentage) + "%";
    return "BAT  --";
}

fs::path newJob(const fs::path& directory, const char* extension)
{
    static std::atomic<unsigned> sequence{0};
    fs::create_directories(directory);
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    return directory / (std::to_string(us) + "-" + std::to_string(getpid()) + "-" +
                        std::to_string(sequence++) + extension);
}

void savePhoto(const fs::path& path, const Frame& frame)
{
    if (!frame) throw std::invalid_argument("No camera frame");
    atomicWrite(path, [&](auto& file) {
        file << "P6\n" << frame.width << ' ' << frame.height << "\n255\n";
        file.write(reinterpret_cast<const char*>(frame.rgb.data()), frame.rgb.size());
    });
}

void savePhotoBytes(const fs::path& path, const std::vector<std::uint8_t>& bytes)
{
    if (bytes.empty()) throw std::invalid_argument("Empty photo");
    atomicWrite(path, [&](auto& file) {
        file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    });
}

Frame loadPhoto(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    std::string magic;
    int w, h, max;
    if (!(file >> magic >> w >> h >> max) || magic != "P6" || max != 255 ||
        w <= 0 || h <= 0 || w > 4096 || h > 4096 || file.get() != '\n')
        throw std::runtime_error("Invalid photo");
    Frame frame{w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 3)};
    if (!file.read(reinterpret_cast<char*>(frame.rgb.data()), frame.rgb.size()))
        throw std::runtime_error("Incomplete photo");
    return frame;
}

void spool(const fs::path& path, const Raster& raster)
{
    if (raster.height <= 0 || raster.height > 4096 ||
        raster.bits.size() != std::size_t(Raster::stride) * raster.height)
        throw std::invalid_argument("Invalid print job");
    atomicWrite(path, [&](auto& file) {
        file << "P4\n" << Raster::width << ' ' << raster.height << '\n';
        file.write(reinterpret_cast<const char*>(raster.bits.data()), raster.bits.size());
    });
}
}
