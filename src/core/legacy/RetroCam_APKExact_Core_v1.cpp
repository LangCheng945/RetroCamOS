#include "RetroCam_APKExact_Core_v1.h"

#include <math.h>
#include <string.h>

namespace retrocam_apk {
namespace {

constexpr int kYuvShift = 14;
constexpr int kR2Y = 4899;
constexpr int kG2Y = 9617;
constexpr int kB2Y = 1868;

inline uint8_t saturateRoundDouble(double value) {
  long rounded = lrint(value);
  if (rounded < 0) return 0;
  if (rounded > 255) return 255;
  return static_cast<uint8_t>(rounded);
}

inline uint8_t saturateRoundFloat(float value) {
  long rounded = lrintf(value);
  if (rounded < 0) return 0;
  if (rounded > 255) return 255;
  return static_cast<uint8_t>(rounded);
}

inline uint8_t saturateInt(int value) {
  if (value < 0) return 0;
  if (value > 255) return 255;
  return static_cast<uint8_t>(value);
}

inline void addErrorIfInBounds(int32_t* work,
                               int width,
                               int height,
                               int x,
                               int y,
                               int dx,
                               int dy,
                               int32_t error,
                               int32_t weight) {
  const int nx = x + dx;
  const int ny = y + dy;
  if (nx < 0 || nx >= width || ny < 0 || ny >= height) return;
  work[static_cast<size_t>(ny) * width + nx] += (error * weight) / 32;
}

}  // namespace

uint8_t apkGrayFromRgb888(uint8_t red, uint8_t green, uint8_t blue) {
  // OpenCV RGB2BGR565 strips low bits; BGR5652RGBA restores by shifting left
  // and leaves those low bits zero (no bit replication).
  const int rq = red & 0xF8;
  const int gq = green & 0xFC;
  const int bq = blue & 0xF8;

  // The Mat is RGBA, but APK passes COLOR_BGRA2GRAY. OpenCV's fixed-point
  // coefficients therefore apply B2Y to Rq and R2Y to Bq.
  return static_cast<uint8_t>(
      (rq * kB2Y + gq * kG2Y + bq * kR2Y + (1 << (kYuvShift - 1))) >>
      kYuvShift);
}

double meanU8(const uint8_t* pixels, size_t count) {
  if (pixels == nullptr || count == 0) return 0.0;
  uint64_t sum = 0;
  for (size_t i = 0; i < count; ++i) sum += pixels[i];
  return static_cast<double>(sum) / static_cast<double>(count);
}

float selectGamma(double mean) {
  if (mean < 130.0) return 0.90f;
  if (mean < 170.0) return 0.95f;
  if (mean < 180.0) return 1.00f;
  if (mean < 190.0) return 1.05f;
  if (mean < 210.0) return 1.10f;
  if (mean < 230.0) return 1.20f;
  if (mean < 240.0) return 1.00f;
  return 1.30f;
}

void applyGammaInPlace(uint8_t* pixels, size_t count, float gamma) {
  if (pixels == nullptr || count == 0 || gamma == 1.0f) return;

  uint8_t lut[256];
  constexpr double kScaleDown = 0.00392156862745098;  // DEX literal.
  for (int i = 0; i < 256; ++i) {
    const double normalized = static_cast<double>(i) * kScaleDown;
    lut[i] = saturateRoundDouble(pow(normalized, static_cast<double>(gamma)) * 255.0);
  }
  for (size_t i = 0; i < count; ++i) pixels[i] = lut[pixels[i]];
}

float selectEnhanceAlpha(double gammaMean) {
  return gammaMean < 200.0 ? 1.07f : 1.06f;
}

void applyEnhanceInPlace(uint8_t* pixels, size_t count, float alpha) {
  if (pixels == nullptr) return;
  const double alphaAsDouble = static_cast<double>(alpha);
  for (size_t i = 0; i < count; ++i) {
    pixels[i] = saturateRoundDouble(fabs(static_cast<double>(pixels[i]) * alphaAsDouble));
  }
}

Status gaussianBlur3x3Reflect101(const uint8_t* src,
                                uint8_t* dst,
                                int width,
                                int height) {
  if (src == nullptr || dst == nullptr || width < 2 || height < 2 ||
      src == dst) {
    return Status::kInvalidArgument;
  }

  for (int y = 0; y < height; ++y) {
    const int y0 = y == 0 ? 1 : y - 1;
    const int y2 = y == height - 1 ? height - 2 : y + 1;
    for (int x = 0; x < width; ++x) {
      const int x0 = x == 0 ? 1 : x - 1;
      const int x2 = x == width - 1 ? width - 2 : x + 1;
      const int sum =
          src[static_cast<size_t>(y0) * width + x0] +
          2 * src[static_cast<size_t>(y0) * width + x] +
          src[static_cast<size_t>(y0) * width + x2] +
          2 * src[static_cast<size_t>(y) * width + x0] +
          4 * src[static_cast<size_t>(y) * width + x] +
          2 * src[static_cast<size_t>(y) * width + x2] +
          src[static_cast<size_t>(y2) * width + x0] +
          2 * src[static_cast<size_t>(y2) * width + x] +
          src[static_cast<size_t>(y2) * width + x2];
      dst[static_cast<size_t>(y) * width + x] =
          static_cast<uint8_t>((sum + 8) >> 4);
    }
  }
  return Status::kOk;
}

Status applyClahe2_8x8Divisible(const uint8_t* src,
                               uint8_t* dst,
                               int width,
                               int height,
                               uint8_t* lutScratch,
                               int32_t* histScratch) {
  if (src == nullptr || dst == nullptr || lutScratch == nullptr ||
      histScratch == nullptr || width <= 0 || height <= 0 || src == dst) {
    return Status::kInvalidArgument;
  }
  if ((width % kClaheTilesX) != 0 || (height % kClaheTilesY) != 0) {
    return Status::kUnsupportedDimensions;
  }

  const int tileWidth = width / kClaheTilesX;
  const int tileHeight = height / kClaheTilesY;
  const int tilePixels = tileWidth * tileHeight;
  const float lutScale = static_cast<float>(kClaheBins - 1) / tilePixels;
  int clipLimit = static_cast<int>(2.0 * tilePixels / kClaheBins);
  if (clipLimit < 1) clipLimit = 1;

  for (int ty = 0; ty < kClaheTilesY; ++ty) {
    for (int tx = 0; tx < kClaheTilesX; ++tx) {
      memset(histScratch, 0, sizeof(int32_t) * kClaheBins);
      for (int localY = 0; localY < tileHeight; ++localY) {
        const uint8_t* row =
            src + static_cast<size_t>(ty * tileHeight + localY) * width +
            tx * tileWidth;
        for (int localX = 0; localX < tileWidth; ++localX) {
          ++histScratch[row[localX]];
        }
      }

      int clipped = 0;
      for (int i = 0; i < kClaheBins; ++i) {
        if (histScratch[i] > clipLimit) {
          clipped += histScratch[i] - clipLimit;
          histScratch[i] = clipLimit;
        }
      }

      const int redistBatch = clipped / kClaheBins;
      int residual = clipped - redistBatch * kClaheBins;
      for (int i = 0; i < kClaheBins; ++i) histScratch[i] += redistBatch;
      if (residual != 0) {
        int residualStep = kClaheBins / residual;
        if (residualStep < 1) residualStep = 1;
        for (int i = 0; i < kClaheBins && residual > 0;
             i += residualStep, --residual) {
          ++histScratch[i];
        }
      }

      uint8_t* tileLut =
          lutScratch + (ty * kClaheTilesX + tx) * kClaheBins;
      int sum = 0;
      for (int i = 0; i < kClaheBins; ++i) {
        sum += histScratch[i];
        tileLut[i] = saturateRoundFloat(sum * lutScale);
      }
    }
  }

  const float invTileWidth = 1.0f / tileWidth;
  const float invTileHeight = 1.0f / tileHeight;
  for (int y = 0; y < height; ++y) {
    const float tyf = y * invTileHeight - 0.5f;
    const int rawTy1 = static_cast<int>(floorf(tyf));
    const int rawTy2 = rawTy1 + 1;
    const float ya = tyf - rawTy1;
    const float ya1 = 1.0f - ya;
    const int ty1 = rawTy1 < 0 ? 0 : rawTy1;
    const int ty2 = rawTy2 >= kClaheTilesY ? kClaheTilesY - 1 : rawTy2;

    for (int x = 0; x < width; ++x) {
      const float txf = x * invTileWidth - 0.5f;
      const int rawTx1 = static_cast<int>(floorf(txf));
      const int rawTx2 = rawTx1 + 1;
      const float xa = txf - rawTx1;
      const float xa1 = 1.0f - xa;
      const int tx1 = rawTx1 < 0 ? 0 : rawTx1;
      const int tx2 = rawTx2 >= kClaheTilesX ? kClaheTilesX - 1 : rawTx2;

      const uint8_t value = src[static_cast<size_t>(y) * width + x];
      const uint8_t* lut11 =
          lutScratch + (ty1 * kClaheTilesX + tx1) * kClaheBins;
      const uint8_t* lut12 =
          lutScratch + (ty1 * kClaheTilesX + tx2) * kClaheBins;
      const uint8_t* lut21 =
          lutScratch + (ty2 * kClaheTilesX + tx1) * kClaheBins;
      const uint8_t* lut22 =
          lutScratch + (ty2 * kClaheTilesX + tx2) * kClaheBins;

      const float result =
          (lut11[value] * xa1 + lut12[value] * xa) * ya1 +
          (lut21[value] * xa1 + lut22[value] * xa) * ya;
      dst[static_cast<size_t>(y) * width + x] = saturateRoundFloat(result);
    }
  }
  return Status::kOk;
}

Status sharpenReflect101(const uint8_t* src,
                         uint8_t* dst,
                         int width,
                         int height) {
  if (src == nullptr || dst == nullptr || width < 2 || height < 2 || src == dst) {
    return Status::kInvalidArgument;
  }

  for (int y = 0; y < height; ++y) {
    const int upY = y == 0 ? 1 : y - 1;
    const int downY = y == height - 1 ? height - 2 : y + 1;
    for (int x = 0; x < width; ++x) {
      const int leftX = x == 0 ? 1 : x - 1;
      const int rightX = x == width - 1 ? width - 2 : x + 1;
      const size_t center = static_cast<size_t>(y) * width + x;
      const int filtered =
          5 * src[center] - src[static_cast<size_t>(upY) * width + x] -
          src[static_cast<size_t>(downY) * width + x] -
          src[static_cast<size_t>(y) * width + leftX] -
          src[static_cast<size_t>(y) * width + rightX];
      dst[center] = saturateInt(filtered);
    }
  }
  return Status::kOk;
}

Status sierraDitherAndPackLSB(const uint8_t* src,
                             uint8_t* packed,
                             int width,
                             int height,
                             int32_t* workScratch,
                             uint32_t* blackDots,
                             uint32_t* whiteDots) {
  if (src == nullptr || packed == nullptr || workScratch == nullptr ||
      width < 4 || height < 3) {
    return Status::kInvalidArgument;
  }

  const size_t pixels = static_cast<size_t>(width) * height;
  for (size_t i = 0; i < pixels; ++i) workScratch[i] = src[i];
  const int bytesPerRow = (width + 7) / 8;
  memset(packed, 0, static_cast<size_t>(bytesPerRow) * height);

  uint32_t black = 0;
  uint32_t white = 0;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const size_t index = static_cast<size_t>(y) * width + x;
      const int32_t oldValue = workScratch[index];
      int32_t error;
      if (oldValue <= 127) {
        ++black;
        packed[static_cast<size_t>(y) * bytesPerRow + (x >> 3)] |=
            static_cast<uint8_t>(1u << (x & 7));
        error = oldValue;
      } else {
        ++white;
        error = oldValue - 255;
      }

      addErrorIfInBounds(workScratch, width, height, x, y, 1, 0, error, 5);
      addErrorIfInBounds(workScratch, width, height, x, y, 2, 0, error, 3);
      addErrorIfInBounds(workScratch, width, height, x, y, -2, 1, error, 2);
      addErrorIfInBounds(workScratch, width, height, x, y, -1, 1, error, 4);
      addErrorIfInBounds(workScratch, width, height, x, y, 0, 1, error, 5);
      addErrorIfInBounds(workScratch, width, height, x, y, 1, 1, error, 4);
      addErrorIfInBounds(workScratch, width, height, x, y, 2, 1, error, 2);
      addErrorIfInBounds(workScratch, width, height, x, y, -1, 2, error, 2);
      addErrorIfInBounds(workScratch, width, height, x, y, 0, 2, error, 3);
      addErrorIfInBounds(workScratch, width, height, x, y, 1, 2, error, 2);
    }
  }

  if (blackDots != nullptr) *blackDots = black;
  if (whiteDots != nullptr) *whiteDots = white;
  return Status::kOk;
}

Status processGrayToPacked(uint8_t* gray,
                           uint8_t* scratchU8,
                           int32_t* workScratch,
                           uint8_t* lutScratch,
                           int32_t* histScratch,
                           uint8_t* packed,
                           int width,
                           int height,
                           PipelineStats* stats) {
  if (gray == nullptr || scratchU8 == nullptr || workScratch == nullptr ||
      lutScratch == nullptr || histScratch == nullptr || packed == nullptr ||
      width <= 0 || height <= 0 || gray == scratchU8) {
    return Status::kInvalidArgument;
  }

  const size_t count = static_cast<size_t>(width) * height;
  const double inputMean = meanU8(gray, count);
  const float gamma = selectGamma(inputMean);
  applyGammaInPlace(gray, count, gamma);

  const double gammaMean = meanU8(gray, count);
  const float alpha = selectEnhanceAlpha(gammaMean);
  applyEnhanceInPlace(gray, count, alpha);

  Status status = applyClahe2_8x8Divisible(
      gray, scratchU8, width, height, lutScratch, histScratch);
  if (status != Status::kOk) return status;

  status = sharpenReflect101(scratchU8, gray, width, height);
  if (status != Status::kOk) return status;

  uint32_t black = 0;
  uint32_t white = 0;
  status = sierraDitherAndPackLSB(
      gray, packed, width, height, workScratch, &black, &white);
  if (status != Status::kOk) return status;

  if (stats != nullptr) {
    stats->inputMean = inputMean;
    stats->gamma = gamma;
    stats->gammaMean = gammaMean;
    stats->enhanceAlpha = alpha;
    stats->blackDots = black;
    stats->whiteDots = white;
  }
  return Status::kOk;
}

Status processGrayForGrayPrint(uint8_t* gray,
                               uint8_t* scratchU8,
                               uint8_t* lutScratch,
                               int32_t* histScratch,
                               int width,
                               int height,
                               PipelineStats* stats) {
  if (gray == nullptr || scratchU8 == nullptr || lutScratch == nullptr ||
      histScratch == nullptr || width <= 0 || height <= 0 ||
      gray == scratchU8) {
    return Status::kInvalidArgument;
  }

  Status status = gaussianBlur3x3Reflect101(
      gray, scratchU8, width, height);
  if (status != Status::kOk) return status;

  const size_t count = static_cast<size_t>(width) * height;
  const double inputMean = meanU8(scratchU8, count);
  const float gamma = selectGamma(inputMean);
  applyGammaInPlace(scratchU8, count, gamma);

  const double gammaMean = meanU8(scratchU8, count);
  const float alpha = selectEnhanceAlpha(gammaMean);
  applyEnhanceInPlace(scratchU8, count, alpha);

  status = applyClahe2_8x8Divisible(
      scratchU8, gray, width, height, lutScratch, histScratch);
  if (status != Status::kOk) return status;

  status = sharpenReflect101(gray, scratchU8, width, height);
  if (status != Status::kOk) return status;
  memcpy(gray, scratchU8, count);

  if (stats != nullptr) {
    stats->inputMean = inputMean;
    stats->gamma = gamma;
    stats->gammaMean = gammaMean;
    stats->enhanceAlpha = alpha;
    stats->blackDots = 0;
    stats->whiteDots = 0;
  }
  return Status::kOk;
}

}  // namespace retrocam_apk
