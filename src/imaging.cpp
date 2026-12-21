#include "imaging.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace retro {
namespace {
constexpr int limit = 4096;
bool validSize(int w, int h) { return w > 0 && h > 0 && w <= limit && h <= limit; }

struct Tap { int dx, dy, weight; };
constexpr Tap floyd[] = {{1,0,7}, {-1,1,3}, {0,1,5}, {1,1,1}};
constexpr Tap sierra[] = {{1,0,5}, {2,0,3}, {-2,1,2}, {-1,1,4}, {0,1,5},
                          {1,1,4}, {2,1,2}, {-1,2,2}, {0,2,3}, {1,2,2}};

template<std::size_t N>
Frame diffuse(Frame result, const Tap (&taps)[N], float divisor)
{
    const int w = result.width;
    std::array<std::vector<float>, 3> errors;
    for (auto& row : errors) row.resize(w);
    for (int y = 0; y < result.height; ++y) {
        auto& current = errors[y % 3];
        for (int x = 0; x < w; ++x) {
            auto* p = &result.rgb[3 * (y * w + x)];
            const float gray = (77 * p[0] + 150 * p[1] + 29 * p[2]) / 256.0f;
            const float level = gray + current[x];
            const std::uint8_t quantized = level >= 128.0f ? 255 : 0;
            std::fill_n(p, 3, quantized);
            for (auto tap : taps) {
                const int col = x + tap.dx;
                if (col >= 0 && col < w && y + tap.dy < result.height)
                    errors[(y + tap.dy) % 3][col] += (level - quantized) * tap.weight / divisor;
            }
        }
        std::fill(current.begin(), current.end(), 0.0f);
    }
    return result;
}

int luminance(const std::uint8_t* p)
{
    return (77 * p[0] + 150 * p[1] + 29 * p[2] + 128) >> 8;
}
}

Frame::operator bool() const
{
    return validSize(width, height) && rgb.size() == std::size_t(width) * height * 3;
}

Frame resize(const Frame& source, int w, int h)
{
    if (!source || !validSize(w, h)) throw std::invalid_argument("Invalid image size");
    Frame result{w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 3)};
    for (int y = 0; y < h; ++y) {
        const double sy = std::clamp((y + 0.5) * source.height / h - 0.5, 0.0, source.height - 1.0);
        const int y0 = int(sy), y1 = std::min(y0 + 1, source.height - 1);
        for (int x = 0; x < w; ++x) {
            const double sx = std::clamp((x + 0.5) * source.width / w - 0.5, 0.0, source.width - 1.0);
            const int x0 = int(sx), x1 = std::min(x0 + 1, source.width - 1);
            for (int c = 0; c < 3; ++c) {
                auto sample = [&](int px, int py) { return source.rgb[3 * (py * source.width + px) + c]; };
                const double top = sample(x0, y0) * (1 - (sx - x0)) + sample(x1, y0) * (sx - x0);
                const double bottom = sample(x0, y1) * (1 - (sx - x0)) + sample(x1, y1) * (sx - x0);
                result.rgb[3 * (y * w + x) + c] = std::lround(top * (1 - (sy - y0)) + bottom * (sy - y0));
            }
        }
    }
    return result;
}

Frame apply(const Frame& source, Filter filter, double gamma)
{
    if (!source) throw std::invalid_argument("Invalid image");
    switch (filter) {
    case Filter::FloydSteinberg: return diffuse(source, floyd, 16);
    case Filter::Sierra: return diffuse(source, sierra, 32);
    default: break;
    }
    Frame result = source;
    if (filter == Filter::Gamma) {
        if (!std::isfinite(gamma) || gamma <= 0) throw std::invalid_argument("Invalid gamma");
        std::array<std::uint8_t, 256> lut{};
        for (int i = 0; i < 256; ++i) lut[i] = std::lround(255 * std::pow(i / 255.0, 1 / gamma));
        for (auto& value : result.rgb) value = lut[value];
    } else if (filter == Filter::Equalize) {
        std::array<int, 256> hist{};
        for (std::size_t i = 0; i < source.rgb.size(); i += 3) ++hist[luminance(&source.rgb[i])];
        const int base = *std::find_if(hist.begin(), hist.end(), [](int n) { return n > 0; });
        const int pixels = source.width * source.height;
        if (base == pixels) return result;
        std::array<int, 256> lut{};
        int cdf = 0;
        for (int i = 0; i < 256; ++i) {
            cdf += hist[i];
            lut[i] = std::lround(255.0 * (cdf - base) / (pixels - base));
        }
        for (std::size_t i = 0; i < result.rgb.size(); i += 3) {
            const int y = luminance(&source.rgb[i]);
            for (int c = 0; c < 3; ++c)
                result.rgb[i + c] = std::clamp(int(source.rgb[i + c]) + lut[y] - y, 0, 255);
        }
    } else if (filter == Filter::Sharpen) {
        const int stride = 3 * source.width;
        for (int y = 1; y + 1 < source.height; ++y) {
            for (int x = 3; x < stride - 3; ++x) {
                const int i = y * stride + x;
                const auto& p = source.rgb;
                result.rgb[i] = std::clamp(5 * p[i] - p[i-3] - p[i+3] - p[i-stride] - p[i+stride], 0, 255);
            }
        }
    }
    return result;
}

Raster rasterize(const Frame& source, Filter filter)
{
    if (!source) throw std::invalid_argument("Invalid image");
    if (filter != Filter::FloydSteinberg && filter != Filter::Sierra)
        throw std::invalid_argument("Select a print dithering algorithm");
    const auto height = std::max(1L, std::lround(double(source.height) * Raster::width / source.width));
    if (height > limit) throw std::invalid_argument("Print image is too tall");
    const Frame bw = apply(resize(source, Raster::width, int(height)), filter);
    Raster raster{bw.height, std::vector<std::uint8_t>(Raster::stride * bw.height)};
    for (int y = 0; y < bw.height; ++y)
        for (int x = 0; x < Raster::width; ++x)
            if (bw.rgb[3 * (y * Raster::width + x)] == 0)
                raster.bits[y * Raster::stride + x / 8] |= 0x80 >> (x % 8);
    return raster;
}

Raster earlyFloyd(std::vector<std::uint8_t> luma, int height)
{
    constexpr int w = Raster::width;
    if (height < 1 || height > limit || luma.size() != std::size_t(w) * height)
        throw std::invalid_argument("Invalid early Floyd luma image");

    // 0913cam.ino uses a signed image and truncates each weighted error toward zero.
    const auto extrema = std::minmax_element(luma.begin(), luma.end());
    const int low = *extrema.first, high = *extrema.second;
    std::vector<std::int16_t> gray(luma.begin(), luma.end());
    if (high > low) {
        for (auto& pixel : gray) {
            const int stretched = (pixel - low) * 255 / (high - low);
            // Preserve separate multiply/add rounding on targets with fused multiply-add.
            const volatile double contrast = (stretched - 128) * 1.1;
            pixel = std::clamp(int(contrast + 128 + 45), 0, 255);
        }
    }

    Raster output{height, std::vector<std::uint8_t>(Raster::stride * height)};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < w; ++x) {
            const int sample = y * w + x;
            const int quantized = gray[sample] < 128 ? 0 : 255;
            if (quantized == 0) output.bits[y * Raster::stride + x / 8] |= 0x80 >> (x % 8);
            const int error = gray[sample] - quantized;
            for (const auto& tap : floyd) {
                if (x + tap.dx >= 0 && x + tap.dx < w && y + tap.dy < height)
                    gray[(y + tap.dy) * w + x + tap.dx] += error * tap.weight / 16;
            }
        }
    }
    return output;
}

Raster earlyFloyd(const Frame& source)
{
    if (!source) throw std::invalid_argument("Invalid image");
    constexpr int w = Raster::width;
    const int h = std::max(1, source.height * w / source.width);
    if (h > limit) throw std::invalid_argument("Print image is too tall");
    std::vector<std::uint8_t> gray(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int pixel = (y * source.height / h) * source.width + x * source.width / w;
            gray[y * w + x] = luminance(&source.rgb[pixel * 3]);
        }
    return earlyFloyd(std::move(gray), h);
}

Frame preview(const Raster& raster)
{
    if (raster.height <= 0 || raster.height > limit ||
        raster.bits.size() != std::size_t(Raster::stride) * raster.height)
        throw std::invalid_argument("Invalid print raster");
    Frame frame{Raster::width, raster.height, std::vector<std::uint8_t>(Raster::width * raster.height * 3)};
    for (int y = 0; y < raster.height; ++y)
        for (int x = 0; x < Raster::width; ++x) {
            const bool black = raster.bits[y * Raster::stride + x / 8] & (0x80 >> (x % 8));
            std::fill_n(&frame.rgb[3 * (y * Raster::width + x)], 3, black ? 0 : 255);
        }
    return frame;
}
}
