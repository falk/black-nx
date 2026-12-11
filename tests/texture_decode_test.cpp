// Link with the SDK's runtime/gpu/texture.cpp using -ffunction-sections -Wl,--gc-sections.
#include "texture_upload.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace gpu;
int main() {
    std::mt19937 rng(597);
    uint32_t palette[256];
    for (auto& c : palette) c = rng();
    unsigned checked = 0;
    auto check = [&](TextureDesc d) {
        const auto& fi = Format(d.format);
        std::vector<uint8_t> guest(TotalSize(d) + 1), expected;
        for (auto& b : guest) b = uint8_t(rng());
        const uint8_t* src = guest.data() + 1;
        for (unsigned f = 0; f < (d.cube ? 6u : 1u); ++f)
            for (unsigned l = 0; l < d.levels; ++l) {
                unsigned w = std::max(1u, d.width >> l), h = std::max(1u, d.height >> l);
                unsigned pitch = 0;
                DecodeLevel(d, l, f, src, palette, expected, pitch);
                auto direct = dk::DirectLevel(d, fi, src, palette, l, f, w, h, pitch);
                if (d.format == 0x0B) {
                    if (dk::DirectLevel(d, fi, src, nullptr, l, f, w, h, pitch).pixels) std::abort();
                    if (w < 4 || h < 2 || d.depth != 1 || d.linear) {
                        if (direct.pixels) std::abort();
                        continue;
                    }
                }
                if (!direct.pixels) std::abort();
                std::vector<uint8_t> actual(expected.size());
                if (direct.palette) dk::ExpandP8(actual.data(), direct.pixels, direct.palette, w, h);
                else for (size_t y = 0; y < actual.size() / pitch; ++y)
                    std::memcpy(actual.data() + y * pitch, direct.pixels + y * direct.pitch, pitch);
                if (actual != expected) std::abort();
                ++checked;
            }
    };
    for (unsigned fmt : {0x0Bu, 0x0Cu, 0x0Eu, 0x0Fu})
        for (unsigned x = 0; x <= 10; ++x)
            for (unsigned y = 0; y <= 9; ++y) {
                TextureDesc d{};
                d.format = fmt;
                d.width = 1u << x;
                d.height = 1u << y;
                d.levels = std::max(x, y) + 1;
                d.cube = x == y && x <= 7;
                check(d);
            }
    TextureDesc d{};
    d.linear = true;
    d.format = 0x12;
    d.height = 480;
    d.width = 640;
    for (unsigned pad : {0u, 64u}) {
        d.pitch = d.width * 4 + pad;
        check(d);
    }
    const uint8_t sample[] = {42};
    d.pitch = 64;
    if (dk::DirectLevel(d, Format(d.format), sample, nullptr, 0, 0, 640, 480, 2560).pixels) std::abort();
    d.pitch = 2560;
    d.format = 0x1E;
    if (dk::DirectLevel(d, Format(d.format), sample, nullptr, 0, 0, 640, 480, 2560).pixels) std::abort();
    d.format = 0x0B;
    check(d);
    d.linear = false;
    d.width = 16;
    d.height = 8;
    d.depth = 4;
    check(d);
    d.format = 0x0C;
    check(d);
    std::printf("PASS %u texture levels against SDK decoding, including P8, DXT and padded BGRA\n", checked);
}
