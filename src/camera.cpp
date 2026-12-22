#include "devices.hpp"

#ifdef RETROCAM_UVC
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>
#endif
#include <stdexcept>
#ifdef __linux__
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace retro {
namespace {
using namespace std::chrono_literals;

class SimCamera final : public Camera {
    unsigned tick = 0;
    std::pair<Frame, std::string> latest() override { return {simulatedFrame(tick++), {}}; }
};


#ifdef __linux__
class CsiProcess {
public:
    int start()
    {
        // stdout carries raw video; diagnostics remain on stderr.
        static char program[] = "rpicam-vid";
        static char nopreview[] = "--nopreview", timeout[] = "--timeout", forever[] = "0";
        static char codec[] = "--codec", yuv[] = "yuv420", widthArg[] = "--width", w[] = "640";
        static char heightArg[] = "--height", h[] = "480", fps[] = "--framerate", rate[] = "12";
        static char output[] = "--output", stdoutArg[] = "-";
        char* const argv[] = {program,nopreview,timeout,forever,codec,yuv,widthArg,w,heightArg,h,
                              fps,rate,output,stdoutArg,nullptr};
        int pipes[2];
        if (pipe2(pipes, O_CLOEXEC) < 0) return errno;
        posix_spawn_file_actions_t actions;
        int error = posix_spawn_file_actions_init(&actions);
        if (!error) {
            // Dup2 must precede close; stdin/stdout may have been closed by a caller.
            error = posix_spawn_file_actions_adddup2(&actions, pipes[1], STDOUT_FILENO);
            if (!error && pipes[0] != STDOUT_FILENO)
                error = posix_spawn_file_actions_addclose(&actions, pipes[0]);
            if (!error && pipes[1] != STDOUT_FILENO)
                error = posix_spawn_file_actions_addclose(&actions, pipes[1]);
            if (!error)
                error = posix_spawnp(&pid, program, &actions, nullptr, argv, environ);
            posix_spawn_file_actions_destroy(&actions);
        }
        close(pipes[1]);
        if (error) {
            pid = -1;
            close(pipes[0]);
            return error;
        }
        fd = pipes[0];
        return 0;
    }

    CsiProcess() = default;
    CsiProcess(const CsiProcess&) = delete;
    CsiProcess& operator=(const CsiProcess&) = delete;

    ~CsiProcess()
    {
        if (fd >= 0) close(fd);
        if (pid < 0) return;
        kill(pid, SIGTERM);
        for (int i = 0; i < 10; ++i) {
            const auto done = waitpid(pid, nullptr, WNOHANG);
            if (done == pid || (done < 0 && errno == ECHILD)) return;
            std::this_thread::sleep_for(20ms);
        }
        kill(pid, SIGKILL);
        while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
    }

    bool readFrame(std::vector<std::uint8_t>& data, const std::atomic<bool>& stop)
    {
        auto deadline = std::chrono::steady_clock::now() + 4s;
        std::size_t offset = 0;
        while (offset < data.size() && !stop && std::chrono::steady_clock::now() < deadline) {
            pollfd p{fd, POLLIN, 0};
            const auto ready = poll(&p, 1, 100);
            if (ready < 0 && errno != EINTR) return false;
            if (ready <= 0) continue;
            if (!(p.revents & POLLIN)) return false;
            const auto size = read(fd, data.data() + offset, data.size() - offset);
            if (size < 0 && errno == EINTR) continue;
            if (size <= 0) return false;
            offset += static_cast<std::size_t>(size);
        }
        return offset == data.size();
    }

private:
    pid_t pid = -1;
    int fd = -1;
};

class CsiCamera final : public Camera {
public:
    CsiCamera() : worker([this] { run(); }) {}
    ~CsiCamera() override { stop = true; worker.join(); }

    std::pair<Frame, std::string> latest() override
    {
        std::lock_guard lock(mutex);
        return {frame, status};
    }

private:
    static constexpr int w = 640, h = 480;
    static constexpr std::size_t lumaSize = w * h;
    static Frame toRgb(const std::vector<std::uint8_t>& raw)
    {
        // TV-range planar I420 (Y, then U, then V), produced without scaling to the LCD.
        Frame next{w, h, std::vector<std::uint8_t>(lumaSize * 3)};
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const std::size_t p = y * w + x, uv = (y / 2) * (w / 2) + x / 2;
                const int l = std::max(0, static_cast<int>(raw[p]) - 16), u = raw[lumaSize + uv] - 128;
                const int v = raw[lumaSize + lumaSize / 4 + uv] - 128;
                const auto component = [](int value) {
                    return static_cast<std::uint8_t>(std::clamp((value + 128) / 256, 0, 255));
                };
                next.rgb[p * 3]       = component(298 * l + 409 * v);
                next.rgb[p * 3 + 1] = component(298 * l - 100 * u - 208 * v);
                next.rgb[p * 3 + 2] = component(298 * l + 516 * u);
            }
        }
        return next;
    }

    void publish(Frame next, const char* message)
    {
        std::lock_guard lock(mutex);
        frame = std::move(next);
        status = message;
    }

    void run()
    {
        std::vector<std::uint8_t> raw(lumaSize * 3 / 2);
        while (!stop) {
            {
                CsiProcess child;
                const int error = child.start();
                if (error) {
                    publish({}, error == ENOENT ? "CSI needs rpicam-vid" : "CSI capture could not start");
                } else {
                    while (child.readFrame(raw, stop))
                        publish(toRgb(raw), "");
                    if (!stop) publish({}, "CSI camera unavailable. Retrying...");
                }
            }
            for (int i = 0; i < 10 && !stop; ++i) std::this_thread::sleep_for(100ms);
        }
    }

    std::mutex mutex;
    Frame frame;
    std::string status = "Opening CSI camera...";
    std::atomic<bool> stop{false};
    std::thread worker;
};
#endif

#ifdef RETROCAM_UVC
class UsbCamera final : public Camera {
public:
    explicit UsbCamera(std::string device) : worker([this, device] { run(device); }) {}
    ~UsbCamera() override { stop = true; worker.join(); }

    std::pair<Frame, std::string> latest() override
    {
        std::lock_guard lock(mutex);
        return {frame, status};
    }

private:
    void publish(Frame next, std::string message)
    {
        std::lock_guard lock(mutex);
        frame = std::move(next);
        status = std::move(message);
    }

    void run(const std::string& device)
    {
        while (!stop) {
            try {
                cv::VideoCapture capture(device, cv::CAP_V4L2);
                if (capture.isOpened()) {
                    capture.set(cv::CAP_PROP_FRAME_WIDTH, 640);
                    capture.set(cv::CAP_PROP_FRAME_HEIGHT, 480);
                    cv::Mat bgr, rgb;
                    while (!stop && capture.read(bgr)) {
                        if (bgr.empty()) break;
                        const double scale = std::min({1.0, 640.0 / bgr.cols, 480.0 / bgr.rows});
                        if (scale < 1) cv::resize(bgr, bgr, {}, scale, scale, cv::INTER_AREA);
                        cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
                        publish({rgb.cols, rgb.rows, {rgb.datastart, rgb.dataend}}, {});
                    }
                }
            } catch (const cv::Exception&) {
                // The next retry reopens the device after a driver or format failure.
            }
            publish({}, "Camera unavailable. Retrying...");
            for (int i = 0; i < 10 && !stop; ++i) std::this_thread::sleep_for(100ms);
        }
    }

    std::mutex mutex;
    Frame frame;
    std::string status = "Opening camera...";
    std::atomic<bool> stop{false};
    std::thread worker;
};
#endif
}

std::unique_ptr<Camera> makeCamera(const std::string& device)
{
    if (device.empty()) return std::make_unique<SimCamera>();
#ifdef __linux__
    if (device == "csi") return std::make_unique<CsiCamera>();
#endif
#ifdef RETROCAM_UVC
    return std::make_unique<UsbCamera>(device);
#else
    throw std::invalid_argument("UVC support is disabled in this build");
#endif
}
}
