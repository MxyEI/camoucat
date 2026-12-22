/*
Canvas noise fixed for an identity (canvas:noiseSeed).

Readback and exports of a drawing change a few of its smoothed pixels: text,
curves and gradients, where a pixel differs from every neighbour. Which ones,
and by how much, follows the seed, the pixel's place and its colour, so a
drawing reads back the same every time, in every thread and every export, and
differently under another seed. Solid areas and their borders stay exact.
*/

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

#include "MaskConfig.hpp"

namespace CanvasNoise {

inline std::optional<uint32_t> Seed() {
  auto seed = MaskConfig::GetUint32("canvas:noiseSeed");
  if (seed && *seed) {
    return seed;
  }
  return std::nullopt;
}

inline uint32_t Mix(uint32_t h) {
  h ^= h >> 16;
  h *= 0x7feb352du;
  h ^= h >> 15;
  h *= 0x846ca68bu;
  h ^= h >> 16;
  return h;
}

// Byte offsets of red, green, blue and alpha in a 4-byte pixel.
struct Layout {
  uint8_t r, g, b, a;
};
constexpr Layout kBGRA{2, 1, 0, 3};
constexpr Layout kRGBA{0, 1, 2, 3};

// aAround: the block at (aX, aY), aWidth by aHeight pixels, aStride bytes a
// row, which holds the region (aRx, aRy, aRw, aRh) and one pixel around it
// where the surface has it. aOut: the region's pixels, aOutStride bytes a row,
// changed in place; it may be aAround itself. aFlip: the surface's height when
// its rows count from the bottom (WebGL), so a pixel gets the noise it has in
// the canvas's image. Colour channels stay within alpha, as premultiplied.
inline void Apply(uint32_t aSeed, const uint8_t* aAround, int32_t aX,
                  int32_t aY, int32_t aWidth, int32_t aHeight, size_t aStride,
                  uint8_t* aOut, size_t aOutStride, int32_t aRx, int32_t aRy,
                  int32_t aRw, int32_t aRh, Layout aLayout,
                  int32_t aFlip = 0) {
  // Decided on the pixels as read, then written: aOut may be aAround.
  std::vector<std::pair<size_t, uint8_t>> changes;
  const int32_t top = std::max(aRy, aY);
  const int32_t bottom = std::min(aRy + aRh, aY + aHeight);
  const int32_t left = std::max(aRx, aX);
  const int32_t right = std::min(aRx + aRw, aX + aWidth);
  for (int32_t y = top; y < bottom; y++) {
    const uint32_t row = static_cast<uint32_t>(aFlip ? aFlip - 1 - y : y);
    const uint8_t* line = aAround + static_cast<size_t>(y - aY) * aStride;
    for (int32_t x = left; x < right; x++) {
      const uint8_t* p = line + static_cast<size_t>(x - aX) * 4;
      const uint8_t alpha = p[aLayout.a];
      if (!alpha) {
        continue;
      }
      // A pixel like a neighbour belongs to a solid area, or to its border.
      if ((x > aX && !memcmp(p, p - 4, 4)) ||
          (x < aX + aWidth - 1 && !memcmp(p, p + 4, 4)) ||
          (y > aY && !memcmp(p, p - aStride, 4)) ||
          (y < aY + aHeight - 1 && !memcmp(p, p + aStride, 4))) {
        continue;
      }
      const uint32_t colour = p[aLayout.r] | (p[aLayout.g] << 8) |
                              (p[aLayout.b] << 16);
      const uint32_t h =
          Mix(aSeed ^
              Mix(static_cast<uint32_t>(x) * 73856093u ^ row * 19349663u) ^
              colour);
      if (h & 15) {
        continue;
      }
      const uint32_t channel = (h >> 4) % 3;
      const uint8_t offset =
          channel == 0 ? aLayout.r : channel == 1 ? aLayout.g : aLayout.b;
      const int step = (h >> 6) & 1 ? 1 : -1;
      int value = p[offset] + step;
      if (value < 0 || value > alpha) {
        value = p[offset] - step;
      }
      if (value < 0 || value > alpha) {
        continue;
      }
      changes.emplace_back(static_cast<size_t>(y - aRy) * aOutStride +
                               static_cast<size_t>(x - aRx) * 4 + offset,
                           static_cast<uint8_t>(value));
    }
  }
  for (const auto& [at, value] : changes) {
    aOut[at] = value;
  }
}

// A whole surface's pixels, changed in place.
inline void ApplyInPlace(uint32_t aSeed, uint8_t* aData, int32_t aWidth,
                         int32_t aHeight, size_t aStride, Layout aLayout,
                         int32_t aFlip = 0) {
  Apply(aSeed, aData, 0, 0, aWidth, aHeight, aStride, aData, aStride, 0, 0,
        aWidth, aHeight, aLayout, aFlip);
}

}  // namespace CanvasNoise
