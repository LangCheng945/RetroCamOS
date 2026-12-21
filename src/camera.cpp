#include "devices.hpp"

#ifdef RETROCAM_UVC
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>
#endif
#include <stdexcept>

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
#ifdef RETROCAM_UVC
    return std::make_unique<UsbCamera>(device);
#else
    throw std::invalid_argument("UVC support is disabled in this build");
#endif
}
}
