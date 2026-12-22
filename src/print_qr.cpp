#include "print_qr.hpp"
#include "third_party/legacy_qr/qrcode.h"
#include <algorithm>
#include <string>

namespace retro {
bool overlayPrintQr(Raster& raster, std::string_view url, PrintQrLayout layout)
{
    // QR Model 2 v3-L supports at most 53 bytes in byte mode.
    constexpr std::size_t maxUrlBytes = 53;
    constexpr std::string_view prefix = "https://";
    if (url.size() <= prefix.size() || url.size() > maxUrlBytes
        || url.substr(0, prefix.size()) != prefix
        || std::any_of(url.begin(), url.end(), [](unsigned char c) { return c <= 0x20 || c >= 0x7f; }))
        return false;
    const auto authority = url.substr(prefix.size(), url.find_first_of("/?#", prefix.size()) - prefix.size());
    if (authority.empty() || authority.find_first_of("@\\") != std::string_view::npos)
        return false;
    constexpr int version = 3, scale = 2, margin = 4;
    const int quiet = layout == PrintQrLayout::Legacy62Dots ? 1 : 4;
    const int total = (29 + 2 * quiet) * scale;
    if (raster.height < total + margin || raster.height > 4096
        || raster.bits.size() != std::size_t(raster.height) * Raster::stride)
        return false;
    std::vector<std::uint8_t> modules(qrcode_getBufferSize(version));
    const std::string terminated(url);
    QRCode qr{};
    if (qrcode_initText(&qr, modules.data(), version, ECC_LOW, terminated.c_str()) != 0 || qr.size != 29)
        return false;
    const int left = Raster::width - total - margin, top = raster.height - total - margin;
    for (int y = 0; y < total; ++y) {
        for (int x = 0; x < total; ++x) {
            const int mx = x / scale - quiet, my = y / scale - quiet;
            const bool black = mx >= 0 && my >= 0 && mx < qr.size && my < qr.size
                && qrcode_getModule(&qr, mx, my);
            const int px = left + x;
            const auto mask = std::uint8_t(0x80u >> (px & 7)); // Raster/PBM is MSB-first.
            auto& dst = raster.bits[std::size_t(top + y) * Raster::stride + px/8];
            dst = black ? std::uint8_t(dst | mask) : std::uint8_t(dst & ~mask);
        }
    }
    return true;
}
}
