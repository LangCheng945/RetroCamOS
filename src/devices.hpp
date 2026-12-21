#pragma once
#include "imaging.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <utility>

namespace retro {
namespace fs = std::filesystem;

Frame simulatedFrame(unsigned tick);
std::string battery(const fs::path& capacity, bool simulated);
void savePhoto(const fs::path&, const Frame&);
void savePhotoBytes(const fs::path&, const std::vector<std::uint8_t>&);
Frame loadPhoto(const fs::path&);
fs::path newJob(const fs::path& directory, const char* extension);
void spool(const fs::path&, const Raster&);

class Camera {
public:
    virtual ~Camera() = default;
    virtual std::pair<Frame, std::string> latest() = 0;
};
std::unique_ptr<Camera> makeCamera(const std::string& device);

class Gatt {
public:
    virtual ~Gatt() = default;
    virtual void connect(const std::string& devicePath) = 0;
    virtual void write(const std::string& characteristicPath, const std::vector<std::uint8_t>& bytes,
                       bool withResponse) = 0;
};
class PrinterProtocol {
public:
    virtual ~PrinterProtocol() = default;
    virtual void print(Gatt&, const Raster&) = 0;
};
std::unique_ptr<Gatt> makeBluezGatt();
// Defined by the vendor-specific source selected with RETROCAM_PRINTER_PROFILE.
std::unique_ptr<PrinterProtocol> makePrinterProtocol();
}
