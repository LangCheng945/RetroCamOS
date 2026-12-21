#include "core/v5x.hpp"
#include "core/legacy/RetroCam_APKExact_Core_v1.h"

#include <algorithm>
#include <array>
#include <stdexcept>

using namespace retro;

void expect(bool good, const char* reason)
{
    if (!good) throw std::runtime_error(reason);
}

struct Record final : v5x::Link {
    unsigned limit = 503;
    unsigned mtu() const override { return limit; }
    void command(const std::vector<std::uint8_t>& bytes) override
    {
        commands.push_back(bytes);
        events.push_back('C');
    }
    void data(const std::vector<std::uint8_t>& bytes) override
    {
        chunks.push_back(bytes);
        events.push_back('D');
    }
    void wait(std::chrono::milliseconds time) override
    {
        delays.push_back(time.count());
        events.push_back('W');
    }
    std::vector<std::vector<std::uint8_t>> commands, chunks;
    std::vector<int> delays;
    std::string events;
};

int main()
{
    constexpr int h = 288;
    // Generated from the original processing loop in the recovered 0913cam.ino.
    constexpr std::array<std::uint64_t, 4> oldFloyd{
        0xa30fc0e88475c125ULL, 0xf95006b412d75b25ULL,
        0x0f7eb022352b7db5dULL, 0xefc414a9767df686ULL
    };
    for (int pattern = 0; pattern < 4; ++pattern) {
        std::vector<std::uint8_t> input(Raster::width * h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < Raster::width; ++x)
                input[y * Raster::width + x] = pattern == 0 ? 0 : pattern == 1 ? 255 :
                    pattern == 2 ? (x + y) % 256 : (x * 17 + y * 31 + x * y) % 256;
        const auto floyd = earlyFloyd(input, h);
        std::uint64_t digest = 14695981039346656037ULL;
        for (const auto byte : floyd.bits) digest = (digest ^ byte) * 1099511628211ULL;
        expect(digest == oldFloyd[pattern], "0913cam early Floyd byte parity");

        auto gray = input;
        std::vector<std::uint8_t> scratch(input.size()), lut(retrocam_apk::kClaheLutBytes), expected(h * Raster::stride);
        std::vector<std::int32_t> work(input.size()), hist(retrocam_apk::kClaheBins);
        expect(retrocam_apk::processGrayToPacked(gray.data(), scratch.data(), work.data(), lut.data(),
            hist.data(), expected.data(), Raster::width, h, nullptr) == retrocam_apk::Status::kOk, "Legacy processing");
        const auto raster = v5x::fromLuma(input, h);
        const auto bitmap = preview(raster);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < Raster::width; ++x) {
                const bool oldBlack = expected[y * Raster::stride + x / 8] & (1u << (x % 8));
                expect((bitmap.rgb[3 * (y * Raster::width + x)] == 0) == oldBlack, "Pixel parity");
            }

        Record link;
        v5x::printDot(link, raster);
        const std::vector<std::vector<std::uint8_t>> commands{
            {0x22,0x21,0xa7,0,0,0,0,0},
            {0x22,0x21,0xb1,0,1,0,0,0,0xff},
            {0x22,0x21,0xa1,0,1,0,0,0,0xff},
            {0x22,0x21,0xa2,0,1,0,0x80,1,0x7f,0xff},
            {0x22,0x21,0xa9,0,4,0,1,0x20,0x30,0,0,0},
            {0x22,0x21,0xad,0,1,0,0,0,0}
        };
        expect(link.commands == commands, "Command packet parity at height 0x0120");
        expect(link.chunks.size() == 29 && link.chunks.back().size() == 384, "Chunk boundary parity");
        std::vector<std::uint8_t> transmitted;
        for (const auto& chunk : link.chunks) transmitted.insert(transmitted.end(), chunk.begin(), chunk.end());
        expect(transmitted == expected, "Legacy wire raster parity");
        std::vector<int> delays{300,300,300,300,300,1200};
        delays.insert(delays.end(), link.chunks.size(), 60);
        delays.insert(delays.end(), {300,3000});
        expect(link.delays == delays, "Legacy command and chunk timings");
        std::string sequence = "CWCWCWCWCWW";
        for (std::size_t i = 0; i < link.chunks.size(); ++i) sequence += "DW";
        sequence += "CWW";
        expect(link.events == sequence, "Interleaved command, image and delay order");

        Record lowMtu;
        lowMtu.limit = 482;
        try { v5x::printDot(lowMtu, raster); }
        catch (const std::runtime_error&) {
            expect(lowMtu.commands.empty() && lowMtu.chunks.empty(), "MTU preflight");
            continue;
        }
        throw std::runtime_error("Expected low MTU rejection");
    }
}
