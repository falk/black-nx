// Included after the capture methods extracted from render_thread.cpp.
#include <span>

// Also support --source builds that clear the vector after each batch.
static void ResetBytes(auto& b) {
    if constexpr (requires { b.used; }) b.used = 0;
    else b.bytes.clear();
}
static std::span<const uint8_t> Payload(const auto& b) {
    if constexpr (requires { b.used; }) {
        if (b.used > b.bytes.size()) std::abort();
        return {b.bytes.data(), b.used};
    } else return b.bytes;
}

// Keep a full scan alongside the production path. A clear must leave
// fixed-function changes pending until the next draw that uses them.
static void CheckDraws() {
    HeaderCapture fast, full;
    full.mask_ = false;
    State& draw = g_state;
    draw.vs = std::make_shared<VertexShader>();
    draw.vs->program.resize(4);
    draw.rt.header = 0x180000;
    draw.zs.header = 0x180020;
    draw.streams[0] = {0x180040, 32};
    draw.textures[0] = 0x180060;
    std::mt19937 rng(28016);
    for (unsigned i = 0; i < 4096; ++i) {
        const bool drawing = i % 11 != 0;
        draw.vs_handle = (i / 6) & 1;
        if (i % 71 == 0) draw.ps = std::make_shared<PixelShader>();
        if (i % 3 == 0) {
            const unsigned reg = rng() % draw.vsc.size();
            draw.vsc[reg][0] += 1;
            d3d::DirtyVsc(reg, 1);
        }
        if (i % 5 == 0) {
            auto& field = draw.tss[rng() % 4][rng() % 32];
            field ^= 1;
            d3d::DirtyBytes(d3d::g_rs_dirty, draw.rs.data(), &field, sizeof(field));
        }
        if (i % 7 == 0) draw.textures[1] = 0x180080 + (rng() % 64) * 32;
        if (i % 13 == 0) guest[draw.textures[0] + 4] ^= 1;
        if (i % 17 == 0) draw.streams[15].vb ^= 0x1800A0;
        if (i % 23 == 0) draw.palettes[2] ^= 0x1800C0;
        const uint32_t data = 0x8000;
        WriteFloat(data, float(i % 255) / 255);
        const uint32_t transform[] = {6, data}, pixel[] = {i % 16, data, 1}, scissors[] = {8, 0, data};
        if (i % 29 == 0) D3DDevice_SetTransform(transform);
        if (i % 31 == 0) D3DDevice_SetPixelShaderConstant(pixel);
        if (i % 37 == 0) {
            draw.viewport.w += 1;
            UpdateViewportConstants();
        }
        if (i % 41 == 0) D3DDevice_SetScissors(scissors);
        if (i % 43 == 0) SetSimple(kMAlphaTestEnable, i & 1);
        if (i % 47 == 0) D3DDevice_SetMaterial(&data);
        for (auto* capture : {&fast, &full}) {
            auto& b = capture->batch;
            b.id = 1 + i / 32;
            ResetBytes(b); b.cmds.clear(); b.vs.clear(); b.ps.clear();
            capture->SendState(draw, drawing);
        }
        const auto& a = fast.batch;
        const auto& b = full.batch;
        if (!std::ranges::equal(Payload(a), Payload(b)) || a.vs != b.vs || a.ps != b.ps || a.cmds.size() != b.cmds.size() ||
            fast.header_copies_ != full.header_copies_ || fast.ring_pos_ != full.ring_pos_) std::abort();
        if (!a.cmds.empty()) {
            const auto& x = a.cmds.front();
            const auto& y = b.cmds.front();
            if (x.op != y.op || x.vs != y.vs || x.ps != y.ps || x.data != y.data || x.size != y.size)
                std::abort();
        }
    }
    // Deliberately omit the change flags. Check mode must still send missed
    // writes, including the last partial piece and deferred fixed state.
    fast.check_ = true;
    draw.vs_handle = 0;
    fast.SendState(draw, true);
    if (fast.check_bad_) std::abort();
    draw.tss[3][31] ^= 1;
    draw.simple[kMAlphaTestEnable >> 2] ^= 1;
    draw.transforms[2][0] += 1;
    draw.index_data ^= 4;
    draw.light_enable ^= 1;
    fast.SendState(draw, false);
    if (fast.check_bad_ != 2 || fast.sent_.simple != draw.simple || fast.sent_.tss != draw.tss ||
        fast.sent_.index_data != draw.index_data || fast.sent_.light_enable != draw.light_enable ||
        fast.sent_.transforms[2] == draw.transforms[2]) std::abort();
    fast.SendState(draw, true);
    if (fast.check_bad_ != 3 || fast.sent_.transforms[2] != draw.transforms[2]) std::abort();
    g_state = {};
    std::puts("PASS 4096 draw and clear captures against full scans, including shader and resource changes");
}

int main() {
    CheckDraws();
    {
        Target color{{5}}, depth{{5}};
        if (!TargetReady(nullptr, nullptr, 5) || !TargetReady(&color, &color, 5) ||
            TargetReady(&color, &depth, 5) || TargetReady(&color, nullptr, 5) ||
            TargetReady(nullptr, &depth, 5) || TargetReady(&color, &color, 6)) std::abort();
        uint64_t frames[kFrames + 1]{};
        if (LatestReadback(frames, 0, 0) != -1) std::abort();
        frames[0] = 1;
        if (LatestReadback(frames, 0, 1) != -1 || LatestReadback(frames, 1, kFrames + 1) != 0 ||
            LatestReadback(frames, 1, kFrames + 2) != -1) std::abort();
        frames[0] = 10;
        frames[1] = 8;
        frames[2] = 9;
        if (LatestReadback(frames, 9, 10) != 2 || LatestReadback(frames, 10, 11) != 0 ||
            LatestReadback(frames, 10, 13) != -1) std::abort();
        std::puts("PASS target changes, feedback barriers and completed readback age across ring wrap");
    }
    for (unsigned flags = 0; flags < 256; ++flags)
        if (ClearColorMask(flags) != flags / 16) std::abort();
    TextureDesc tex{};
    tex.format = 0x0B;
    if (CanAliasTarget(tex)) std::abort();
    tex.format = 0x06;
    if (!CanAliasTarget(tex)) std::abort();
    tex.cube = true;
    if (CanAliasTarget(tex)) std::abort();
    tex.cube = false;
    tex.depth = 2;
    if (CanAliasTarget(tex)) std::abort();
    std::puts("PASS clear channel masks and P8, 2D, cube and volume target eligibility");
    {
        using namespace immediate;
        constexpr uint32_t vertex[] = {0x4194c, 0xff804000, 0x818c8, 0x3f800000, 0, 0x101a00,
                                       0, 0x3f800000, 0, 0x3f800000};
        constexpr float expected[] = {0, 1, 0, 1, 0, 64 / 255.f, 128 / 255.f, 1, 1, 0, 0, 1};
        for (unsigned i = 0; i < 4; ++i) std::memcpy(HostPtr(i * 40), vertex, sizeof(vertex));
        for (unsigned end = 0; end <= 160; end += 4) {
            g_im_packed.clear();
            g_im_mask = g_im_count = 0;
            if (PackQuadRun(0, end) != end / 40 * 40 || g_im_count != end / 40 ||
                g_im_packed.size() != g_im_count * 12) std::abort();
            for (unsigned i = 0; i < g_im_count; ++i)
                if (std::memcmp(g_im_packed.data() + i * 12, expected, sizeof(expected))) std::abort();
        }
        if (g_im_mask != 0x209 || std::memcmp(g_im_attr, expected, 16) ||
            std::memcmp(g_im_attr + 12, expected + 4, 16) || std::memcmp(g_im_attr + 36, expected + 8, 16))
            std::abort();
        W32(8, 0x400818c8);
        if (PackQuadRun(0, 160) || g_im_count != 4) std::abort();
        std::puts("PASS quad runs, truncated packets, final attributes and nonincrementing fallback");

        // Append a run that exercises every byte value in each channel, in different orders.
        constexpr uint32_t start = 0x4000, end = start + 256 * sizeof(vertex);
        for (unsigned i = 0; i < 256; ++i) {
            uint32_t p = start + i * sizeof(vertex);
            std::memcpy(HostPtr(p), vertex, sizeof(vertex));
            W32(p + 4, (i * 0x01010101u) ^ 0xff804000u);
        }
        if (PackQuadRun(start, end) != end || g_im_count != 260 || g_im_packed.size() != 260 * 12) std::abort();
        for (unsigned i = 0; i < 4; ++i)
            if (std::memcmp(g_im_packed.data() + i * 12, expected, sizeof(expected))) std::abort();
        for (unsigned i = 0; i < 256; ++i) {
            const float rgba[] = {i / 255.f, (i ^ 64) / 255.f, (i ^ 128) / 255.f, (i ^ 255) / 255.f};
            if (std::memcmp(g_im_packed.data() + (4 + i) * 12 + 4, rgba, sizeof(rgba))) std::abort();
            if (i == 255 && std::memcmp(g_im_attr + 12, rgba, sizeof(rgba))) std::abort();
        }
        std::puts("PASS quad append and all 256 colour values per channel");
    }
    {
        DekoBackend resolution;
        auto frames = [&](unsigned count, double ms) {
            for (unsigned i = 0; i < count; ++i) resolution.DynamicResolution(ms);
            return resolution.dyn_;
        };
        // The grey Lite's four combat downshifts were triggered by these window averages.
        for (double ms : {15.16, 15.18, 15.15, 15.30, 15.75})
            if (frames(15, ms) != 1) std::abort();
        if (frames(14, 16) != 1 || frames(1, 16) != 62 / 64.f) std::abort();
        if (frames(15, 14.25) != 62 / 64.f || frames(15, 14) != 1) std::abort();

        // An isolated spike is harmless. A burst straddling a window boundary
        // must only trigger one reduction, on its fourth over-budget sample.
        frames(11, 12);
        frames(1, 20);
        if (frames(3, 12) != 1) std::abort();
        frames(12, 15.5);
        if (frames(3, 18) != 1 || frames(1, 18) != .875f) std::abort();
        if (frames(4, 24) != .75f || frames(60, 24) != .75f) std::abort();
        if (frames(15, 12) != .8125f || frames(45, 12) != 1) std::abort();
        resolution.dyn_target_ = 0;
        if (frames(60, 30) != 1) std::abort();
        std::puts("PASS resolution stability, sustained load, burst across windows, recovery and fixed mode");
    }
    State glow_state{};
    PixelKey glow_key{};
    TextureDesc glow_texture{};
    glow_state.simple[kMBlendEnable >> 2] = 1;
    glow_state.simple[kMSrcBlend >> 2] = 1;
    glow_state.simple[kMDestBlend >> 2] = 0x302;
    glow_state.simple[kMBlendOp >> 2] = 0x8006;
    glow_state.simple[kMPsFinalConstant0 >> 2] = 0xFF000000;
    glow_key.programmable = 1; glow_key.count = 1; glow_key.tex_modes = 1;
    glow_key.rgb_in[0] = 0xC8C10000; glow_key.rgb_out[0] = 0xC0;
    glow_key.final_abcd = 0xC00; glow_key.final_efg = 0x1180;
    glow_texture.format = 0x12; glow_texture.width = 160; glow_texture.height = 120;
    if (!IsGlowComposite(glow_state, glow_key, glow_texture, 5, 3, 640, 480, 640, 480, true)) std::abort();
    for (unsigned t = 0; t < 24; ++t) {
        State s = glow_state; PixelKey pk = glow_key; TextureDesc texture = glow_texture;
        uint32_t prim = 5, count = 3, rw = 640, rh = 480, sw = 640, sh = 480;
        bool rt = true;
        switch (t) {
            case 0: prim = 4; break;
            case 1: count = 6; break;
            case 2: rw = 160; break;
            case 3: rh = 120; break;
            case 4: s.rs[kRsZEnable] = 1; break;
            case 5: pk.programmable = 0; break;
            case 6: pk.count = 2; break;
            case 7: pk.tex_modes = 2; break;
            case 8: pk.alphakill = 1; break;
            case 9: pk.rgb_in[0] ^= 1; break;
            case 10: pk.rgb_out[0] ^= 1; break;
            case 11: pk.final_abcd ^= 1; break;
            case 12: pk.final_efg ^= 1; break;
            case 13: s.simple[kMBlendEnable >> 2] = 0; break;
            case 14: s.simple[kMBlendOp >> 2] = 0x800A; break;
            case 15: rt = false; break;
            case 16: s.simple[kMPsFinalConstant0 >> 2] = 0x7F000000; break;
            case 17: s.textures[1] = 1; break;
            case 18: texture.format = 0x06; break;
            case 19: texture.width = 320; break;
            case 20: sw = 0; sh = 0; break;
            case 21: s.simple[kMBlendOp >> 2] = 0x800B; break;
            case 22: s.simple[kMBlendOp >> 2] = 0x8007; break;
            case 23: s.simple[kMBlendOp >> 2] = 0x8008; break;
        }
        if (IsGlowComposite(s, pk, texture, prim, count, rw, rh, sw, sh, rt)) std::abort();
    }
    for (float part : {1.0f, 0.9f, 0.75f}) {
        float texsize[] = {160, 120, -0.5f / 160, -0.5f / 120};
        const float before_x = texsize[2], before_y = texsize[3];
        AlignGlow(texsize, part, part, 640, 480);
        if (std::abs((texsize[2] - before_x) / part * 640 - 7.38f) > 0.0001f ||
            std::abs((texsize[3] - before_y) / part * 480 - 10.77f) > 0.0001f ||
            texsize[0] != 160 || texsize[1] != 120) std::abort();
    }
    std::puts("PASS final glow pass isolation and resolution-independent sample alignment");
    // Recompiled projection code reads the device fields; shaders read State.
    // Both must use the same convention after startup and offset changes.
    g_state.viewport = {0, 0, 160, 120, 0.0f, 1.0f};
    X86Context ctx;
    for (const auto offset : {0.0f, 0.53125f, -0.5f, 1.25f, -8.0f}) {
        const float xy[] = {offset, -offset};
        uint32_t args[2]; std::memcpy(args, xy, sizeof(args));
        D3DDevice_SetScreenSpaceOffset(args);
        if (std::memcmp(HostPtr(kDevice + XDK_CDevice_ScreenSpaceOffset), xy, sizeof(xy))) std::abort();
        if (g_state.vsc[kViewportOffset][0] != 80.0f + offset ||
            g_state.vsc[kViewportOffset][1] != 60.0f - offset) std::abort();
        // Simulate stale fields left by the recompiled device initialization.
        W32(kDevice + XDK_CDevice_ScreenSpaceOffset, 0x12345678);
        W32(kDevice + XDK_CDevice_ScreenSpaceOffset + 4, 0x87654321);
        StoreViewport(ctx, nullptr);
        if (std::memcmp(HostPtr(kDevice + XDK_CDevice_ScreenSpaceOffset), xy, sizeof(xy))) std::abort();
        if (R32(kDevice + XDK_CDevice_Viewport + 8) != 160 ||
            R32(kDevice + XDK_CDevice_Viewport + 12) != 120) std::abort();
    }
    g_state = {};
    std::puts("PASS guest projection fields and renderer screen offsets agree after initialization and updates");
    Capture c;
    State current{}, replay{};
    const auto ranges = AllRanges();
    std::mt19937 rng(616703);
    {
        Capture masked, reference;
        State source{};
        auto* now = reinterpret_cast<uint8_t*>(&source);
        const Range r{At(source, &source.vsc), 48 * 64};
        for (unsigned i = 0; i < 5000; ++i) {
            uint64_t bits = i == 0 ? ~0ull : 0;
            for (unsigned j = 0; j < i % 53; ++j) {
                unsigned pos = rng() % r.len;
                now[r.off + pos] ^= 1;
                bits |= 1ull << (pos / 64);
            }
            ResetBytes(masked.batch);
            ResetBytes(reference.batch);
            masked.SendMasked(now, r, bits, 48);
            reference.SendRange(now, r);
            if (bits || !std::ranges::equal(Payload(masked.batch), Payload(reference.batch))) std::abort();
        }
        masked.check_ = true;
        now[r.off] ^= 1;
        now[r.off + 64] ^= 1;
        uint64_t clean = 0;
        masked.SendMasked(now, r, clean, 48);
        if (masked.check_bad_ != 2 || masked.check_scans_ != 1) std::abort();
#ifdef CAPTURE_BENCH
        masked.check_ = false;
        for (uint64_t pattern : {0ull, 0x800000000003ull, 0xffffffffffffull}) {
            auto start = std::chrono::steady_clock::now();
            for (unsigned i = 0; i < 500000; ++i) {
                ResetBytes(masked.batch);
                uint64_t bits = pattern;
                masked.SendMasked(now, r, bits, 48);
            }
            std::printf("BENCH mask %llx %.2f ns/call (host only)\n", (unsigned long long)pattern,
                std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 500000);
        }
#endif
    }
    for (unsigned width : {1u, 32u, 129u, 640u}) {
        for (unsigned dp : {width, width + 15}) for (unsigned sp : {width, width + 13}) {
            std::vector<uint8_t> src(sp * 33), dst(dp * 33, 99), expected = dst;
            for (auto& x : src) x = uint8_t(rng());
            for (unsigned y = 0; y < 33; ++y) std::memcpy(expected.data()+y*dp, src.data()+y*sp, width);
            CopyRows(dst.data(), dp, src.data(), sp, width, 33);
            if (dst != expected) std::abort();
        }
    }
    std::puts("PASS masked vs full state capture, missed writes and packed/padded transfers");
    std::vector<uint8_t> payload(2048);
    for (unsigned t = 0; t < 12000; ++t) {
        for (unsigned j = 0; j < t % 23; ++j) {
            auto r = ranges[rng() % ranges.size()];
            reinterpret_cast<uint8_t*>(&current)[r.off + rng() % r.len] = uint8_t(rng());
        }
        ResetBytes(c.batch);
        for (const auto& r : ranges) c.SendRange(reinterpret_cast<const uint8_t*>(&current), r);
        const auto bytes = Payload(c.batch);
        for (size_t at = 0; at < bytes.size();) {
            if (bytes.size() - at < 8) std::abort();
            uint32_t h[2]; std::memcpy(h, bytes.data() + at, 8); at += 8;
            if (!h[1] || uint64_t(h[0]) + h[1] > sizeof(State) || h[1] > bytes.size() - at) std::abort();
            std::memcpy(reinterpret_cast<uint8_t*>(&replay) + h[0], bytes.data() + at, h[1]); at += h[1];
        }
        for (auto r : ranges)
            if (std::memcmp(reinterpret_cast<uint8_t*>(&current) + r.off,
                            reinterpret_cast<uint8_t*>(&replay) + r.off, r.len)) std::abort();
        const size_t recorded = Payload(c.batch).size();
        for (const auto& r : ranges) c.SendRange(reinterpret_cast<const uint8_t*>(&current), r);
        if (Payload(c.batch).size() != recorded) std::abort();
        for (auto& v : payload) v = uint8_t(rng());
        const size_t n = t % payload.size();
        const uint32_t at = c.Put(payload.data(), n);
        if ((at & 3) || (n && std::memcmp(c.batch.bytes.data() + at, payload.data(), n))) std::abort();
        const uint32_t next = c.Put(payload.data(), 16);
        for (size_t j = at + n; j < next; ++j) if (Payload(c.batch)[j]) std::abort();
        if (next != ((at + n + 3) & ~size_t(3)) || Payload(c.batch).size() != next + 16 ||
            std::memcmp(c.batch.bytes.data() + next, payload.data(), 16) ||
            std::memcmp(c.batch.bytes.data() + at, payload.data(), n)) std::abort();
    }
    for (auto& v : guest) v = uint8_t(rng());
    SyncDeferred();
    d3d::g_rs_dirty = 0;
    SyncDeferred();
    if (d3d::g_rs_dirty) std::abort();
    guest[kTextureState + 2 * kStageStates * 4] ^= 1;
    SyncDeferred();
    if (!d3d::g_rs_dirty) std::abort();
    d3d::g_rs_dirty = ~0ull;
    for (unsigned i = 0; i < g_state.rs.size(); ++i) {
        const uint32_t expected = i >= kRsDeferredFirst && i < kRsComplexFirst ? R32(i * 4) : 0;
        if (g_state.rs[i] != expected) std::abort();
    }
    for (unsigned stage = 0; stage < 4; ++stage) for (unsigned i = 0; i < g_state.tss[stage].size(); ++i) {
        const uint32_t expected = i < kTssBumpEnvMat00 ? R32(kTextureState + (stage * kStageStates + i) * 4) : 0;
        if (g_state.tss[stage][i] != expected) std::abort();
    }
    for (uint32_t reg : {0u, 1u, 188u, 189u, 190u, 191u, 192u, 193u, 0xffffffffu}) {
        for (uint32_t words : {0u, 1u, 3u, 4u, 5u, 16u, 128u, 1024u}) {
            for (unsigned fixed = 0; fixed < 2; ++fixed) {
                for (auto& v : g_state.vsc) for (auto& f : v) f = 0;
                State expected = g_state;
                const uint32_t args[] = {reg, 8192, words};
                for (uint32_t i = 0; i < (fixed ? 4 : words / 4) && uint64_t(reg) + i < kVsConstants; ++i)
                    std::memcpy(expected.vsc[reg + i].data(), HostPtr(8192 + i * 16), 16);
                if (fixed) D3DDevice_SetVertexShaderConstant4(args);
                else D3DDevice_SetVertexShaderConstantNotInlineFast(args);
                if (std::memcmp(expected.vsc.data(), g_state.vsc.data(), sizeof(g_state.vsc))) std::abort();
            }
        }
    }
    std::puts("PASS deferred-state boundaries and shader-constant bounds, DWORD counts and invalid registers");
    HeaderCapture hc;
    if (hc.Header(0)) std::abort();
    const uint32_t short_header = uint32_t(guest.size() - 12);
    std::memset(HostPtr(short_header), 0, 12);
    const auto short_copy = hc.Header(short_header);
    for (unsigned byte = 0; byte < 20; ++byte)
        if (guest[short_copy + byte]) std::abort();
    for (unsigned t = 0; t < 40000; ++t) {
        const uint32_t p = 0x8000 + (rng() % 32) * 32;
        const uint32_t type = (rng() % 8) << 16;
        std::memcpy(HostPtr(p), &type, 4);
        for (unsigned i = 4; i < 20; ++i) guest[p + i] = uint8_t(rng());
        auto snapshot = [&](uint32_t at) {
            const unsigned size = type < 0x20000 || type == 0x30000 ? 12 : 20;
            if (std::memcmp(HostPtr(at), HostPtr(p), size)) std::abort();
            for (unsigned i = size; i < 20; ++i) if (guest[at + i]) std::abort();
        };
        hc.batch.id = t + 1;
        const auto previous = hc.headers_[p].last_use;
        const auto unused = hc.Header(p, false);
        if (hc.headers_[p].last_use != previous || hc.headers_.contains(0)) std::abort();
        const uint32_t copied = hc.Header(p);
        if (copied != unused || hc.headers_[p].last_use != t + 1) std::abort();
        snapshot(copied);
        if (hc.Header(p) != copied) std::abort();
        if (type < 0x20000 || type == 0x30000) {
            guest[p + 12] ^= 0xff;
            if (hc.Header(p) != copied) std::abort();
        }
        if (t % 1000 == 0) {
            hc.ring_pos_ += kHeaderRing / 2;
            const auto n = hc.header_copies_;
            snapshot(hc.Header(p));
            if (hc.header_copies_ != n + 1) std::abort();
        }
    }
    hc.ring_ = 0;
    if (hc.Header(0xffffffffu) != 0xffffffffu) std::abort();
    if (hc.headers_[0xffffffffu].last_use != hc.batch.id) std::abort();
    std::puts("PASS 40000 resource snapshots: short headers, mutations, cache collisions and ring expiration");
    std::puts("PASS 12000 capture/replay states: sparse/dense changes, unchanged draws, partial pieces, aligned payloads");
#ifdef CAPTURE_BENCH
    {
        HeaderCapture headers;
        for (unsigned i = 0; i < 64; ++i) {
            const uint32_t key = 0x180000 + i * 32, type = 0x40000;
            std::memcpy(HostPtr(key), &type, 4);
            for (unsigned j = 4; j < 20; ++j) guest[key + j] = uint8_t(rng());
        }
        auto start = std::chrono::steady_clock::now();
        constexpr unsigned count = 2000000;
        uint32_t sink = 0;
        for (unsigned i = 0; i < count; ++i) {
            const uint32_t key = 0x180000 + ((i * 7) & 63) * 32;
            if (i % 127 == 0) guest[key + 8] ^= 1;
            sink ^= headers.Header(key);
        }
        std::printf("BENCH resource header capture %.2f ns/lookup, check %x (host/qemu only)\n",
            std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / count, sink);
    }
    for (unsigned density : {1u, 32u}) {
        auto start = std::chrono::steady_clock::now();
        constexpr unsigned count = 50000;
        for (unsigned i = 0; i < count; ++i) {
            ResetBytes(c.batch);
            for (unsigned j = 0; j < density; ++j) current.vsc[j][0] = float(i);
            for (const auto& r : ranges) c.SendRange(reinterpret_cast<const uint8_t*>(&current), r);
        }
        std::printf("BENCH capture %u changed vectors %.2f ns/draw (host/qemu only)\n", density,
            std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / count);
    }
#endif
}
