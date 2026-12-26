// Link with switch/deko3d/nv2a_glsl.cpp and include the SDK runtime headers.
#include "nv2a_glsl.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

using namespace gpu;
using namespace gpu::dk;

static PixelKey Particle(bool final) {
    // The particle combiner multiplies the stage-zero texture by the diffuse colour.
    PixelKey k{};
    k.programmable = 1;
    k.count = 0x11101;
    k.tex[0].kind = kTex2D;
    k.tex_modes = 1;
    k.rgb_in[0] = 0xC8C40000;
    k.a_in[0] = 0xD8D41010;
    k.rgb_out[0] = k.a_out[0] = 0xC0;
    if (final) {
        k.final_abcd = 0x130C0300;
        k.final_efg = 0x1C80;
    }
    return k;
}

static void CheckSelection() {
    State s{};
    const auto dust = Particle(false), impact = Particle(true);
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
                    const auto plain = SelectPixelMode(s, dust, 5, 0x209, depth_bound, true);
                    const auto first = SelectPixelMode(s, dust, 8, 0x209, depth_bound, true);
                    const auto second = SelectPixelMode(s, impact, 8, 0x209, depth_bound, true);
                    const bool positive = expected == AlphaTest::PositiveEarly;
                    const bool always = flags == 0x0f && func == 0x206 && ref == 0;
                    if (plain.alpha != expected || plain.native_filter ||
                        first.alpha != (positive ? AlphaTest::ParticlePositive : expected) || first.native_filter != positive ||
                        second.alpha != (always ? AlphaTest::ParticleAlways : expected) || second.native_filter) {
                        std::fprintf(stderr, "Unexpected alpha mode for flags %02x, func %x, ref %x\n", flags, func, value);
                        std::abort();
                    }
                }
            }
        }
    }
}

static void CheckFallbacks() {
    State s{};
    s.rs[kRsZEnable] = 1;
    s.simple[kMBlendEnable >> 2] = s.simple[kMAlphaTestEnable >> 2] = 1;
    for (bool final : {false, true}) {
        auto k = Particle(final);
        s.simple[kMAlphaFunc >> 2] = final ? 0x206 : 0x204;
        const auto fallback = [&](const PixelKey& key, uint32_t regs = 0x209, bool compressed = true) {
            const auto mode = SelectPixelMode(s, key, 8, regs, true, compressed);
            if (mode.alpha != (final ? AlphaTest::Dynamic : AlphaTest::PositiveEarly)) std::abort();
            if (!compressed && mode.native_filter != !final) std::abort();
        };
        fallback(k, 0x209, false);
        fallback(k, 0x219);
        for (auto field : {&k.programmable, &k.quad, &k.count, &k.tex_modes, &k.rgb_in[0], &k.a_in[0], &k.rgb_out[0],
                           &k.a_out[0], &k.final_abcd, &k.final_efg}) {
            *field ^= 1;
            fallback(k);
            *field ^= 1;
        }
        auto& t = k.tex[0];
        for (auto field : {&t.kind, &t.rect, &t.shadow, &t.flags}) {
            *field ^= 1;
            fallback(k);
            *field ^= 1;
        }
    }
}

static void CheckShader(AlphaTest mode, bool kill) {
    PixelKey k = Particle(mode == AlphaTest::ParticleAlways);
    k.alphakill = kill;
    k.alphatest = mode != AlphaTest::Disabled;

    auto glsl = PixelGlsl(k, mode);
    std::erase_if(glsl, [](unsigned char ch) { return std::isspace(ch); });
    const auto main = glsl.find("voidmain()");
    if (main == std::string::npos) std::abort();
    const bool particle = mode == AlphaTest::ParticlePositive || mode == AlphaTest::ParticleAlways;
    const bool early = particle || mode == AlphaTest::PositiveEarly;
    if ((glsl.find("layout(early_fragment_tests)in;") < main) != early) std::abort();

    // The common preamble may contain unused helper definitions. Check calls in main.
    const auto has = [&](std::string_view text) { return glsl.find(text, main) != std::string::npos; };
    if (has("alphatest(outc.a)") != (mode == AlphaTest::Dynamic)) std::abort();
    if (mode != AlphaTest::Dynamic && (has("misc.x") || has("misc.y"))) std::abort();
    const bool positive = mode == AlphaTest::Positive || mode == AlphaTest::PositiveEarly || mode == AlphaTest::ParticlePositive;
    if (has("if(int(round(outc.a*255.0))<=0)discard;") != positive) std::abort();
    if (has("if(t0.a==0.0)discard;") != kill) std::abort();
    if ((mode == AlphaTest::Disabled || mode == AlphaTest::ParticleAlways) && !kill && has("discard")) std::abort();
    if (has("texture(tex0,tc0.xy/tc0.w)") != particle || has("bumplum[0].zw") == particle) std::abort();
    if (has("sat(t0*v0)") != particle || !has("mix(fogin.rgb,")) std::abort();
}

int main() {
    CheckSelection();
    CheckFallbacks();
    for (auto mode : {AlphaTest::Disabled, AlphaTest::Dynamic, AlphaTest::Positive, AlphaTest::PositiveEarly,
                      AlphaTest::ParticlePositive, AlphaTest::ParticleAlways}) {
        CheckShader(mode, false);
        CheckShader(mode, true);
    }
    std::puts("PASS particle alpha selection, rounded comparison, early depth and independent texture alpha kill");
}
