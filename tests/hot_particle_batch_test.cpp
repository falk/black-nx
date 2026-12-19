// Compare full particle batches, including builder dispatch and outgoing draw
// arguments, against the generated loop. The GPU submission is the only stub.
#include "cpu/x86_ops.h"
#include <array>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <random>
#include <vector>
X86_EXTERN_FUNC(sub_0015B380);
X86_EXTERN_FUNC(__imp__sub_0015B380);
X86_EXTERN_FUNC(sub_0015D320);
X86_EXTERN_FUNC(__imp__sub_0015D320);
X86_EXTERN_FUNC(sub_0015BF30);
X86_EXTERN_FUNC(__imp__sub_0015BF30);
X86_EXTERN_FUNC(__imp__sub_00011DD0);
X86Func* const* x86_icall_table = nullptr;
uint32_t x86_icall_lo = 0, x86_icall_count = 0;
static bool reference;
static std::vector<std::array<uint32_t, 4>> draws;
void x86_icall(X86Context& ctx, uint8_t* base, uint32_t target) {
    ctx.last_icall = target;
    if (target == 0x15D320) (reference ? __imp__sub_0015D320 : sub_0015D320)(ctx, base);
    else if (target == 0x15BF30) (reference ? __imp__sub_0015BF30 : sub_0015BF30)(ctx, base);
    else std::abort();
}
X86_FUNC(sub_00011DD0) { __imp__sub_00011DD0(ctx, base); }
X86_FUNC(sub_0002AC00) {
    draws.push_back({X86_MEM32(ctx.esp + 4), X86_MEM32(ctx.esp + 8),
                     X86_MEM32(ctx.esp + 12), X86_MEM32(ctx.esp + 16)});
    ctx.esp += 4; // return; caller pops the four draw arguments
}

// Most batches use zero lighting. Exercise all four corner colours, the
// unwritten w lane, odd stack alignments and overlapping inputs separately.
static bool CheckRotatingQuad(std::vector<uint8_t>& a, std::vector<uint8_t>& b) {
    std::mt19937 rng(0x15BF30);
    uint8_t* base = a.data();
    X86_MEMF32(0x295C74) = 1;
    X86_MEMF32(0x295CB4) = 255;
    for (unsigned t = 0; t < 10000; ++t) {
        const uint32_t e = 0xA00200 + 4 * (t % 4), s = ((e - 4) & ~15u) - 0xE0;
        const uint32_t index = rng() % 64, out = 0x53CAE0 + index * 32;
        auto value = [&]() -> uint32_t {
            if (t % 3 == 0) return rng();
            return x86_u(float(int(rng() % 2048) - 1024) / 512);
        };
        for (unsigned i = 0; i < 0x200; i += 4) X86_MEM32(0x800000 + i) = value();
        for (unsigned i = e - 0x100; i < e + 32; i += 4) X86_MEM32(i) = rng();
        for (unsigned i = 0; i < 0x80; i += 4) X86_MEM32(out + i) = rng();
        X86_MEM32(0x2F81B0) = t % 7 ? value() : 0;
        if (t % 7 == 0) X86_MEMF32(0x80011C) = -0.0f;
        X86_MEM32(e + 4) = t % 43 == 0 ? s : 0x800000;
        X86_MEM32(e + 8) = t % 41 == 0 ? out : 0x800100;
        X86_MEM32(e + 12) = index;
        X86_MEM32(e + 16) = value();
        X86_MEM32(e + 20) = t % 37 == 0 ? s + 0x20 : 0x800140;
        X86_MEM32(e + 24) = t % 31 == 0 ? out : 0x800150;
        X86_MEM32(e + 28) = t % 29 == 0 ? s + 0xA0 : 0x800160;
        for (auto [lo, n] : {std::pair{0x295C74u, 0x44u}, std::pair{0x2F81B0u, 4u}, std::pair{out, 0x80u},
                             std::pair{0x800000u, 0x200u}, std::pair{e - 0x100, 0x120u}})
            std::memcpy(b.data() + lo, base + lo, n);
        X86Context x{};
        x.esp = e; x.ebp = rng(); x.edi = rng(); x.esi = rng(); x.ebx = rng();
        x.top = t & 7; x.fsw = 0x400; x.fcw = 0x37F; x.mxcsr = 0x1F80;
        for (auto& reg : x.xmm) for (auto& lane : reg.u) lane = rng();
        X86Context y = x;
        sub_0015BF30(x, base);
        __imp__sub_0015BF30(y, b.data());
        if (std::memcmp(&x, &y, offsetof(X86Context, cf)) || std::memcmp(x.xmm, y.xmm, sizeof x.xmm) ||
            x.top != y.top || x.fsw != y.fsw || std::memcmp(x.st, y.st, sizeof x.st) ||
            std::memcmp(base + e - 0x100, b.data() + e - 0x100, 0x120) ||
            std::memcmp(base + out, b.data() + out, 0x80)) {
            std::printf("FAIL rotating quad trial %u\n", t);
            return false;
        }
    }
    puts("PASS 10000 rotating quads including raw float bits, scratch and aliases");
    return true;
}

int main(int argc, char**) {
    constexpr uint32_t e = 0xA00200, batch = 0x800000, emitter = 0x800100, view = 0x800400, parts = 0x801000;
    std::vector<uint8_t> a(1 << 24), b(a.size());
    if (!CheckRotatingQuad(a, b)) return 1;
    std::mt19937 rng(93817);
    uint64_t built = 0;
    unsigned boundary = 0;
    for (unsigned t = 0; t < 2000; ++t) {
        uint8_t* base = a.data();
        std::memset(base + 0x800000, 0, 0x4000);
        for (unsigned j = e - 0x600; j < e + 0x100; j += 4) X86_MEM32(j) = rng();
        X86_MEM32(e + 4) = batch; X86_MEM32(e + 8) = emitter; X86_MEM32(e + 12) = view;
        const unsigned count = t % 65;
        X86_MEM32(batch + 8) = count; X86_MEM32(batch + 12) = parts;
        X86_MEM32(emitter + 0x64) = t & 1;
        X86_MEM32(0x289DF0) = 0x15D320; X86_MEM32(0x289DF4) = 0x15BF30;
        X86_MEMF32(0x295C74) = 1; X86_MEMF32(0x295CB4) = 255; X86_MEMF32(0x2F81B0) = 0;
        X86_MEMF32(emitter + 0x70) = 10; X86_MEMF32(emitter + 0x74) = .5f;
        X86_MEMF32(emitter + 0x7C) = 1; X86_MEMF32(emitter + 0x84) = 1;
        X86_MEMF32(emitter + 0xA4) = .5f; X86_MEMF32(emitter + 0xA8) = .6f; X86_MEMF32(emitter + 0xAC) = .7f;
        for (unsigned k = 0; k < 3; ++k)
            for (unsigned l = 0; l < 4; ++l) X86_MEMF32(emitter + k * 16 + l * 4) = .25f * (k + 1);
        X86_MEMF32(view + 0x44) = 100; X86_MEMF32(view + 0x48) = .5f; X86_MEMF32(view + 0x4C) = 1.f / 98;
        X86_MEMF32(view + 0x50) = 2; X86_MEMF32(view + 0x54) = 2;
        X86_MEMF32(view + 0x60) = 1; X86_MEMF32(view + 0x64) = 1;
        X86_MEMF32(view + 0x68) = 10; X86_MEMF32(view + 0x6C) = 10;
        X86_MEMF32(view + 0x140) = 1 + float(t % 8);
        for (unsigned l = 0; l < 4; ++l) {
            X86_MEMF32(view + 0x80 + l * 4) = 1;
            X86_MEMF32(view + 0xF0 + l * 20) = 1;
        }
        // Mix visible particles with side, size and alpha rejections in
        // the same batch, including cases where the last one is rejected.
        const bool varied = (t & 2) == 0;
        if (varied) {
            X86_MEMF32(emitter + 0x78) = -.01f;
            X86_MEMF32(emitter + 0x80) = .1f;
            X86_MEMF32(emitter + 0x88) = .5f;
            X86_MEMF32(emitter + 0xD0) = .1f;
            X86_MEMF32(view + 0x68) = .15f; X86_MEMF32(view + 0x6C) = .2f;
            X86_MEMF32(view + 0x70) = .02f;
            X86_MEMF32(view + 0x94) = 2.5f;
            for (unsigned j = 0; j < 0x40; j += 4)
                X86_MEMF32(view + j) = float(int(rng() % 256) - 128) / 128;
        }
        const uint32_t s = ((e - 4) & ~15u) - 0x120;
        X86_MEMF32(s + 0x18) = 2;
        for (unsigned i = 0; i < count; ++i) {
            const uint32_t p = parts + i * 48;
            X86_MEMF32(p) = float(int(rng() % 64) - 32) / 64;
            X86_MEMF32(p + 4) = float(int(rng() % 64) - 32) / 64;
            X86_MEMF32(p + 8) = (t % 7 == 0 && i % 3 == 0) ? 200 : 2;
            X86_MEMF32(p + 12) = float(i % 4);
            X86_MEMF32(p + 0x1C) = .1f;
            X86_MEMF32(p + 0x20) = .75f; X86_MEMF32(p + 0x24) = .1f;
            X86_MEMF32(p + 0x28) = .5f; X86_MEMF32(p + 0x2C) = 1;
            // A single particle leaves the rejected plane's XMM values visible.
            // Use different X/Y margins and include ties at opposite corners.
            if (!varied && count == 1) {
                constexpr float edges[][2] = {{-2, 0}, {0, -1}, {4, 0}, {0, 3}, {-2, -1}, {4, 3}};
                const auto& xy = edges[boundary++ % std::size(edges)];
                X86_MEMF32(view + 0x64) = .5f;
                X86_MEMF32(p) = xy[0];
                X86_MEMF32(p + 4) = xy[1];
                X86_MEMF32(p + 8) = 2;
            }
            if (varied) {
                X86_MEMF32(p + 0x10) = float(int(rng() % 32) - 16) / 8;
                X86_MEMF32(p + 0x14) = float(int(rng() % 32) - 16) / 8;
                X86_MEMF32(p + 0x28) = float(rng() % 12) / 8;
                X86_MEMF32(p + 0x2C) = float(rng() % 8) / 8;
            }
        }
        for (auto [lo, n] : {std::pair{0x289DF0u, 8u}, std::pair{0x295C74u, 0x44u}, std::pair{0x2F81B0u, 4u},
                            std::pair{0x53CAE0u, 0x8000u}, std::pair{0x800000u, 0x4000u}, std::pair{e - 0x600, 0x700u}})
            std::memcpy(b.data() + lo, a.data() + lo, n);
        X86Context x{}; x.esp = e; x.fcw = 0x37F; x.mxcsr = 0x1F80;
        for (auto& reg : x.xmm) for (auto& lane : reg.u) lane = rng();
        X86Context y = x;
        reference = false; draws.clear(); sub_0015B380(x, a.data()); const auto mine = draws;
        reference = true; draws.clear(); __imp__sub_0015B380(y, b.data());
        bool same = !std::memcmp(&x, &y, offsetof(X86Context, cf)) && !std::memcmp(x.xmm, y.xmm, sizeof x.xmm) &&
                    x.top == y.top && x.fsw == y.fsw && !std::memcmp(x.st, y.st, sizeof x.st) && mine == draws;
        same &= !std::memcmp(a.data() + e - 0x600, b.data() + e - 0x600, 0x700);
        same &= !std::memcmp(a.data() + 0x53CAE0, b.data() + 0x53CAE0, 0x8000);
        if (!same) {
            std::printf("FAIL batch trial %u, draws %zu/%zu\n", t, mine.size(), draws.size());
            for (unsigned i = 0; i < sizeof x / 4; ++i)
                if (std::memcmp((char*)&x + i*4, (char*)&y + i*4, 4))
                    std::printf("ctx[%u] %08X/%08X\n", i, ((uint32_t*)&x)[i], ((uint32_t*)&y)[i]);
            for (unsigned i = e - 0x600; i < e + 0x100; i += 4)
                if (std::memcmp(a.data()+i, b.data()+i, 4))
                    std::printf("scratch[%08X] %08X/%08X\n", i, *(uint32_t*)(a.data()+i), *(uint32_t*)(b.data()+i));
            for (const auto& d : mine) std::printf("native draw %X %X %X %X\n", d[0],d[1],d[2],d[3]);
            for (const auto& d : draws) std::printf("original draw %X %X %X %X\n", d[0],d[1],d[2],d[3]);
            return 1;
        }
        for (const auto& d : draws) built += d[1] / 4;
    }
    if (built < 1000) { puts("FAIL insufficient builder coverage"); return 1; }
    std::printf("PASS 2000 particle batches, %llu built particles: registers, x87, scratch, vertices and draw arguments\n", (unsigned long long)built);
    if (argc > 1) {
        double ns[2][5];
        for (unsigned r = 0; r < 5; ++r) for (unsigned step = 0; step < 2; ++step) {
            const unsigned which = step ^ (r & 1);
            reference = !which;
            X86Context ctx{}; ctx.fcw = 0x37f; ctx.mxcsr = 0x1f80;
            auto start = std::chrono::steady_clock::now();
            for (unsigned i = 0; i < 2000; ++i) {
                ctx.esp = e;
                draws.clear();
                (which ? sub_0015B380 : __imp__sub_0015B380)(ctx, a.data());
            }
            ns[which][r] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 2000;
        }
        std::sort(ns[0], ns[0] + 5); std::sort(ns[1], ns[1] + 5);
        std::printf("BENCH particle batch original %.2f native %.2f ns/batch (host/qemu only)\n", ns[0][2], ns[1][2]);
    }

}
