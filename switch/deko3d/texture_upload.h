#pragma once
#include <bit>
#include <cstdint>
#include <cstring>

#include "gpu/texture.h"

namespace gpu::dk {
// Formats the upload buffer can take straight from guest memory. A palette
// requests expansion during the copy. All other layouts use SDK DecodeLevel.
struct UploadSource {
    const uint8_t* pixels;
    uint32_t pitch;
    const uint32_t* palette;
};

inline UploadSource DirectLevel(const TextureDesc& d, const FormatInfo& fi, const uint8_t* guest,
                                const uint32_t* palette, uint32_t level, uint32_t face,
                                uint32_t w, uint32_t h, uint32_t row_bytes) {
    const bool linear = d.format == 0x12 && d.linear && d.pitch >= row_bytes;
    const bool p8 = d.format == 0x0B && palette && !d.linear && d.depth == 1 &&
                    w >= 4 && h >= 2 && std::has_single_bit(w) && std::has_single_bit(h);
    if (!linear && !p8 && !fi.compressed) return {};
    const uint32_t offset = (d.cube ? face * FaceSize(d) : 0) + LevelOffset(d, level);
    return {guest + offset, linear ? d.pitch : row_bytes, p8 ? palette : nullptr};
}

// Four by two texels occupy eight consecutive Morton indices, in two 2x2
// squares. Increment just the remaining bits of each coordinate's mask.
inline void ExpandP8(uint8_t* dst, const uint8_t* src, const uint32_t* palette, uint32_t w, uint32_t h) {
    uint32_t mx, my, mz;
    MortonMasks(w, h, 1, mx, my, mz);
    mx &= ~7u;
    my &= ~7u;
    for (uint32_t y = 0, sy = 0; y < h; y += 2, sy = (sy - my) & my) {
        for (uint32_t x = 0, sx = 0; x < w; x += 4, sx = (sx - mx) & mx) {
            const uint8_t* p = src + (sx | sy);
            const uint32_t top[] = {palette[p[0]], palette[p[1]], palette[p[4]], palette[p[5]]};
            const uint32_t bottom[] = {palette[p[2]], palette[p[3]], palette[p[6]], palette[p[7]]};
            std::memcpy(dst + x * 4, top, sizeof(top));
            std::memcpy(dst + (x + w) * 4, bottom, sizeof(bottom));
        }
        dst += w * 8;
    }
}
} // namespace gpu::dk
