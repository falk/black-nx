// Link with switch/deko3d/nv2a_glsl.cpp and include the SDK runtime headers.
#include "nv2a_glsl.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

using namespace gpu;
using namespace gpu::dk;

static void CheckSelection() {
    State s{};
    for (unsigned flags = 0; flags < 128; ++flags) {
        s.simple[kMAlphaTestEnable >> 2] = flags & 1;
        const bool depth_bound = flags & 2;
        s.rs[kRsZEnable] = (flags >> 2) & 1;
        s.simple[kMBlendEnable >> 2] = (flags >> 3) & 1;
        s.simple[kMZWriteEnable >> 2] = (flags >> 4) & 1;
        s.rs[kRsStencilEnable] = (flags >> 5) & 1;
        s.simple[kMCountEnable >> 2] = (flags >> 6) & 1;
        for (unsigned func = 0x200; func <= 0x207; ++func) {
            s.simple[kMAlphaFunc >> 2] = func;
            for (unsigned ref = 0; ref < 256; ++ref) {
                auto expected = AlphaTest::Dynamic;
                if (!(flags & 1) || func == 0x207) expected = AlphaTest::Disabled;
                else if (func == 0x204 && ref == 0)
                    expected = flags == 0x0f ? AlphaTest::PositiveEarly : AlphaTest::Positive;
                for (unsigned value : {ref, 0xffffff00u | ref}) {  // only the low byte participates
                    s.simple[kMAlphaRef >> 2] = value;
                    if (SelectAlphaTest(s, depth_bound) != expected) {
                        std::fprintf(stderr, "Unexpected alpha mode for flags %02x, func %x, ref %x\n", flags, func, value);
                        std::abort();
                    }
                }
            }
        }
    }
}

static void CheckShader(AlphaTest mode, bool kill) {
    // The particle combiner multiplies the stage-zero texture by the diffuse colour.
    PixelKey k{};
    k.programmable = 1;
    k.count = 0x11101;
    k.tex[0].kind = kTex2D;
    k.tex_modes = 1;
    k.rgb_in[0] = 0xC8C40000;
    k.a_in[0] = 0xD8D41010;
    k.rgb_out[0] = k.a_out[0] = 0xC0;
    k.alphakill = kill;
    k.alphatest = mode != AlphaTest::Disabled;

    auto glsl = PixelGlsl(k, mode);
    std::erase_if(glsl, [](unsigned char ch) { return std::isspace(ch); });
    const auto main = glsl.find("voidmain()");
    if (main == std::string::npos) std::abort();
    const bool early = mode == AlphaTest::PositiveEarly;
    if ((glsl.find("layout(early_fragment_tests)in;") < main) != early) std::abort();

    // The common preamble may contain unused helper definitions. Check calls in main.
    const auto has = [&](std::string_view text) { return glsl.find(text, main) != std::string::npos; };
    if (has("alphatest(outc.a)") != (mode == AlphaTest::Dynamic)) std::abort();
    if (mode != AlphaTest::Dynamic && (has("misc.x") || has("misc.y"))) std::abort();
    if (has("if(int(round(outc.a*255.0))<=0)discard;") != (early || mode == AlphaTest::Positive)) std::abort();
    if (has("if(t0.a==0.0)discard;") != kill) std::abort();
    if (mode == AlphaTest::Disabled && !kill && has("discard")) std::abort();
}

int main() {
    CheckSelection();
    for (auto mode : {AlphaTest::Disabled, AlphaTest::Dynamic, AlphaTest::Positive, AlphaTest::PositiveEarly}) {
        CheckShader(mode, false);
        CheckShader(mode, true);
    }
    std::puts("PASS particle alpha selection, rounded comparison, early depth and independent texture alpha kill");
}
