#include "cpu/x86_ops.h"
#include <atomic>
#include <bit>
X86_EXTERN_FUNC(__imp__sub_000A3580);

// 0x176370 computes pow(i * float(1/255), float(1.2)) on every gamma update.
// Memoize only the strictly positive, normal, masked-precision case. The power
// helper forces round-to-nearest and uses single precision iff PC = 00.
X86_FUNC(sub_000A3580) {
    const uint32_t i = ctx.edi, e = ctx.esp, top = ctx.top & 7, next = (top + 1) & 7;
    const uint16_t cw = ctx.fcw;
    const double x = ctx.st[next], y = ctx.st[top];
    if (X86_MEM32(e) != 0x176375 || i == 0 || i > 255 || !(cw & 0x20) || y != 1.2f ||
        x != x87_precw(cw, double(i) * double(1.0f / 255.0f)) ||
        e < 36 || (e > 0x2d0800 && e - 36 < 0x2d0804) || X86_MEM32(0x2d0800)) {
        __imp__sub_000A3580(ctx, base);
        return;
    }
    static std::atomic<uint64_t> powers[2][256]{};
    auto& slot = powers[(cw & 0x300) != 0][i];
    const uint64_t bits = slot.load(std::memory_order_relaxed);
    if (!bits) {
        __imp__sub_000A3580(ctx, base);
        slot.store(std::bit_cast<uint64_t>(ctx.st[next]), std::memory_order_relaxed);
        return;
    }

    // 0xa6ef9 installs a temporary control word in the high half of
    // the saved slot except for 0x27f, which skips that call.
    ctx.edx = ((cw == 0x27f ? 0x3ff3u : (cw & 0x300u) | 0x7fu) << 16) | cw;
    ctx.eax = (uint32_t(bits >> 32) & 0x7ff00000u) | (cw == 0x27f ? cw : 0x20);
    ctx.ecx = 0x29c38c;
    X86_MEMF64(e - 20) = x;
    X86_MEMF64(e - 12) = y;
    X86_MEM32(e - 24) = 0xa3597;
    X86_MEM32(e - 28) = ctx.edx;
    X86_MEM64(e - 36) = bits;
    ctx.st[(top + 7) & 7] = 1.0;
    ctx.st[top] = ctx.st[next] = std::bit_cast<double>(bits);
    ctx.top = next;
    ctx.esp = e + 4;
}
