#include "print_qr.hpp"
#include <stdexcept>
#include <string>
using namespace retro;
static void require(bool ok) { if (!ok) throw std::runtime_error("QR raster invariant failed"); }
static bool pixel(const Raster& r, int x, int y) {
    return r.bits[std::size_t(y) * Raster::stride + x / 8] & (0x80u >> (x & 7));
}
int main() {
    using L = PrintQrLayout;
    for (const auto layout : {L::Legacy62Dots, L::FourModuleQuietZone}) {
        Raster r{128, std::vector<std::uint8_t>(128 * Raster::stride, 255)};
        const auto old = r.bits;
        require(!overlayPrintQr(r, "https://example.invalid/" + std::string(60, 'a'), layout));
        require(!overlayPrintQr(r, "https:///bad", layout) && r.bits == old);
        require(!overlayPrintQr(r, "http://example.invalid/q", layout) && r.bits == old);
        require(overlayPrintQr(r, "https://example.invalid/ref", layout));
        const int quiet = layout == L::Legacy62Dots ? 1 : 4;
        const int total = (29 + 2 * quiet) * 2, left = 384 - total - 4, top = 128 - total - 4;
        for (int y = 0; y < 128; ++y) for (int x = 0; x < 384; ++x) {
            if (y < top || x < left || y >= top + total || x >= left + total)
                require(pixel(r, x, y));
            else if (y < top + 2*quiet || x < left + 2*quiet ||
                     y >= top + total - 2*quiet || x >= left + total - 2*quiet)
                require(!pixel(r, x, y));
        }
        const int sx = left + quiet*2, sy = top + quiet*2;
        require(pixel(r,sx,sy) && pixel(r,sx+1,sy+1));
        require(!pixel(r,sx+2,sy+2) && pixel(r,sx+4,sy+4)); // finder pattern
        Raster shortRaster{8, std::vector<std::uint8_t>(8 * Raster::stride)};
        require(!overlayPrintQr(shortRaster, "https://example.invalid/ref", layout));
    }
}
