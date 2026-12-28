#include "cpu/x86_ops.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <utility>
#include <vector>

X86_EXTERN_FUNC(sub_000A3580);
X86_EXTERN_FUNC(generated_gamma);
X86_EXTERN_FUNC(__imp__sub_001762B0);
X86_EXTERN_FUNC(baseline_gamma);

// Count calls that actually reach the original helper through the native override.
static unsigned fallbacks;
X86_FUNC(__imp__sub_000A3580) {
    ++fallbacks;
    generated_gamma(ctx, base);
}

// Omit peripheral setup and resource management. Exceptional CRT paths are unexpected.
X86_FUNC(sub_00170580) { ctx.esp += 4; }
X86_FUNC(sub_00269880) { ctx.esp += 4; }
X86_FUNC(sub_0026C4B0) { ctx.esp += 8; }
X86_FUNC(sub_0026C470) { ctx.esp += 8; }
X86_FUNC(sub_000A6E90) { std::abort(); }
X86_FUNC(sub_000A6EA7) { std::abort(); }
X86_FUNC(sub_000A70D5) { std::abort(); }

int main() {
    constexpr uint32_t device = 0x500000, object = 0x600000, resource = 0x700000;
    constexpr uint32_t stack = 0x800000, crt = 0x2D0800, ramp = 0x2D68D8;
    std::vector<uint8_t> a(1 << 24);
    uint8_t* base = a.data();
    X86_MEMF32(0x295C94) = 1.f / 255.f;
    X86_MEMF32(0x2AB1EC) = 1.2f;
    X86_MEMF32(0x2AB1E8) = 2.2f;
    X86_MEMF32(0x295C74) = 1.f;
    X86_MEM32(0x27BFF8) = device;
    X86_MEM32(device + 0x1A04) = resource;
    X86_MEM32(resource) = 100;
    X86_MEM32(resource + 4) = 0x12345678;
    auto b = a;
    const auto ranges = {std::pair{stack, 0x600u}, std::pair{crt - 0x100, 0x200u}, std::pair{resource, 8u},
                         std::pair{device, 0x2500u}, std::pair{object + 0xD200, 0x400u}, std::pair{ramp, 768u}};
    std::mt19937 rng(0xA3580);
    unsigned trial = 0;
    auto check = [&](X86Context& ctx, bool wholeRamp, unsigned expected) {
        for (auto [addr, n] : ranges) std::memcpy(b.data() + addr, base + addr, n);
        X86Context native;
        std::memcpy(&native, &ctx, sizeof ctx);
        (wholeRamp ? baseline_gamma : generated_gamma)(ctx, base);
        fallbacks = 0;
        (wholeRamp ? __imp__sub_001762B0 : sub_000A3580)(native, b.data());
        // The generated helpers pass flags between themselves in the context. Neither entry returns any, so what is
        // left there is not a result.
        native.cf = ctx.cf; native.zf = ctx.zf; native.sf = ctx.sf; native.of = ctx.of; native.pf = ctx.pf;
        bool same = !std::memcmp(&ctx, &native, sizeof ctx);
        for (auto [addr, n] : ranges) same &= !std::memcmp(base + addr, b.data() + addr, n);
        if (!same || fallbacks != expected) {
            std::fprintf(stderr, "FAIL gamma trial %u fcw %04x state match %d fallbacks %u/%u\n",
                         trial, ctx.fcw, same, fallbacks, expected);
            std::exit(1);
        }
        ++trial;
    };

    // Each precision starts cold. Only zero must reach the original on a warm ramp.
    constexpr uint16_t modes[] = {0x7F, 0x27F, 0x37F, 0x127F, 0xB7F, 0xC7F, 0x17F, 0x47F};
    for (unsigned i = 0; i < 256; ++i) {
        X86Context ctx{};
        ctx.esp = stack + 0x500;
        ctx.ecx = object;
        ctx.top = rng() % 8;
        ctx.fcw = modes[(i / 2) % 8];
        ctx.mxcsr = 0x1F80;
        for (unsigned j = 0; j < 6; ++j)
            X86_MEMF32(object + 0xD5A0 + 4 * j) = float(int(rng() % 4000) - 1000) / 100.f;
        X86_MEM32(device + 0x2478) = rng();
        X86_MEM32(crt) = i > 3 && i % 7 == 0;
        const bool cold = i == 0 || i == 2;
        check(ctx, true, cold || X86_MEM32(crt) ? 256 : 1);
    }

    // Exercise every cached value and each reason to bypass a populated slot.
    for (uint16_t mode : modes) {
        auto input = [&](unsigned i) {
            X86Context ctx{};
            ctx.eax = rng(); ctx.ebx = rng(); ctx.ecx = rng(); ctx.edx = rng();
            ctx.esi = rng(); ctx.ebp = rng(); ctx.edi = i;
            ctx.esp = stack + 0x500 + (i % 4) * 4;
            ctx.top = rng() % 8;
            ctx.fcw = mode;
            ctx.fsw = rng();
            ctx.mxcsr = rng();
            for (auto& v : ctx.st) v = double(int(rng()));
            for (auto& v : ctx.xmm) for (auto& u : v.u) u = rng();
            for (unsigned j = 0; j < 0x600; j += 4) X86_MEM32(stack + j) = rng();
            ctx.st[ctx.top] = 1.2f;
            ctx.st[(ctx.top + 1) & 7] = x87_prec(ctx, double(ctx.edi) * (1.f / 255.f));
            X86_MEM32(crt) = 0;
            X86_MEM32(ctx.esp) = 0x176375;
            return ctx;
        };
        for (unsigned i = 0; i < 256; ++i) {
            auto ctx = input(i);
            check(ctx, false, i == 0);
        }
        auto bypass = [&](auto change) {
            auto ctx = input(123);
            change(ctx);
            check(ctx, false, 1);
        };
        bypass([](auto& c) { c.st[c.top] = 1.1f; });
        bypass([](auto& c) { c.st[(c.top + 1) & 7] = 0.5; });
        bypass([](auto& c) { c.edi = 777; });
        bypass([](auto& c) { c.fcw &= ~0x20; c.fsw = 0; });
        bypass([&](auto&) { X86_MEM32(crt) = 1; });
        bypass([&](auto& c) { c.esp = crt + 20; X86_MEM32(c.esp) = 0x176375; });
        bypass([&](auto& c) { X86_MEM32(c.esp) = 0x123450; });
    }
    std::puts("PASS 256 gamma ramps and 2104 powers: cold/warm caches, eight x87 modes, fallbacks and guest state");
}
