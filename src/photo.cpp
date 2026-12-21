#include "photo.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

#ifdef RETROCAM_UVC
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#endif

namespace retro {
bool jpegAvailable()
{
#ifdef RETROCAM_UVC
    return true;
#else
    return false;
#endif
}

void saveJpeg(const fs::path& path, const Frame& frame)
{
    if (!frame) throw std::invalid_argument("No camera frame");
#ifdef RETROCAM_UVC
    const cv::Mat rgb(frame.height, frame.width, CV_8UC3, const_cast<std::uint8_t*>(frame.rgb.data()));
    cv::Mat bgr;
    cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
    std::vector<std::uint8_t> bytes;
    if (!cv::imencode(".jpg", bgr, bytes, {cv::IMWRITE_JPEG_QUALITY, 80}))
        throw std::runtime_error("JPEG encoding failed");
    savePhotoBytes(path, bytes);
#else
    (void)path;
    throw std::runtime_error("JPEG codec unavailable");
#endif
}

Frame readPhoto(const fs::path& path)
{
    if (path.extension() == ".ppm") return loadPhoto(path);
#ifdef RETROCAM_UVC
    cv::Mat image = cv::imread(path.string(), cv::IMREAD_COLOR | cv::IMREAD_IGNORE_ORIENTATION);
    if (image.empty() || image.cols > 4096 || image.rows > 4096)
        throw std::runtime_error("Unreadable or oversized JPEG");
    cv::Mat rgb;
    cv::cvtColor(image, rgb, cv::COLOR_BGR2RGB);
    return {rgb.cols, rgb.rows, {rgb.datastart, rgb.dataend}};
#else
    throw std::runtime_error("JPEG codec unavailable");
#endif
}
}
