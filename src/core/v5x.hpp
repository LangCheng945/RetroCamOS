#pragma once

#include "imaging.hpp"

#include <chrono>
#include <memory>
#include <string>

namespace retro::v5x {
inline constexpr char serviceUuid[] = "0000ae30-0000-1000-8000-00805f9b34fb";
inline constexpr char commandUuid[] = "0000ae01-0000-1000-8000-00805f9b34fb";
inline constexpr char notifyUuid[] = "0000ae02-0000-1000-8000-00805f9b34fb";
inline constexpr char dataUuid[] = "0000ae03-0000-1000-8000-00805f9b34fb";
inline constexpr std::size_t chunkBytes = 480;

// Converts the original 384px pre-resized luma pipeline to the application's PBM raster.
Raster fromLuma(std::vector<std::uint8_t> luma, int height);
Raster fromFrame(const Frame& rgb);

class Link {
public:
    virtual ~Link() = default;
    virtual unsigned mtu() const = 0;
    virtual void command(const std::vector<std::uint8_t>&) = 0;
    virtual void data(const std::vector<std::uint8_t>&) = 0;
    virtual void wait(std::chrono::milliseconds) = 0;
};

void printDot(Link&, const Raster&);
std::unique_ptr<Link> connectBluez(const std::string& devicePath);
}
