#include "v5x.hpp"
#include "legacy/RetroCam_APKExact_Core_v1.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace retro::v5x {
namespace {
constexpr int maxHeight = 4096;

std::uint8_t reverseBits(std::uint8_t value)
{
    value = ((value & 0x55) << 1) | ((value >> 1) & 0x55);
    value = ((value & 0x33) << 2) | ((value >> 2) & 0x33);
    return (value << 4) | (value >> 4);
}
}

Raster fromLuma(std::vector<std::uint8_t> luma, int height)
{
    if (height < 8 || height > maxHeight || height % 8 ||
        luma.size() != std::size_t(Raster::width) * height)
        throw std::invalid_argument("MXW01 luma must be 384 px wide and have a height divisible by 8");

    Raster raster{height, std::vector<std::uint8_t>(Raster::stride * height)};
    std::vector<std::uint8_t> scratch(luma.size()), lut(retrocam_apk::kClaheLutBytes);
    std::vector<std::int32_t> errors(luma.size());
    std::array<std::int32_t, retrocam_apk::kClaheBins> histogram{};
    const auto result = retrocam_apk::processGrayToPacked(luma.data(), scratch.data(), errors.data(),
        lut.data(), histogram.data(), raster.bits.data(), Raster::width, height, nullptr);
    if (result != retrocam_apk::Status::kOk) throw std::runtime_error("MXW01 legacy pipeline rejected input");
    std::transform(raster.bits.begin(), raster.bits.end(), raster.bits.begin(), reverseBits);
    return raster;
}

Raster fromFrame(const Frame& rgb)
{
    if (!rgb) throw std::invalid_argument("No RGB frame for MXW01");
    const int proportionalHeight = rgb.height * Raster::width / rgb.width;
    // The legacy CLAHE implementation only accepts complete tiles.
    const int height = std::max(8, (proportionalHeight + 4) / 8 * 8);
    if (height > maxHeight) throw std::invalid_argument("MXW01 image too tall");

    Frame gray{rgb.width, rgb.height, rgb.rgb};
    for (std::size_t i = 0; i < gray.rgb.size(); i += 3) {
        const auto y = (77 * rgb.rgb[i] + 150 * rgb.rgb[i + 1] + 29 * rgb.rgb[i + 2] + 128) >> 8;
        std::fill_n(gray.rgb.begin() + i, 3, std::uint8_t(y));
    }
    const auto scaled = resize(gray, Raster::width, height);
    std::vector<std::uint8_t> luma(Raster::width * height);
    for (std::size_t i = 0; i < luma.size(); ++i) luma[i] = scaled.rgb[i * 3];
    return fromLuma(std::move(luma), height);
}

void printDot(Link& link, const Raster& raster)
{
    if (raster.height < 1 || raster.height > maxHeight ||
        raster.bits.size() != std::size_t(raster.height) * Raster::stride)
        throw std::invalid_argument("Invalid MXW01 dot raster");
    if (link.mtu() < chunkBytes + 3)
        throw std::runtime_error("MXW01 requires ATT MTU >= 483 for the v4.11 480-byte chunks");

    using namespace std::chrono_literals;
    const auto cmd = [&](const std::vector<std::uint8_t>& bytes) {
        link.command(bytes);
        link.wait(300ms);
    };
    cmd({0x22,0x21,0xa7,0,0,0,0,0});
    cmd({0x22,0x21,0xb1,0,1,0,0,0,0xff});
    cmd({0x22,0x21,0xa1,0,1,0,0,0,0xff});
    cmd({0x22,0x21,0xa2,0,1,0,0x80,1,0x7f,0xff});
    cmd({0x22,0x21,0xa9,0,4,0,static_cast<std::uint8_t>(raster.height >> 8),
         static_cast<std::uint8_t>(raster.height & 255),0x30,0,0,0});
    link.wait(1200ms);
    std::vector<std::uint8_t> chunk;
    for (std::size_t offset = 0; offset < raster.bits.size(); offset += chunkBytes) {
        const auto size = std::min(chunkBytes, raster.bits.size() - offset);
        chunk.resize(size);
        std::transform(raster.bits.begin() + offset, raster.bits.begin() + offset + size,
                       chunk.begin(), reverseBits);
        link.data(chunk);
        link.wait(60ms);
    }
    cmd({0x22,0x21,0xad,0,1,0,0,0,0});
    link.wait(3000ms); // endPrintCommand() and its caller each delay 1500 ms.
}
}
