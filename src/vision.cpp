#include "vision.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#ifdef RETROCAM_UVC
#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>
#endif

namespace retro {
using namespace std::chrono_literals;

bool PalmShutter::observe(bool palm, Clock::time_point now)
{
    if (last != Clock::time_point{} && now - last > 1500ms) positives = negatives = 0;
    last = now;
    if (!palm) {
        positives = 0;
        if (++negatives >= 2) latched = false;
        return false;
    }
    negatives = 0;
    if (latched) return false;
    if (positives++ == 0) first = now;
    if (positives < 3 || now - first < 600ms) return false;
    latched = true;
    return true;
}

namespace {
class Demo final : public VisionDetector {
    unsigned tick = 0;
    VisionResult detect(const Frame&, bool palm, bool face) override
    {
        const auto step = tick++ % 24;
        VisionResult result;
        result.palm = palm && step >= 2 && step <= 9;
        if (face) result.face = FaceBox{.38f + .10f * std::sin(tick * .16f), .23f, .20f, .32f};
        return result;
    }
};

#ifdef RETROCAM_UVC
class OpenCvVision final : public VisionDetector {
public:
    explicit OpenCvVision(std::string modelPath) : directory(std::move(modelPath)) {}

    VisionResult detect(const Frame& frame, bool palm, bool face) override
    {
        if (!frame) return {};
        const cv::Mat rgb(frame.height, frame.width, CV_8UC3, const_cast<std::uint8_t*>(frame.rgb.data()));
        VisionResult result;
        if (palm) result.palm = detectPalm(rgb);
        if (face) result.face = detectFace(rgb);
        return result;
    }

private:
    bool detectPalm(const cv::Mat& rgb)
    {
        if (palmModel.empty()) palmModel = cv::dnn::readNetFromONNX(directory + "/palm.onnx");
        constexpr int size = 192;
        const double ratio = double(size) / std::max(rgb.cols, rgb.rows);
        const int w = std::max(1, int(rgb.cols * ratio)), h = std::max(1, int(rgb.rows * ratio));
        cv::Mat scaled, padded, normalized;
        cv::resize(rgb, scaled, {w, h});
        cv::copyMakeBorder(scaled, padded, (size-h)/2, (size-h+1)/2,
                          (size-w)/2, (size-w+1)/2, cv::BORDER_CONSTANT);
        padded.convertTo(normalized, CV_32FC3, 1.0 / 255);
        const int dims[]{1, size, size, 3};
        palmModel.setInput(normalized.reshape(1, 4, dims));
        std::vector<cv::Mat> outputs;
        palmModel.forward(outputs, palmModel.getUnconnectedOutLayersNames());
        for (const auto& output : outputs) {
            if (output.total() != 2016 || output.type() != CV_32F) continue;
            // Model scores are logits. 0.94446 corresponds to 0.72 probability.
            const auto scores = output.reshape(1, 1);
            double peak;
            cv::minMaxLoc(scores, nullptr, &peak);
            return peak >= 0.94446;
        }
        throw std::runtime_error("Unexpected palm model output");
    }

    std::optional<FaceBox> detectFace(const cv::Mat& rgb)
    {
        constexpr int size = 320;
        if (!faceModel) faceModel = cv::FaceDetectorYN::create(directory + "/yunet.onnx", "", {size, size}, .8f);
        const double ratio = double(size) / std::max(rgb.cols, rgb.rows);
        const int w = std::max(1, int(rgb.cols * ratio)), h = std::max(1, int(rgb.rows * ratio));
        cv::Mat scaled, bgr, padded, faces;
        cv::resize(rgb, scaled, {w, h});
        cv::cvtColor(scaled, bgr, cv::COLOR_RGB2BGR);
        cv::copyMakeBorder(bgr, padded, 0, size-h, 0, size-w, cv::BORDER_CONSTANT);
        faceModel->detect(padded, faces);

        std::optional<FaceBox> selected;
        float rank = -1;
        for (int row = 0; row < faces.rows; ++row) {
            const float* f = faces.ptr<float>(row);
            if (!std::isfinite(f[0]) || !std::isfinite(f[1]) || !std::isfinite(f[2]) || !std::isfinite(f[3])) continue;
            const float x = std::clamp(f[0] / w, 0.f, 1.f), y = std::clamp(f[1] / h, 0.f, 1.f);
            const float right = std::clamp((f[0] + f[2]) / w, 0.f, 1.f);
            const float bottom = std::clamp((f[1] + f[3]) / h, 0.f, 1.f);
            if (right <= x || bottom <= y) continue;
            FaceBox candidate{x, y, right - x, bottom - y};
            float weight = candidate.w * candidate.h;
            if (previous) {
                const float overlapW = std::max(0.f, std::min(right, previous->x + previous->w) - std::max(x, previous->x));
                const float overlapH = std::max(0.f, std::min(bottom, previous->y + previous->h) - std::max(y, previous->y));
                weight += 2 * overlapW * overlapH;
            }
            if (weight > rank) { rank = weight; selected = candidate; }
        }
        if (selected && previous) {
            auto& box = *selected;
            if (std::abs(box.x - previous->x) + std::abs(box.y - previous->y) < .18f) {
                box.x = .65f*box.x + .35f*previous->x;
                box.y = .65f*box.y + .35f*previous->y;
                box.w = .65f*box.w + .35f*previous->w;
                box.h = .65f*box.h + .35f*previous->h;
            }
        }
        previous = selected;
        return selected;
    }

    std::string directory;
    cv::dnn::Net palmModel;
    cv::Ptr<cv::FaceDetectorYN> faceModel;
    std::optional<FaceBox> previous;
};
#endif
}

std::unique_ptr<VisionDetector> makeVision(const std::string& modelDirectory, bool demo)
{
    if (demo) return std::make_unique<Demo>();
#ifdef RETROCAM_UVC
    return std::make_unique<OpenCvVision>(modelDirectory);
#else
    (void)modelDirectory;
    return {};
#endif
}
}
