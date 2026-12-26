#include "cpu/x86_ops.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <utility>
#include <vector>

X86_EXTERN_FUNC(sub_000D19B0);
X86_EXTERN_FUNC(generated_mesh_hits);

static unsigned fallbacks;
X86_FUNC(__imp__sub_000D19B0) {
    ++fallbacks;
    generated_mesh_hits(ctx, base);
}

namespace {
constexpr uint32_t mesh = 0x800000, records = mesh + 0x100, vertices = mesh + 0x800;
constexpr uint32_t ray = mesh + 0x1100, user = mesh + 0x1200, target = 0x123450;
constexpr uint32_t stack = 0xA00000, stackSize = 0x500, dataSize = 0x1400;
struct Snapshot {
    std::array<uint8_t, sizeof(X86Context)> cpu;
    std::array<uint8_t, stackSize> frame;
};
std::vector<Snapshot> calls;
unsigned trial, stop, mutation, count;
bool reference;

void compare(const char* label, const void* a, const void* b, unsigned size, uint32_t address = 0) {
    if (!std::memcmp(a, b, size)) return;
    auto* x = static_cast<const uint8_t*>(a);
    auto* y = static_cast<const uint8_t*>(b);
    const auto i = std::mismatch(x, x + size, y).first - x;
    std::fprintf(stderr, "FAIL mesh trial %u callback %u %s at %08x: %02x/%02x\n",
                 trial, count, label, address + unsigned(i), x[i], y[i]);
    std::exit(1);
}

void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL trial %u callback %u %s\n", trial, count, message);
        std::exit(1);
    }
}

void constants(uint8_t* base) {
    // USA default.xbe vertex scales, intersection tolerances and normalization.
    X86_MEMF32(0x295D80) = 65536;
    X86_MEMF32(0x295D84) = 500;
    X86_MEMF32(0x295D8C) = 1000;
    X86_MEMF32(0x28B534) = 1e-8f;
    X86_MEMF32(0x295C74) = 1.0f;
    X86_MEMF32(0x295C88) = -1e-5f;
    X86_MEMF32(0x295E90) = 1.00001f;
    X86_MEMF32(0x2881C8) = 1.0f;
}

// Square at z=500. First half covers x+y <= 500, second covers x+y >= 500.
void square(uint8_t* base, uint32_t stride, uint32_t n, unsigned mode, bool quads) {
    for (uint32_t i = 0; i < 4; ++i) {
        X86_MEM16(vertices + i * 6) = i & 1 ? 32768 : 0;
        X86_MEM16(vertices + i * 6 + 2) = i & 2 ? 32768 : 0;
        X86_MEM16(vertices + i * 6 + 4) = 32768;
    }
    for (unsigned j = 0; j < n; ++j) {
        uint32_t p = records + stride * j;
        X86_MEM8(p) = 0;
        X86_MEM8(p + 1) = 1;
        X86_MEM8(p + 2) = 2;
        X86_MEM8(p + 3) = quads ? 3 : 255;
    }
    const float xy[] = {125, 375, 250, -50, 0};
    for (unsigned k = 0; k < 2; ++k) {
        X86_MEMF32(ray + k * 16) = X86_MEMF32(ray + k * 16 + 4) = xy[mode];
        X86_MEMF32(ray + k * 16 + 8) = k ? 0 : 1000;
        X86_MEMF32(ray + k * 16 + 12) = 0;
    }
}
} // namespace

void x86_icall(X86Context& ctx, uint8_t* base, uint32_t fn) {
    ctx.last_icall = fn;
    ++count;
    // Snapshot the complete callback entry context, including the hit record,
    // saved return addresses and scratch left by the preceding iterations.
    if (reference) {
        calls.emplace_back();
        std::memcpy(calls.back().cpu.data(), &ctx, sizeof ctx);
        std::memcpy(calls.back().frame.data(), base + stack, stackSize);
    } else {
        require(count <= calls.size(), "extra callback");
        const auto& expected = calls[count - 1];
        compare("callback registers", expected.cpu.data(), &ctx, sizeof ctx);
        compare("callback stack", expected.frame.data(), base + stack, stackSize, stack);
    }
    uint32_t hit = X86_MEM32(ctx.esp + 4), arg = X86_MEM32(ctx.esp + 8);
    require(fn == target || fn == target + 4, "callback target");
    require(X86_MEM32(ctx.esp) == 0xD1BA0 && ctx.esp + 0x3c == hit && hit == ctx.edx, "hit pointer / return PC");
    require(arg == ctx.ecx && (arg == user || arg == user + 4), "user argument");
    require(X86_MEM32(hit + 0x60) == ctx.ebx && !X86_MEM32(hit + 0x64), "record metadata");
    // All callback effects are deterministic and visible to the next iteration.
    X86_MEM32(arg) += X86_MEM32(hit) ^ ctx.ebx;
    if (mutation == 1) {
        X86_MEM32(hit + 0x40) ^= 0x80000000;  // corner shared by a quad's two halves
        X86_MEM32(hit + 0x20) ^= 0x00800000;
        X86_MEM32(hit + 0x50) ^= 0x12345678;
    } else if (mutation == 2) {
        X86_MEM8(ctx.ebx + 3) = count & 1 ? 255 : 3;
        X86_MEM16(vertices + 4) ^= 0x4000;
        X86_MEMF32(ray) += 31.25f;
        X86_MEM8(mesh + 13) = 8; // the original saves the stride at function entry
    } else if (mutation == 3) {
        X86_MEM32(ctx.ebp + 0x14) ^= 4;
        X86_MEM32(ctx.ebp + 0x10) ^= 4;
        X86_MEM32(ctx.esp - 8) = 0x7FC41357; // decoder's unwritten W slot
    } else if (mutation == 4) {
        X86_MEM8(mesh + 10) ^= 1;
        X86_MEM32(mesh + 4) ^= 6;
        X86_MEM32(ctx.esp - 8) = 0x80000001;
    }
    ctx.eax = 0xbaadf000u | (count == stop ? 0 : (count & 1 ? 0x80 : 1));
    ctx.ecx = 0x23456789u ^ count;
    ctx.edx = 0xa5a5a5a5u ^ count;
    for (auto& xmm : ctx.xmm)
        for (auto& u : xmm.u) u ^= 0x5a5a5a5au ^ count;
    ctx.esp += 4;
}

int main() {
    std::vector<uint8_t> a(1 << 24), b(a.size());
    std::mt19937 rng(0xD19B0);
    uint64_t callbacks = 0;
    unsigned aborted = 0, completed = 0, missed = 0, modified = 0;
    constants(a.data());
    constants(b.data());
    for (trial = 0; trial < 12000; ++trial) {
        uint8_t* base = a.data();
        uint32_t e = stack + 0x400 + 4 * (trial % 4), s = ((e - 4) & ~15u) - 0xF0;
        for (auto [addr, n] : {std::pair{stack, stackSize}, std::pair{mesh, dataSize}})
            for (unsigned j = 0; j < n; j += 4) X86_MEM32(addr + j) = rng();
        unsigned n = rng() % 25, stride = trial % 37 == 0 ? rng() % 4 : 4 + rng() % 5;
        bool structured = trial % 3 && stride >= 4, quads = (trial % 4 != 0);
        unsigned mode = rng() % 5;
        X86_MEM32(mesh) = records;
        X86_MEM32(mesh + 4) = vertices;
        X86_MEM8(mesh + 10) = X86_MEM8(mesh + 11) = X86_MEM8(mesh + 12) = 0;
        X86_MEM8(mesh + 13) = stride;
        X86_MEM8(mesh + 14) = n;
        if (structured) square(base, stride, n, mode, quads);
        else {
            for (unsigned k = 0; k < 8; ++k)
                X86_MEMF32(ray + k * 4) = k % 4 == 3 ? 0 : float(int(rng() % 2400) - 1200);
            if (trial % 9 == 0)
                for (unsigned k = 0; k < 8; ++k) X86_MEM32(ray + k * 4) = rng();
            if (trial % 12 == 0)
                for (unsigned k = 10; k < 13; ++k) X86_MEM8(mesh + k) = rng();
        }
        // Overlapping inputs must use the generated path.
        if (trial % 31 == 0) {
            X86_MEM32(mesh) = s - 0x100;
            std::memcpy(base + s - 0x100, base + records, 0x90);
        }
        uint32_t query = trial % 29 == 0 ? s - 0x90 : ray;
        if (query != ray) std::memcpy(base + query, base + ray, 32);
        uint32_t object = trial % 23 == 0 ? s - 0xb0 : mesh;
        if (object != mesh) std::memcpy(base + object, base + mesh, 16);
        X86_MEM32(e + 4) = query;
        X86_MEM32(e + 8) = object;
        X86_MEM32(e + 12) = target;
        X86_MEM32(e + 16) = user;
        stop = trial % 7;
        mutation = trial % 5;
        X86Context x{};
        x.eax = rng(); x.ecx = rng(); x.edx = rng(); x.ebx = rng();
        x.esp = e; x.ebp = rng(); x.esi = rng(); x.edi = rng();
        x.fcw = 0x37f; x.mxcsr = 0x1f80; x.last_icall = rng();
        x.cf = trial & 1; x.zf = (trial >> 1) & 1; x.sf = (trial >> 2) & 1;
        x.of = (trial >> 3) & 1; x.pf = (trial >> 4) & 1;
        for (auto& xmm : x.xmm) for (auto& u : xmm.u) u = rng();
        X86Context y;
        std::memcpy(&y, &x, sizeof x);
        std::memcpy(b.data() + mesh, base + mesh, dataSize);
        std::memcpy(b.data() + stack, base + stack, stackSize);
        count = 0;
        reference = true;
        calls.clear();
        generated_mesh_hits(x, base);
        require(x.eax == unsigned(count && count != stop), "reference return value");
        if (structured && !mutation && trial % 31 && trial % 29 && trial % 23) {
            // The diagonal belongs to both halves. A triangle lacks the second half.
            unsigned hits = n;
            if (mode == 3 || (mode == 1 && !quads)) hits = 0;
            if (mode == 2 && quads) hits *= 2;
            require(count == (stop ? std::min(hits, stop) : hits), "fixture hit count");
        }
        count = 0;
        reference = false;
        sub_000D19B0(y, b.data());
        require(count == calls.size(), "missing callback");
        compare("final registers", &x, &y, sizeof x);
        compare("final stack", base + stack, b.data() + stack, stackSize, stack);
        compare("mesh, ray, callback data", base + mesh, b.data() + mesh, dataSize, mesh);
        callbacks += count;
        aborted += count && count == stop;
        completed += count && count != stop;
        missed += !count;
        modified += count && mutation;
    }
    require(aborted && completed && missed && modified && callbacks > 10000, "insufficient callback coverage");
    require(fallbacks && fallbacks < trial, "expected both native and overlapping queries");
    std::printf("PASS %u mesh queries, %llu callbacks, %u fallbacks: hit order, early exits, edits, registers and stack\n",
                trial, (unsigned long long)callbacks, fallbacks);
}
