#pragma once

#include <cstdint>
#include <vector>

namespace retro {
struct Frame {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgb;
    explicit operator bool() const;
};

enum class Filter { Original, Gamma, Equalize, Sharpen, FloydSteinberg, Sierra };
struct Raster {
    static constexpr int width = 384;
    static constexpr int stride = width / 8;
    int height = 0;
    std::vector<std::uint8_t> bits;
};

Frame resize(const Frame&, int width, int height);
Frame apply(const Frame&, Filter, double gamma = 1.8);
Raster rasterize(const Frame&, Filter);
Frame preview(const Raster&);
Raster earlyFloyd(std::vector<std::uint8_t> luma, int height);
Raster earlyFloyd(const Frame& source);
}
