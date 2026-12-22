#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace retro {
inline constexpr int width = 480, height = 320;
struct Pointer { int x = 0, y = 0; bool down = false; };
struct TouchConfig {
    std::string device;
    int xmin = 0, xmax = 0, ymin = 0, ymax = 0;
    bool swap = false, invertX = false, invertY = false;
};
class Platform {
public:
    virtual ~Platform() = default;
    virtual bool poll() = 0;
    virtual Pointer pointer() const = 0;
    virtual void flush(int x, int y, int w, int h, const std::uint8_t* rgb565) = 0;
    virtual void present() {}
    virtual bool touchAvailable() const { return false; }
};
std::unique_ptr<Platform> framebuffer(const std::string&, const TouchConfig&);
std::unique_ptr<Platform> sdl();
void sdlTestTap(int x, int y);
}
