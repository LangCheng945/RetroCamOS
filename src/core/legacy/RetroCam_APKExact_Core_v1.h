#pragma once

#include <stddef.h>
#include <stdint.h>

namespace retrocam_apk {

constexpr int kClaheTilesX = 8;
constexpr int kClaheTilesY = 8;
constexpr int kClaheBins = 256;
constexpr size_t kClaheLutBytes =
    static_cast<size_t>(kClaheTilesX) * kClaheTilesY * kClaheBins;

enum class Status : uint8_t {
  kOk = 0,
  kInvalidArgument,
  kUnsupportedDimensions,
};

struct PipelineStats {
  double inputMean;
  float gamma;
  double gammaMean;
  float enhanceAlpha;
  uint32_t blackDots;
  uint32_t whiteDots;
};

// OpenCV 3.4.9 RGB_565 roundtrip followed by the APK's code-10
// BGRA2GRAY call on an RGBA Mat. The red and blue coefficients are therefore
// intentionally swapped. This helper assumes RGB values after resize.
uint8_t apkGrayFromRgb888(uint8_t red, uint8_t green, uint8_t blue);

double meanU8(const uint8_t* pixels, size_t count);
float selectGamma(double mean);
void applyGammaInPlace(uint8_t* pixels, size_t count, float gamma);
float selectEnhanceAlpha(double gammaMean);
void applyEnhanceInPlace(uint8_t* pixels, size_t count, float alpha);

// OpenCV GaussianBlur(Size(3,3), sigmaX=0) with BORDER_REFLECT_101.
// src and dst may not alias.
Status gaussianBlur3x3Reflect101(const uint8_t* src,
                                uint8_t* dst,
                                int width,
                                int height);

// Exact OpenCV 3.4.9 CPU algorithm for the project's divisible 384x288 case:
// clipLimit=2.0, tileGridSize=8x8. lutScratch must have kClaheLutBytes.
// histScratch must have 256 int32_t entries. src and dst may not alias.
Status applyClahe2_8x8Divisible(const uint8_t* src,
                               uint8_t* dst,
                               int width,
                               int height,
                               uint8_t* lutScratch,
                               int32_t* histScratch);

// filter2D ddepth=-1 with kernel [0 -1 0; -1 5 -1; 0 -1 0] and
// BORDER_REFLECT_101. src and dst may not alias.
Status sharpenReflect101(const uint8_t* src,
                         uint8_t* dst,
                         int width,
                         int height);

// APK Sierra-3 semantics. workScratch must have width*height int32_t entries.
// packed receives height*ceil(width/8) bytes. Black is 1 and the leftmost
// pixel in each byte is bit 0 (spatial LSB-first).
Status sierraDitherAndPackLSB(const uint8_t* src,
                             uint8_t* packed,
                             int width,
                             int height,
                             int32_t* workScratch,
                             uint32_t* blackDots,
                             uint32_t* whiteDots);

// Runs the APK stages after grayscale conversion. The input gray buffer is
// modified. scratchU8 must have width*height bytes and must not alias gray.
// For 384x288: workScratch=442,368 bytes; lutScratch=16,384 bytes.
Status processGrayToPacked(uint8_t* gray,
                           uint8_t* scratchU8,
                           int32_t* workScratch,
                           uint8_t* lutScratch,
                           int32_t* histScratch,
                           uint8_t* packed,
                           int width,
                           int height,
                           PipelineStats* stats);

// V5X high-definition path from getBitMapHexForV5xGrayPrint(). The final
// enhanced grayscale image is returned in gray; Sierra dithering is not run.
Status processGrayForGrayPrint(uint8_t* gray,
                               uint8_t* scratchU8,
                               uint8_t* lutScratch,
                               int32_t* histScratch,
                               int width,
                               int height,
                               PipelineStats* stats);

}  // namespace retrocam_apk
