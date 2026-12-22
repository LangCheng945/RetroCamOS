#include "devices.hpp"
#include "photo.hpp"
#include "core/v5x.hpp"
#include "platform.hpp"
#include "update.hpp"
#include "vision.hpp"
#include "wifi_demo.hpp"
#include <lvgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include <future>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

namespace retro {
namespace {
using Clock = std::chrono::steady_clock;
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

struct Options {
    std::string fb, camera, capacity, mxw01, updateUrl, data = "data";
    std::string models = "/usr/share/retrocam/models";
    bool visionDemo = false, wifiDemo = false, wifiExercise = false;
    TouchConfig touch;
    int frames = 0;
    bool boot = false, exercise = false, blePrint = false;
    bool simulator = true, jpeg = false;
};

Options parse(int argc, char** argv)
{
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto value = [&]() -> std::string {
            if (++i >= argc) throw std::invalid_argument("Missing value for " + arg);
            return argv[i];
        };
        if (arg == "--fb") { options.fb = value(); options.simulator = false; }
        else if (arg == "--camera") options.camera = value();
        else if (arg == "--touch") options.touch.device = value();
        else if (arg == "--xmin") options.touch.xmin = std::stoi(value());
        else if (arg == "--xmax") options.touch.xmax = std::stoi(value());
        else if (arg == "--ymin") options.touch.ymin = std::stoi(value());
        else if (arg == "--ymax") options.touch.ymax = std::stoi(value());
        else if (arg == "--swap") options.touch.swap = true;
        else if (arg == "--invert-x") options.touch.invertX = true;
        else if (arg == "--invert-y") options.touch.invertY = true;
        else if (arg == "--battery") options.capacity = value();
        else if (arg == "--jpeg") options.jpeg = true;
        else if (arg == "--mxw01") options.mxw01 = value();
        else if (arg == "--models") options.models = value();
        else if (arg == "--vision-demo") options.visionDemo = true;
        else if (arg == "--wifi-demo") options.wifiDemo = true;
        else if (arg == "--exercise-wifi") options.wifiExercise = true;
        else if (arg == "--update-url") options.updateUrl = value();
        else if (arg == "--data") options.data = value();
        else if (arg == "--exercise") options.exercise = true;
        else if (arg == "--ble-print") options.blePrint = true;
        else if (arg == "--boot") options.boot = true;
        else if (arg == "--frames") options.frames = std::stoi(value());
        else throw std::invalid_argument("Unknown option " + arg);
    }
    if (options.visionDemo && (!options.simulator || !options.camera.empty()))
        throw std::invalid_argument("Vision demo requires the simulated SDL camera");
    if (options.wifiDemo && !options.simulator)
        throw std::invalid_argument("Wi-Fi demo requires SDL; no real network support");
    if (options.wifiExercise && (!options.wifiDemo || !options.camera.empty() || options.blePrint ||
        !options.mxw01.empty() || options.exercise || options.visionDemo))
        throw std::invalid_argument("Wi-Fi exercise requires --wifi-demo and simulated devices");
    if (options.jpeg && !jpegAvailable()) throw std::invalid_argument("JPEG codec unavailable");
    if (!options.mxw01.empty() && options.blePrint) throw std::invalid_argument("Select one printer profile");
#ifndef RETROCAM_BLUEZ
    if (!options.mxw01.empty()) throw std::invalid_argument("BlueZ unavailable");
#endif
    if (options.frames < 0) throw std::invalid_argument("Invalid frame count");
    if (options.exercise && (!options.simulator || !options.camera.empty() || options.blePrint || !options.mxw01.empty()))
        throw std::invalid_argument("Exercise requires simulated devices");
#ifndef RETROCAM_PRINTER_PROFILE
    if (options.blePrint) throw std::invalid_argument("No vendor printer profile is installed");
#endif
    return options;
}

enum class Page { Camera, Album, Print, Filters, Settings, Update, Wifi, WifiScan };
enum class PrintStyle { Floyd, Sierra, Mxw01, EarlyFloyd };
enum class Action { Camera, Album, Print, Filters, Settings, Capture, Previous, Next,
                    UsePhoto, Send, Dither, Filter, Power, Cancel, Update, CheckUpdate, Palm, Face, WifiOpen, WifiScan, WifiSelect, WifiSSID, WifiPassword,
                    WifiReveal, WifiMode, WifiSpace, WifiErase, WifiKey, WifiConnect, WifiCancel };
constexpr std::array<const char*, 6> filters{"Original", "Gamma", "Equalize", "Sharpen", "Floyd-Steinberg", "Sierra"};

class App {
public:
    App(Options settings, Platform& output)
        : options(std::move(settings)), platform(output), camera(makeCamera(options.camera))
    {
        if (options.visionDemo || !options.camera.empty())
            vision = makeVision(options.models, options.visionDemo);
        display = lv_display_create(width, height);
        lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
        lv_display_set_buffers(display, displayBuffer.data(), nullptr, displayBuffer.size() * sizeof(displayBuffer[0]),
                               LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_user_data(display, &platform);
        lv_display_set_flush_cb(display, [](lv_display_t* d, const lv_area_t* a, std::uint8_t* data) {
            auto* out = static_cast<Platform*>(lv_display_get_user_data(d));
            out->flush(a->x1, a->y1, a->x2 - a->x1 + 1, a->y2 - a->y1 + 1, data);
            lv_display_flush_ready(d);
        });
        input = lv_indev_create();
        lv_indev_set_display(input, display);
        lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
        lv_indev_set_mode(input, LV_INDEV_MODE_EVENT);
        lv_indev_set_user_data(input, &platform);
        lv_indev_set_read_cb(input, [](lv_indev_t* i, lv_indev_data_t* data) {
            const Pointer point = static_cast<Platform*>(lv_indev_get_user_data(i))->pointer();
            data->point.x = point.x;
            data->point.y = point.y;
            data->state = point.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        });
    }

    ~App()
    {
        lv_indev_delete(input);
        lv_display_delete(display);
    }

    void run()
    {
        if (options.boot && !showBootPost()) return;
        draw(Page::Camera);
        if (options.wifiExercise) { exerciseWifi(); return; }
        if (options.exercise) {
            exercise();
            return;
        }
        const auto start = Clock::now();
        auto next = start;
        int remaining = options.frames;
        while (!stopping && platform.poll()) {
            lv_indev_read(input);
            const auto now = Clock::now();
            if (now >= next) {
                if (page == Page::Camera) updateCamera();
                lv_label_set_text(batteryLabel, battery(options.capacity, options.simulator).c_str());
                next = now + std::chrono::milliseconds(85);
                if (options.frames > 0 && --remaining == 0) {
                    lv_timer_handler();
                    platform.present();
                    break;
                }
            }
            if (printJob.valid() && printJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                try {
                    printJob.get();
                    notice = "BLE print job sent";
                } catch (const std::exception& error) {
                    notice = error.what();
                }
                lv_label_set_text(status, notice.c_str());
            }
            pollUpdate();
            if (wifi.tick(now) && page == Page::Wifi) draw(Page::Wifi);
            pollVision(now);
            lv_timer_handler();
            platform.present();
            handlePendingAction();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

private:
    struct Binding { App* app; Action action; Filter filter; int data; };
    static constexpr std::uint32_t background = 0x101a1c, panel = 0x223034;
    static constexpr std::uint32_t text = 0xf1ead9, accent = 0xf2b36b, dim = 0xaebfbb;

    lv_obj_t* label(lv_obj_t* parent, int x, int y, const char* value,
                    std::uint32_t color = text, int maxWidth = 460)
    {
        auto* obj = lv_label_create(parent);
        lv_obj_set_pos(obj, x, y);
        lv_obj_set_width(obj, maxWidth);
        lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
        lv_label_set_text(obj, value);
        return obj;
    }


    bool showBootPost()
    {
        constexpr std::uint32_t green = 0xa3edb9, amber = 0xf0c586, edge = 0x42574e;
        root = lv_screen_active();
        lv_obj_clean(root);
        lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(root, lv_color_hex(0x101d1a), 0);
        lv_obj_set_style_text_font(root, &lv_font_montserrat_14, 0);
        auto block = [&](int x, int y, int w, int h, std::uint32_t color) {
            auto* obj = lv_obj_create(root);
            lv_obj_remove_style_all(obj);
            lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_pos(obj, x, y);
            lv_obj_set_size(obj, w, h);
            lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
            lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
            return obj;
        };
        auto* mark = block(29, 30, 39, 29, 0x101d1a);
        lv_obj_set_style_radius(mark, 5, 0);
        lv_obj_set_style_border_width(mark, 2, 0);
        lv_obj_set_style_border_color(mark, lv_color_hex(text), 0);
        block(35, 26, 12, 5, text);
        auto* lens = block(42, 37, 14, 14, 0x101d1a);
        lv_obj_set_style_radius(lens, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(lens, 2, 0);
        lv_obj_set_style_border_color(lens, lv_color_hex(green), 0);
        block(59, 35, 3, 3, amber);
        auto* title = label(root, 81, 25, "RetroCam OS", text, 350);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
        label(root, 84, 56, "POWER-ON SELF-TEST", dim, 360);
        block(29, 79, 422, 1, edge);

        struct Result { const char* message; std::uint32_t color; };
        const char* const names[] = {"Display", "Touch controller", "Camera", "Bluetooth", "Printer", "Storage"};
        const auto start = Clock::now();
        std::array<Result, 6> values{{
            {options.simulator ? "SIMULATED" : "READY", options.simulator ? dim : green},
            {options.simulator ? "SIMULATED" : platform.touchAvailable() ? "DETECTED" :
                "NOT DETECTED", options.simulator ? dim : platform.touchAvailable() ? green : amber},
            {options.camera.empty() ? "SIMULATED" : "CHECKING", dim},
            {"NOT CHECKED", dim},
            {(!options.blePrint && options.mxw01.empty()) ? "QUEUE ONLY" : "NOT CHECKED", dim},
            {"CHECKING", dim}
        }};
        std::array<lv_obj_t*, 6> dots{}, results{};
        auto paint = [&](std::size_t i) {
            lv_label_set_text(results[i], values[i].message);
            lv_obj_set_style_text_color(results[i], lv_color_hex(values[i].color), 0);
            lv_obj_set_style_bg_color(dots[i], lv_color_hex(values[i].color), 0);
        };
        for (std::size_t i = 0; i < values.size(); ++i) {
            const int y = 90 + 26 * static_cast<int>(i);
            dots[i] = block(31, y + 4, 9, 9, dim);
            lv_obj_set_style_radius(dots[i], 2, 0);
            label(root, 54, y, names[i], text, 200);
            results[i] = label(root, 250, y, "", dim, 192);
            lv_obj_set_style_text_align(results[i], LV_TEXT_ALIGN_RIGHT, 0);
            block(29, y + 21, 422, 1, 0x263a33);
            paint(i);
        }
        block(29, 251, 422, 4, edge);
        auto* progress = block(29, 251, 1, 4, green);
        auto* footer = label(root, 29, 271, "Checking devices", dim, 422);

        const auto show = [&] { lv_timer_handler(); platform.present(); };
        if (stopping || !platform.poll()) return false;
        lv_refr_now(display);
        platform.present();
        auto photos = std::filesystem::path(options.data) / "photos";
        std::error_code err;
        std::filesystem::create_directories(photos, err);
        bool storageReady = false;
        if (!err) {
            auto probe = (photos / ".retrocam-post-XXXXXX").string();
            const int fd = ::mkstemp(probe.data());
            if (fd >= 0) {
                const bool removed = ::unlink(probe.c_str()) == 0;
                const bool written = removed && ::write(fd, "1", 1) == 1;
                const bool closed = ::close(fd) == 0;
                storageReady = written && closed;
            }
        }
        values[5] = storageReady ? Result{"WRITABLE", green} : Result{"NOT WRITABLE", amber};
        paint(5);
        if (!options.simulator) {
            std::filesystem::directory_iterator it("/sys/class/bluetooth", err), end;
            bool detected = false;
            for (; !err && it != end; it.increment(err)) {
                const auto name = it->path().filename().string();
                if (name.size() > 3 && name.compare(0, 3, "hci") == 0 &&
                    name.find_first_not_of("0123456789", 3) == std::string::npos) {
                    detected = true;
                    break;
                }
            }
            values[3] = detected ? Result{"ADAPTER FOUND", green} :
                err && err != std::errc::no_such_file_or_directory ? Result{"NOT CHECKED", dim} :
                Result{"NOT DETECTED", amber};
            paint(3);
        }

        bool cameraReady = options.camera.empty();
        const auto deadline = start + std::chrono::milliseconds(1800);
        const auto minimum = start + std::chrono::milliseconds(900);
        while (!stopping && platform.poll()) {
            const auto now = Clock::now();
            if (!cameraReady && camera->latest().first) {
                cameraReady = true;
                values[2] = {"FIRST FRAME OK", green};
                paint(2);
            }
            if ((cameraReady && now >= minimum) || now >= deadline) {
                if (!cameraReady) {
                    values[2] = {"NO FRAME YET", amber};
                    paint(2);
                }
                lv_label_set_text(footer, "Launching camera...");
                lv_obj_set_width(progress, 422);
                lv_refr_now(display);
                platform.present();
                for (std::size_t i = 0; i < values.size(); ++i)
                    std::clog << "POST " << names[i] << ": " << values[i].message << '\n';
                return true;
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count();
            lv_obj_set_width(progress, std::clamp(static_cast<int>(elapsed * 422 / 1800), 1, 421));
            show();
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
        return false;
    }

    void button(int x, int y, int w, int h, const char* name, Action action, bool selected = false, Filter choice = Filter::Original, int data = 0)
    {
        auto* obj = lv_button_create(root);
        lv_obj_set_pos(obj, x, y);
        lv_obj_set_size(obj, w, h);
        lv_obj_set_style_radius(obj, 6, 0);
        lv_obj_set_style_bg_color(obj, lv_color_hex(selected ? accent : panel), 0);
        lv_obj_set_style_shadow_width(obj, 0, 0);
        if (page == Page::Wifi || page == Page::WifiScan) lv_obj_set_style_pad_all(obj, 2, 0);
        auto* caption = lv_label_create(obj);
        lv_label_set_text(caption, name);
        if (page == Page::Wifi || page == Page::WifiScan) {
            lv_obj_set_width(caption, w - 8);
            lv_label_set_long_mode(caption, LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
        }
        lv_obj_set_style_text_color(caption, lv_color_hex(selected ? background : text), 0);
        lv_obj_center(caption);
        auto* binding = &bindings[buttonCount++];
        *binding = {this, action, choice, data};
        lv_obj_add_event_cb(obj, [](lv_event_t* event) {
            const auto value = *static_cast<Binding*>(lv_event_get_user_data(event));
            // Rebuild after LVGL finishes dispatching the click.
            value.app->nextFilter = value.filter;
            value.app->nextData = value.data;
            value.app->pending = value.action;
        }, LV_EVENT_CLICKED, binding);
    }

    void image(const Frame& frame, int maxW, int maxH, int centerX, int centerY)
    {
        if (!frame) { lv_obj_add_flag(imageWidget, LV_OBJ_FLAG_HIDDEN); return; }
        const double scale = std::min(double(maxW) / frame.width, double(maxH) / frame.height);
        const Frame fit = resize(frame, std::max(1, int(frame.width * scale)), std::max(1, int(frame.height * scale)));
        if (descriptor.data) lv_image_cache_drop(&descriptor);
        pixels.resize(std::size_t(fit.width) * fit.height);
        for (std::size_t i = 0; i < pixels.size(); ++i)
            pixels[i] = ((fit.rgb[i*3] & 0xf8) << 8) | ((fit.rgb[i*3+1] & 0xfc) << 3) | (fit.rgb[i*3+2] >> 3);
        descriptor = {};
        descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
        descriptor.header.cf = LV_COLOR_FORMAT_RGB565;
        descriptor.header.w = fit.width;
        descriptor.header.h = fit.height;
        descriptor.header.stride = fit.width * 2;
        descriptor.data_size = pixels.size() * 2;
        descriptor.data = reinterpret_cast<const std::uint8_t*>(pixels.data());
        lv_image_set_src(imageWidget, &descriptor);
        lv_obj_remove_flag(imageWidget, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(imageWidget, centerX - fit.width / 2, centerY - fit.height / 2);
        lv_obj_invalidate(imageWidget);
    }

    void draw(Page target)
    {
        if (target != page) {
            ++visionGeneration;
            shutter.reset();
            trackedFace.reset();
        }
        if ((page == Page::Wifi || page == Page::WifiScan) &&
            target != Page::Wifi && target != Page::WifiScan) wifi.leave();
        page = target;
        root = lv_screen_active();
        lv_obj_clean(root);
        buttonCount = 0;
        lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(root, lv_color_hex(background), 0);
        lv_obj_set_style_text_font(root, &lv_font_montserrat_14, 0);
        const std::array<const char*, 5> names{"Camera", "Album", "Print", "Filters", "Settings"};
        auto* title = label(root, 14, 10, "RetroCam  /  2.0", accent, 190);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
        batteryLabel = label(root, 386, 12, battery(options.capacity, options.simulator).c_str(), dim, 86);
        for (int i = 0; i < 5; ++i)
            button(8 + i * 94, 274, 88, 38, names[i], static_cast<Action>(i), int(page) == i);

        imageWidget = lv_image_create(root);
        lv_obj_add_flag(imageWidget, LV_OBJ_FLAG_HIDDEN);
        faceWidget = nullptr;
        if (page == Page::Camera) {
            faceWidget = lv_obj_create(root);
            lv_obj_remove_flag(faceWidget, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_opa(faceWidget, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(faceWidget, lv_color_hex(accent), 0);
            lv_obj_set_style_border_width(faceWidget, 2, 0);
            lv_obj_set_style_radius(faceWidget, 4, 0);
            lv_obj_add_flag(faceWidget, LV_OBJ_FLAG_HIDDEN);
            label(root, 337, 64, "VIEWFINDER", dim, 130);
            label(root, 337, 92, options.camera.empty() ? "Simulated" : "USB UVC", text, 130);
            label(root, 337, 119, filters[int(filter)], dim, 130);
            button(336, 157, 132, 47, "Capture", Action::Capture, true);
            button(336, 208, 64, 35, "Palm", Action::Palm, palmEnabled);
            button(404, 208, 64, 35, "Face", Action::Face, faceEnabled);
        } else if (page == Page::Album) {
            image(selected, 310, 196, 171, 141);
            label(root, 337, 62, photos.empty() ? "No photos" :
                  (std::to_string(photoIndex + 1) + " / " + std::to_string(photos.size())).c_str(), dim, 130);
            button(336, 90, 63, 42, "Prev", Action::Previous);
            button(405, 90, 63, 42, "Next", Action::Next);
            button(336, 155, 132, 48, "Print photo", Action::UsePhoto, true);
        } else if (page == Page::Print) {
            if (raster.height) image(preview(raster), 258, 196, 156, 141);
            label(root, 295, 57, "384 px / 1-bit", dim, 171);
            button(293, 89, 175, 44, printLabel(), Action::Dither);
            button(293, 148, 175, 50, (options.blePrint || !options.mxw01.empty()) ? "Send to printer" : "Save print job", Action::Send, true);
            label(root, 295, 211, !options.mxw01.empty() ? "MXW01 via BlueZ" : options.blePrint ? "BLE printer" : "Simulated printer", dim, 171);
        } else if (page == Page::Filters) {
            label(root, 18, 52, "Capture filter", dim);
            for (int i = 0; i < int(filters.size()); ++i)
                button(18 + (i % 2) * 226, 84 + (i / 2) * 51, 218, 43, filters[i], Action::Filter,
                       i == int(filter), static_cast<Filter>(i));
        } else if (page == Page::Wifi || page == Page::WifiScan) {
            drawWifi();
        } else if (page == Page::Update) {
            label(root, 18, 54, "System update", accent);
            label(root, 18, 85, "Installed   " RETROCAM_VERSION);
            label(root, 18, 112, ("Available   " + (update.version.empty() ? std::string("--") : update.version)).c_str());
            label(root, 18, 139, update.message.c_str(), dim);
            label(root, 18, 230, "A/B installation and rollback pending", dim);
            button(18, 173, 175, 43, updateJob.valid() ? "Checking..." : "Check for update", Action::CheckUpdate, true);
        } else {
            label(root, 18, 59, "Display", accent, 140);
            label(root, 160, 59, options.simulator ? "SDL2  /  480 x 320" : "Linux framebuffer  /  480 x 320", text, 300);
            label(root, 18, 94, "Storage", accent, 140);
            label(root, 160, 94, options.data.c_str(), text, 300);
            label(root, 18, 129, "Printer", accent, 140);
            label(root, 160, 129, (options.blePrint || !options.mxw01.empty()) ? "BlueZ GATT" : "PBM spool", text, 300);
            if (confirmPower) {
                button(18, 175, 165, 45, "Confirm power off", Action::Power, true);
                button(195, 175, 120, 45, "Cancel", Action::Cancel);
            } else {
                button(18, 175, 165, 45, options.simulator ? "Exit simulator" : "Power off", Action::Power);
                button(195, 175, 165, 45, "System update", Action::Update);
                if (options.wifiDemo) button(369, 175, 103, 45, "Wi-Fi demo", Action::WifiOpen);
            }
        }
        status = label(root, 14, 246, notice.c_str(), dim);
        if (page == Page::Wifi || page == Page::WifiScan) lv_obj_add_flag(status, LV_OBJ_FLAG_HIDDEN);
    }

    void drawWifi()
    {
        label(root, 14, 38, "Wi-Fi demo only  /  no network access", accent);
        if (page == Page::WifiScan) {
            label(root, 14, 66, "Simulated scan results", dim);
            for (int i = 0; i < static_cast<int>(WifiDemo::networks.size()); ++i)
                button(14, 92 + i * 46, 452, 40, WifiDemo::networks[i], Action::WifiSelect, false,
                       Filter::Original, i);
            button(14, 190, 185, 40, "Enter SSID manually", Action::WifiSelect, false,
                   Filter::Original, -1);
            button(209, 190, 110, 40, "Back", Action::WifiOpen);
            return;
        }

        using State = WifiDemo::State;
        const bool connecting = wifi.state == State::Connecting;
        const char* state = "Demo credentials are never saved";
        switch (wifi.state) {
        case State::Idle: break;
        case State::Connecting: state = "Demo: simulating connection..."; break;
        case State::DemoSuccess: state = "Demo: success simulated; still offline"; break;
        case State::DemoFailure: state = "Demo: simulated failure; retry or scan"; break;
        case State::Cancelled: state = "Demo: cancelled; password cleared"; break;
        case State::Invalid: state = "Enter an SSID and 8+ password characters, or leave empty"; break;
        }
        auto* message = label(root, 14, 66, state, dim);
        lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
        if (connecting) {
            button(14, 117, 120, 42, "Cancel", Action::WifiCancel);
            return;
        }

        const auto ssidCaption = "SSID: " + (wifi.ssid.empty() ? std::string("(empty)") : wifi.ssid);
        const auto passCaption = "Pass: " + wifi.passwordText();
        // The last 19 ASCII characters remain visible as the user types.
        const auto clip = [](const std::string& s) {
            return s.size() > 24 ? s.substr(0, 5) + "..." + s.substr(s.size()-16) : s;
        };
        button(8, 103, 209, 30, clip(ssidCaption).c_str(), Action::WifiSSID, !wifi.passwordField);
        button(222, 103, 192, 30, clip(passCaption).c_str(), Action::WifiPassword, wifi.passwordField);
        button(419, 103, 53, 30, wifi.reveal ? "Hide" : "Show", Action::WifiReveal);

        using Mode = WifiDemo::Mode;
        const auto available = WifiDemo::keys(wifi.mode);
        for (std::size_t i = 0; i < available.size(); ++i) {
            const char caption[] = {available[i], '\0'};
            button(8 + static_cast<int>(i % 10) * 47, 138 + static_cast<int>(i / 10) * 31, 42, 28,
                   caption, Action::WifiKey, false, Filter::Original, available[i]);
        }
        button(8, 233, 58, 34, wifi.mode == Mode::Lower ? "Shift" :
               wifi.mode == Mode::Upper ? "123" : wifi.mode == Mode::Numbers ? "#+=" : "abc",
               Action::WifiMode);
        button(71, 233, 70, 34, "Space", Action::WifiSpace);
        button(146, 233, 62, 34, "Delete", Action::WifiErase);
        button(213, 233, 75, 34, "Scan", Action::WifiScan);
        button(293, 233, 92, 34, wifi.state == State::DemoFailure ? "Retry" : "Connect",
               Action::WifiConnect, true);
        button(390, 233, 82, 34, "Cancel", Action::WifiCancel);
    }

    void updateCamera()
    {
        auto [frame, message] = camera->latest();
        lastFrame = std::move(frame);
        image(lastFrame ? apply(lastFrame, filter) : Frame{}, 310, 196, 171, 141);
        updateFaceBox();
        lv_label_set_text(status, message.empty() ? notice.c_str() : message.c_str());
    }

    void reloadAlbum()
    {
        photos.clear();
        const auto path = fs::path(options.data) / "photos";
        fs::create_directories(path);
        for (const auto& entry : fs::directory_iterator(path))
            if (entry.is_regular_file() && (entry.path().extension() == ".ppm" ||
                (jpegAvailable() && entry.path().extension() == ".jpg"))) photos.push_back(entry.path());
        std::sort(photos.rbegin(), photos.rend());
        photoIndex = 0;
        selected = photos.empty() ? Frame{} : readPhoto(photos[0]);
    }

    const char* printLabel() const
    {
        static constexpr std::array<const char*, 4> labels{
            "Floyd-Steinberg", "Sierra", "MXW01 Sierra", "Early Floyd"};
        return labels[static_cast<int>(options.mxw01.empty() ? printStyle : PrintStyle::Mxw01)];
    }

    void prepare()
    {
        raster = {};
        if (!printSource) return;
        if (!options.mxw01.empty() || printStyle == PrintStyle::Mxw01) raster = v5x::fromFrame(printSource);
        else if (printStyle == PrintStyle::EarlyFloyd) raster = earlyFloyd(printSource);
        else raster = rasterize(printSource, printStyle == PrintStyle::Sierra ? Filter::Sierra : Filter::FloydSteinberg);
    }

    void dispatch(Action action)
    {
        notice.clear();
        try {
            switch (action) {
            case Action::Camera: draw(Page::Camera); break;
            case Action::Album: reloadAlbum(); draw(Page::Album); break;
            case Action::Print:
                printSource = selected ? selected : lastCapture ? lastCapture : lastFrame;
                prepare();
                if (!printSource) notice = "Capture or select a photo first";
                draw(Page::Print); break;
            case Action::Filters: draw(Page::Filters); break;
            case Action::Palm:
            case Action::Face:
                if (!vision) throw std::runtime_error("Connect a camera or use --vision-demo");
                if (action == Action::Palm) {
                    palmEnabled = !palmEnabled;
                    notice = palmEnabled ? "Hold your palm still" : "Palm shutter off";
                } else {
                    faceEnabled = !faceEnabled;
                    notice = faceEnabled ? "Face tracking on" : "Face tracking off";
                }
                ++visionGeneration;
                shutter.reset();
                trackedFace.reset();
                draw(Page::Camera);
                break;
            case Action::WifiOpen: draw(Page::Wifi); break;
            case Action::WifiScan: wifi.leave(); draw(Page::WifiScan); break;
            case Action::WifiSelect:
                wifi.choose(nextData < 0 ? "" : WifiDemo::networks.at(static_cast<std::size_t>(nextData)));
                draw(Page::Wifi); break;
            case Action::WifiSSID: wifi.edit(false); draw(Page::Wifi); break;
            case Action::WifiPassword: wifi.edit(true); draw(Page::Wifi); break;
            case Action::WifiReveal: wifi.reveal = !wifi.reveal; draw(Page::Wifi); break;
            case Action::WifiMode:
                wifi.mode = static_cast<WifiDemo::Mode>((static_cast<int>(wifi.mode) + 1) % 4);
                draw(Page::Wifi); break;
            case Action::WifiSpace: wifi.key(' '); draw(Page::Wifi); break;
            case Action::WifiErase: wifi.erase(); draw(Page::Wifi); break;
            case Action::WifiKey: wifi.key(static_cast<char>(nextData)); draw(Page::Wifi); break;
            case Action::WifiConnect: wifi.connect(Clock::now()); draw(Page::Wifi); break;
            case Action::WifiCancel: wifi.cancel(); draw(Page::Wifi); break;
            case Action::Update: draw(Page::Update); break;
            case Action::CheckUpdate:
                if (!updateJob.valid()) {
                    updateJob = std::async(std::launch::async, checkUpdate, options.updateUrl,
                                           std::string(RETROCAM_VERSION), options.simulator);
                    draw(Page::Update);
                }
                break;
            case Action::Settings: confirmPower = false; draw(Page::Settings); break;
            case Action::Capture: {
                if (!lastFrame) throw std::runtime_error("No camera frame");
                lastCapture = lastFrame;
                selected = {};
                const auto path = newJob(fs::path(options.data) / "photos", options.jpeg ? ".jpg" : ".ppm");
                if (options.jpeg) saveJpeg(path, lastCapture);
                else savePhoto(path, apply(lastCapture, filter));
                lastPhoto = path;
                notice = "Photo saved";
                lv_label_set_text(status, notice.c_str());
                break;
            }
            case Action::Previous:
            case Action::Next:
                if (!photos.empty()) {
                    photoIndex = (photoIndex + photos.size() + (action == Action::Next ? 1 : photos.size()-1)) % photos.size();
                    selected = readPhoto(photos[photoIndex]);
                }
                draw(Page::Album); break;
            case Action::UsePhoto:
                printSource = options.jpeg && photoIndex < photos.size() && photos[photoIndex] == lastPhoto && lastCapture ? lastCapture : selected;
                prepare();
                if (!printSource) notice = "Select a photo first";
                draw(Page::Print); break;
            case Action::Send: {
                if (!raster.height) throw std::runtime_error("No print preview");
#ifdef RETROCAM_BLUEZ
                if (!options.mxw01.empty()) {
                    if (printJob.valid()) throw std::runtime_error("Print already in progress");
                    printJob = std::async(std::launch::async, [job = raster, device = options.mxw01] {
                        auto link = v5x::connectBluez(device);
                        v5x::printDot(*link, job);
                    });
                    notice = "Sending MXW01 dot job";
                    lv_label_set_text(status, notice.c_str());
                    break;
                }
#endif
#ifdef RETROCAM_PRINTER_PROFILE
                if (options.blePrint) {
                    if (printJob.valid()) throw std::runtime_error("Print already in progress");
                    printJob = std::async(std::launch::async, [job = raster] {
                        auto transport = makeBluezGatt();
                        auto protocol = makePrinterProtocol();
                        if (!protocol) throw std::runtime_error("Printer profile unavailable");
                        protocol->print(*transport, job);
                    });
                    notice = "Sending BLE print job";
                } else
#endif
                {
                    spool(newJob(fs::path(options.data) / "spool", ".pbm"), raster);
                    notice = "Simulated job saved to spool";
                }
                lv_label_set_text(status, notice.c_str());
                break;
            }
            case Action::Dither:
                if (!options.mxw01.empty()) break;
                printStyle = static_cast<PrintStyle>((static_cast<int>(printStyle) + 1) % 4);
                prepare(); draw(Page::Print); break;
            case Action::Filter:
                filter = nextFilter;
                notice = std::string("Capture filter: ") + filters[int(filter)];
                draw(Page::Camera); break;
            case Action::Power:
                if (!confirmPower) { confirmPower = true; draw(Page::Settings); break; }
                if (options.simulator) stopping = 1;
                else {
                    std::ofstream request("/run/retrocam/poweroff");
                    request << "poweroff\n";
                    request.close();
                    if (!request) throw std::runtime_error("Power off unavailable");
                    notice = "System is shutting down";
                    lv_label_set_text(status, notice.c_str());
                }
                break;
            case Action::Cancel: confirmPower = false; draw(Page::Settings); break;
            }
        } catch (const std::exception& error) {
            notice = error.what();
            lv_label_set_text(status, notice.c_str());
        }
    }

    void handlePendingAction()
    {
        if (!pending) return;
        const Action action = *pending;
        pending.reset();
        dispatch(action);
    }

    void tapForExercise(int x, int y)
    {
#ifdef RETROCAM_SDL
        if (page == Page::Camera) updateCamera();
        lv_refr_now(display);
        platform.present();
        sdlTestTap(x, y);
        for (int event = 0; event < 10 && !pending; ++event) {
            if (!platform.poll()) throw std::runtime_error("Simulator closed during test");
            lv_indev_read(input);
        }
        if (!pending) throw std::runtime_error("Simulated tap did not activate a button at " +
                                               std::to_string(x) + "," + std::to_string(y));
        handlePendingAction();
#else
        (void)x; (void)y;
#endif
    }

    void exerciseWifi()
    {
#ifdef RETROCAM_SDL
        using State = WifiDemo::State;
        const auto verify = [](bool result) {
            if (!result) throw std::runtime_error("Wi-Fi demo regression");
        };
        const auto tap = [&](int x, int y) { tapForExercise(x, y); };
        tap(426, 293); // Settings
        tap(420, 195); // Wi-Fi demo
        tap(250, 250); // Scan
        verify(page == Page::WifiScan);
        tap(230, 155); // Unavailable fixture
        verify(wifi.ssid == WifiDemo::networks[1] && wifi.passwordField);
        tap(27, 150);  // q
        tap(34, 250);  // Uppercase
        tap(27, 150);  // Q
        tap(34, 250);  // Numbers
        tap(27, 150);  // 1
        tap(27, 181);  // !
        tap(34, 250);  // Symbols
        tap(27, 150);  // {
        tap(101, 250); // space
        tap(170, 250); // delete space
        verify(wifi.passwordText() == "*****");
        tap(446, 118); // Show
        verify(wifi.passwordText() == "qQ1!{");
        tap(446, 118); // Hide
        verify(wifi.passwordText() == "*****");
        tap(337, 250); // Reject short password
        verify(wifi.state == State::Invalid);
        tap(420, 250); // Cancel and clear
        verify(wifi.state == State::Cancelled && wifi.passwordText().empty());
        tap(337, 250); // Demo connection (open fixture)
        verify(wifi.state == State::Connecting && wifi.tick(Clock::now() + std::chrono::seconds(1)));
        verify(wifi.state == State::DemoFailure);
        draw(Page::Wifi);
        tap(337, 250); // Retry before cancellation
        verify(wifi.state == State::Connecting);
        tap(60, 135);  // Cancel attempt before its deadline
        verify(wifi.state == State::Cancelled && !wifi.tick(Clock::now() + std::chrono::seconds(1)));
        tap(250, 250); // Scan
        tap(100, 210); // Manual SSID
        verify(wifi.ssid.empty() && !wifi.passwordField);
        tap(27, 150);
        verify(wifi.ssid == "q");
        tap(337, 250);
        verify(wifi.state == State::Connecting && wifi.tick(Clock::now() + std::chrono::seconds(1)));
        verify(wifi.state == State::DemoSuccess);
        draw(Page::Wifi);
        tap(52, 293);  // Camera
        tap(402, 180); // Offline photo
        verify(page == Page::Camera && std::filesystem::exists(lastPhoto));
        std::clog << "Wi-Fi demo exercised; no network access\n";
#endif
    }

    void exercise()
    {
#ifdef RETROCAM_SDL
        const std::array<std::pair<int, int>, 9> buttons{{
            {330, 293}, {341, 105}, {402, 195}, {142, 293}, {402, 178},
            {382, 111}, {382, 173}, {426, 293}, {52, 293}}};
        const auto tap = [&](int x, int y) { tapForExercise(x, y); };
        for (const auto& [x, y] : buttons) tap(x, y);
        tap(426, 293);
        tap(267, 195);
        tap(98, 195);
        updateJob.wait();
        pollUpdate();
        if (update.version != "2.2.0") throw std::runtime_error("Simulator update check did not render");

        if (options.visionDemo) {
            tap(52, 294);
            tap(434, 226);
            tap(365, 226);
            const auto deadline = Clock::now() + std::chrono::seconds(4);
            while (Clock::now() < deadline) {
                updateCamera();
                pollVision(Clock::now());
                lv_timer_handler();
                platform.present();
                std::this_thread::sleep_for(std::chrono::milliseconds(85));
            }
            if (!trackedFace) throw std::runtime_error("Simulator face tracking did not render");
        }
#endif
    }

    void updateFaceBox()
    {
        if (!faceWidget) return;
        if (!trackedFace || !lastFrame || !faceEnabled) {
            lv_obj_add_flag(faceWidget, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        const auto box = *trackedFace;
        const int w = descriptor.header.w, h = descriptor.header.h;
        const int left = 171 - w / 2, top = 141 - h / 2;
        lv_obj_set_pos(faceWidget, left + int(box.x*w), top + int(box.y*h));
        lv_obj_set_size(faceWidget, std::max(2, int(box.w*w)), std::max(2, int(box.h*h)));
        lv_obj_remove_flag(faceWidget, LV_OBJ_FLAG_HIDDEN);
    }

    void pollVision(Clock::time_point now)
    {
        if (visionJob.valid() && visionJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                const auto [generation, result] = visionJob.get();
                if (generation == visionGeneration && page == Page::Camera) {
                    trackedFace = result.face;
                    updateFaceBox();
                    if (palmEnabled && lastFrame && shutter.observe(result.palm, now)) dispatch(Action::Capture);
                }
            } catch (const std::exception& error) {
                std::cerr << "Vision: " << error.what() << '\n';
                if (submittedVisionGeneration == visionGeneration && page == Page::Camera) {
                    palmEnabled = faceEnabled = false;
                    trackedFace.reset();
                    notice = "Vision unavailable; check model files";
                    draw(Page::Camera);
                }
            }
        }
        if (page != Page::Camera || !vision || visionJob.valid() || now < nextVision ||
            !lastFrame || (!palmEnabled && !faceEnabled)) return;

        nextVision = now + std::chrono::milliseconds(250);
        submittedVisionGeneration = visionGeneration;
        visionJob = std::async(std::launch::async,
            [detector = vision.get(), frame = lastFrame, generation = visionGeneration,
             palm = palmEnabled, face = faceEnabled] {
                return std::make_pair(generation, detector->detect(frame, palm, face));
            });
    }

    std::unique_ptr<VisionDetector> vision;
    std::future<std::pair<unsigned, VisionResult>> visionJob;
    std::optional<FaceBox> trackedFace;
    PalmShutter shutter;
    Clock::time_point nextVision{};
    unsigned visionGeneration = 0, submittedVisionGeneration = 0;
    bool palmEnabled = false, faceEnabled = false;
    lv_obj_t* faceWidget = nullptr;
    void pollUpdate()
    {
        if (!updateJob.valid() || updateJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        update = updateJob.get();
        if (page == Page::Update) draw(Page::Update);
    }

    UpdateStatus update{{}, "Ready to check"};
    std::future<UpdateStatus> updateJob;
    std::future<void> printJob;
    Options options;
    Platform& platform;
    std::unique_ptr<Camera> camera;
    lv_display_t* display = nullptr;
    lv_indev_t* input = nullptr;
    lv_obj_t *root = nullptr, *status = nullptr, *batteryLabel = nullptr, *imageWidget = nullptr;
    std::array<std::uint16_t, width * 24> displayBuffer{};
    std::vector<std::uint16_t> pixels;
    lv_image_dsc_t descriptor{};
    std::array<Binding, 48> bindings{};
    int buttonCount = 0, nextData = 0;
    WifiDemo wifi;
    std::optional<Action> pending;
    Filter filter = Filter::Original, nextFilter = Filter::Original;
    Frame lastFrame, lastCapture, selected, printSource;
    fs::path lastPhoto;
    PrintStyle printStyle = PrintStyle::Floyd;
    Raster raster;
    std::vector<fs::path> photos;
    std::size_t photoIndex = 0;
    Page page = Page::Camera;
    bool confirmPower = false;
    std::string notice;
};
}
}

int main(int argc, char** argv)
{
    try {
        const auto options = retro::parse(argc, argv);
        auto platform = options.simulator ?
#ifdef RETROCAM_SDL
            retro::sdl()
#else
            throw std::runtime_error("SDL2 backend is disabled")
#endif
            : retro::framebuffer(options.fb, options.touch);
        std::signal(SIGINT, retro::stop);
        std::signal(SIGTERM, retro::stop);
        lv_init();
        lv_tick_set_cb([]() -> std::uint32_t {
            static const auto start = retro::Clock::now();
            return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(retro::Clock::now() - start).count());
        });
        {
            retro::App app(options, *platform);
            app.run();
        }
        lv_deinit();
    } catch (const std::exception& error) {
        std::cerr << "RetroCam: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
