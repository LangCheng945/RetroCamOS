#pragma once
#include "devices.hpp"

namespace retro {
bool jpegAvailable();
void saveJpeg(const fs::path&, const Frame&);
Frame readPhoto(const fs::path&);
}
