#include "platform.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <stdexcept>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace retro {
namespace {
class Fd {
public:
    explicit Fd(const std::string& path, int flags)
        : value(path.empty() ? -1 : open(path.c_str(), flags | O_CLOEXEC))
    {
        if (!path.empty() && value < 0) throw std::runtime_error(path + ": " + std::strerror(errno));
    }
    ~Fd() { if (value >= 0) close(value); }
    Fd(const Fd&) = delete;
    int value;
};

class Framebuffer final : public Platform {
public:
    Framebuffer(const std::string& path, TouchConfig cfg)
        : fb(path, O_RDWR), touch(cfg.device, O_RDONLY | O_NONBLOCK), config(std::move(cfg))
    {
        if (ioctl(fb.value, FBIOGET_FSCREENINFO, &fixed) || ioctl(fb.value, FBIOGET_VSCREENINFO, &var))
            throw std::runtime_error("Cannot query framebuffer");
        const bool rgb565 = var.bits_per_pixel == 16 && var.red.offset == 11 && var.red.length == 5 &&
            var.green.offset == 5 && var.green.length == 6 && var.blue.offset == 0 && var.blue.length == 5;
        const bool rgb32 = var.bits_per_pixel == 32 && var.red.offset == 16 && var.red.length == 8 &&
            var.green.offset == 8 && var.green.length == 8 && var.blue.offset == 0 && var.blue.length == 8;
        bytes = var.bits_per_pixel / 8;
        if ((!rgb565 && !rgb32) || fixed.type != FB_TYPE_PACKED_PIXELS || var.xres < width ||
            var.yres < height || (std::size_t(var.xoffset) + width) * bytes > fixed.line_length ||
            (std::size_t(var.yoffset) + height) * fixed.line_length > fixed.smem_len)
            throw std::runtime_error("Expected framebuffer >= 480x320, RGB565 or XRGB8888");
        if (touch.value >= 0) {
            input_absinfo x{}, y{};
            if (ioctl(touch.value, EVIOCGABS(ABS_X), &x) || ioctl(touch.value, EVIOCGABS(ABS_Y), &y))
                throw std::runtime_error("Expected single-touch ABS_X/ABS_Y device");
            if (config.xmin == config.xmax) { config.xmin = x.minimum; config.xmax = x.maximum; }
            if (config.ymin == config.ymax) { config.ymin = y.minimum; config.ymax = y.maximum; }
            if (config.xmax <= config.xmin || config.ymax <= config.ymin)
                throw std::runtime_error("Invalid touch calibration ranges");
        }
        void* mapping = mmap(nullptr, fixed.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb.value, 0);
        if (mapping == MAP_FAILED) throw std::runtime_error("Cannot map framebuffer");
        memory = static_cast<std::uint8_t*>(mapping);
    }

    bool touchAvailable() const override { return touch.value >= 0; }

    ~Framebuffer() override { munmap(memory, fixed.smem_len); }

    bool poll() override
    {
        if (touch.value < 0) return true;
        input_event event{};
        for (;;) {
            const ssize_t count = read(touch.value, &event, sizeof(event));
            if (count != sizeof(event)) {
                if (count < 0 && errno == EINTR) continue;
                if (count >= 0 || errno != EAGAIN) state.down = false;
                break;
            }
            if (event.type == EV_SYN && event.code == SYN_DROPPED) {
                recovering = true;
                state.down = false;
            }
            if (event.type == EV_SYN && event.code == SYN_REPORT && recovering) {
                recovering = false;
                pending = false;
                continue;
            }
            if (recovering) continue;
            if (event.type == EV_ABS && event.code == ABS_X) rawX = event.value;
            if (event.type == EV_ABS && event.code == ABS_Y) rawY = event.value;
            if (event.type == EV_KEY && event.code == BTN_TOUCH) pending = event.value != 0;
            if (event.type == EV_SYN && event.code == SYN_REPORT) {
                auto unit = [](int raw, int min, int max) {
                    return std::clamp((double(raw) - min) / (double(max) - min), 0.0, 1.0);
                };
                double x = unit(rawX, config.xmin, config.xmax);
                double y = unit(rawY, config.ymin, config.ymax);
                if (config.swap) std::swap(x, y);
                state = {int((config.invertX ? 1 - x : x) * (width - 1)),
                         int((config.invertY ? 1 - y : y) * (height - 1)), pending};
                break;
            }
        }
        return true;
    }

    Pointer pointer() const override { return state; }

    void flush(int x, int y, int w, int h, const std::uint8_t* pixels) override
    {
        for (int row = 0; row < h; ++row) {
            auto* out = memory + (std::size_t(var.yoffset) + y + row) * fixed.line_length +
                        (std::size_t(var.xoffset) + x) * bytes;
            if (bytes == 2) {
                std::memcpy(out, pixels + row * w * 2, w * 2);
            } else {
                for (int col = 0; col < w; ++col) {
                    std::uint16_t p;
                    std::memcpy(&p, pixels + (row * w + col) * 2, 2);
                    const std::uint32_t value = 0xff000000 | (((p >> 11) & 31) * 255 / 31 << 16) |
                      (((p >> 5) & 63) * 255 / 63 << 8) | ((p & 31) * 255 / 31);
                    std::memcpy(out + col * 4, &value, 4);
                }
            }
        }
    }

private:
    Fd fb, touch;
    TouchConfig config;
    fb_fix_screeninfo fixed{};
    fb_var_screeninfo var{};
    std::uint8_t* memory = nullptr;
    int bytes = 0, rawX = 0, rawY = 0;
    bool pending = false, recovering = false;
    Pointer state;
};
}

std::unique_ptr<Platform> framebuffer(const std::string& device, const TouchConfig& touch)
{
    if (device.empty()) throw std::invalid_argument("Framebuffer device path is required");
    return std::make_unique<Framebuffer>(device, touch);
}
}
