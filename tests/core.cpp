#include "devices.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace retro;

void check(bool condition, const char* description)
{
    if (!condition) throw std::runtime_error(description);
}

int main()
{
    const Frame patch{3, 1, {40,40,40, 80,80,80, 160,160,160}};
    check(apply(patch, Filter::Original).rgb == patch.rgb, "Original changes pixels");
    check(apply(patch, Filter::Gamma, 1).rgb == patch.rgb, "Identity gamma");
    check(apply(patch, Filter::Gamma, 2).rgb[0] == 101, "Gamma curve");
    check(apply(patch, Filter::Equalize).rgb == std::vector<std::uint8_t>{0,0,0,128,128,128,255,255,255},
          "Histogram CDF");
    Frame sharpen{3, 3, std::vector<std::uint8_t>(27, 100)};
    std::fill_n(sharpen.rgb.begin() + 12, 3, 120);
    check(apply(sharpen, Filter::Sharpen).rgb[12] == 200, "Sharpen kernel");

    Frame black{384, 1, std::vector<std::uint8_t>(384 * 3, 0)};
    auto white = black;
    std::fill(white.rgb.begin(), white.rgb.end(), 255);
    for (const auto filter : {Filter::FloydSteinberg, Filter::Sierra}) {
        const auto dark = rasterize(black, filter);
        const auto light = rasterize(white, filter);
        check(dark.height == 1 && dark.bits == std::vector<std::uint8_t>(48, 255), "Black bit packing");
        check(light.bits == std::vector<std::uint8_t>(48, 0), "White bit packing");
        check(preview(dark).rgb == black.rgb, "Raster preview inverse");
        white.rgb[0] = white.rgb[1] = white.rgb[2] = 0;
        white.rgb[21] = white.rgb[22] = white.rgb[23] = 0;
        check(rasterize(white, filter).bits[0] == 0x81, "MSB first at row edge");
        std::fill(white.rgb.begin(), white.rgb.end(), 255);
    }
    Frame flat{8, 5, std::vector<std::uint8_t>(120, 104)};
    check(apply(flat, Filter::Sierra).rgb != apply(flat, Filter::FloydSteinberg).rgb,
          "Dither kernels should differ on mid-tones");
    check(resize(patch, 6, 2).rgb.front() == 40, "Resize edge clamp");
    check(simulatedFrame(0).rgb != simulatedFrame(47).rgb, "Camera simulation changes over time");
    check(battery("/dev/null", true) == "SIM  82%", "Battery simulation");
    check(battery("/dev/null", false) == "BAT  --", "Missing battery");

    const auto dir = newJob(fs::temp_directory_path(), ".retrocam-test");
    fs::create_directory(dir);
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); }
    } cleanup{dir};

    const auto photo = newJob(dir / "photos", ".ppm");
    savePhoto(photo, patch);
    check(loadPhoto(photo).rgb == patch.rgb, "Photo roundtrip");
    check(!fs::exists(photo.string() + ".part"), "Atomic photo publication");

    const auto job = newJob(dir / "spool", ".pbm");
    const auto raster = rasterize(black, Filter::Sierra);
    spool(job, raster);
    std::ifstream file(job, std::ios::binary);
    std::string header;
    std::getline(file, header);
    check(header == "P4", "PBM binary format");
    std::getline(file, header);
    check(header == "384 1" && file.get() == 255, "PBM geometry and first byte");
    std::cout << "Imaging and storage checks passed\n";
}
