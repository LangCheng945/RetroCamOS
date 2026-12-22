#pragma once
#include "imaging.hpp"
#include <string_view>

namespace retro {
enum class PrintQrLayout { Legacy62Dots, FourModuleQuietZone };
// The caller owns URL authorization and photo identity. No network or filesystem access.
// False means invalid URL or raster too small; raster remains unchanged.
bool overlayPrintQr(Raster& raster, std::string_view issuedUrl, PrintQrLayout layout);
}
