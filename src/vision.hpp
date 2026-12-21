#pragma once
#include "imaging.hpp"

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace retro {
struct FaceBox { float x, y, w, h; }; // Normalized coordinates in the source frame.
struct VisionResult {
    std::optional<FaceBox> face;
    bool palm = false;
};

class PalmShutter {
public:
    using Clock = std::chrono::steady_clock;
    bool observe(bool palm, Clock::time_point now);
    void reset() { *this = {}; }
private:
    Clock::time_point last{}, first{};
    unsigned positives = 0, negatives = 0;
    bool latched = false;
};

class VisionDetector {
public:
    virtual ~VisionDetector() = default;
    virtual VisionResult detect(const Frame&, bool palm, bool face) = 0;
};
std::unique_ptr<VisionDetector> makeVision(const std::string& modelDirectory, bool demo);
}
