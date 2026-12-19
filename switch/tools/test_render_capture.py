#!/usr/bin/env python3
"""Replay production state deltas and check captured payloads on x86 or AArch64."""
import argparse
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('runtime', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--arch', choices=['x86', 'a64'], default='x86')
p.add_argument('--source', type=Path)
p.add_argument('--bench', action='store_true')
a = p.parse_args()
repo = Path(__file__).resolve().parents[2]
source = (a.source or repo / 'src/d3d/render_thread.cpp').read_text()
a.output.mkdir(parents=True, exist_ok=True)
def function(signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]
# Exercise the same SIMD comparison as production, without the OS/backend.
start = source.index('#ifdef __SWITCH__\n// the bits')
start = min(start, source.index('constexpr size_t kPiece ='))
end = source.index('\nusing Clock', start)
functions = function('size_t At(') + '\n' + function('size_t SimpleBytes(')
range_members = ''
if 'void VisitStateRanges(' in source:
    functions += '\n' + function('void VisitStateRanges(') + '''
std::vector<Range> AllRanges() {
    static const State s;
    std::vector<Range> ranges;
    auto add = [&](const Range& r, auto&...) { ranges.push_back(r); };
    VisitStateRanges(s, true, add, add);
    return ranges;
}
'''
else:
    # Also replay older --source revisions with separate range vectors.
    functions += '\n' + function('std::vector<Range> StateRanges(') + '\n' + function('std::vector<Range> FixedRanges(') + '''
std::vector<Range> AllRanges() {
    auto ranges = StateRanges(), fixed = FixedRanges();
    ranges.insert(ranges.end(), fixed.begin(), fixed.end());
    return ranges;
}
'''
    range_members = '''
    std::vector<Range> ranges_ = StateRanges(), fixed_ = FixedRanges();
    const size_t vsc_off_ = At(sent_, &sent_.vsc), rs_off_ = At(sent_, &sent_.rs);
'''
if 'size_t ResourceSlot(' in source:
    functions += '\n' + function('size_t ResourceSlot(')
if 'bool SameHeader(' in source:
    functions += '\n' + function('bool SameHeader(')
methods = ['uint32_t Put(', 'void Delta(']
if 'void StoreDelta(' in source:
    methods.append('void StoreDelta(')
methods.extend(['void SendRange(', 'void SendMasked('])
text = '''#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <mutex>
#include <vector>
#include <unordered_map>
#include "gpu/state.h"
#include "gpu/shaders.h"
#include "gpu/texture.h"
#include "gpu/backend.h"
#include "d3d/vsc_dirty.h"
#ifdef __aarch64__
#define __SWITCH__
#include <arm_neon.h>
#else
#include <smmintrin.h>
#endif
using namespace gpu;
''' + function('struct Range {') + ';\n' + functions + '\n' + source[start:end] + '''
''' + source[source.index('enum class Op '):source.index('// the plain data in State')] + '''
struct Capture {
    bool mask_ = true, check_ = false;
    unsigned check_bad_ = 0, check_scans_ = 0;
    State sent_{};
    Batch batch;
    Batch* cur_ = &batch;
''' + '\n'.join(function(s) for s in methods) + '\n};\n'
d3d_source = (repo / 'src/d3d/d3d8.cpp').read_text()
saved_source = source
source = d3d_source
text += """
static State g_state;
static std::recursive_mutex g_lock;
static std::vector<uint8_t> guest(2 << 20);
constexpr uint32_t kRenderState = 0, kTextureState = 4096, kStageStates = 32, kVsConstants = 192;
constexpr uint32_t kDevice = 0x100000, XDK_CDevice_ScreenSpaceOffset = 0xEF8, XDK_CDevice_Viewport = 0xEE0;
constexpr uint32_t kViewportScale = 58, kViewportOffset = 59;
constexpr uint32_t kDevTransforms = 0x2000, kPsConstants = 16;
float g_view_scale = 1.0f;
float g_near_depth = 0.0f;
void* HostPtr(uint32_t p) { return guest.data() + p; }
uint32_t R32(uint32_t p) { uint32_t v; std::memcpy(&v, HostPtr(p), 4); return v; }
void W32(uint32_t p, uint32_t v) { std::memcpy(HostPtr(p), &v, 4); }
void WriteFloat(uint32_t p, float v) { std::memcpy(HostPtr(p), &v, 4); }
float ArgF(const uint32_t* a, unsigned i) { float v; std::memcpy(&v, a + i, 4); return v; }
float ZScale(const Surface&) { return 16777215.0f; }
#define HLE_FASTCALL(name, n) uint32_t name(const uint32_t* a)
#define HLE_STDCALL(name, n) uint32_t name(const uint32_t* a)
using d3d::DirtyVsc;
using d3d::g_state_changes;
using enum d3d::StateChange;
inline void DirtyRs(const void* p, size_t n) { d3d::DirtyBytes(d3d::g_rs_dirty, g_state.rs.data(), p, n); }
"""
text += '\n'.join(function(s) for s in ['void UpdateViewportConstants(', 'void SetSimple(',
    'uint32_t D3D8TransformType(', 'HLE_STDCALL(D3DDevice_SetTransform,', 'HLE_STDCALL(D3DDevice_SetMaterial,',
    'HLE_STDCALL(D3DDevice_SetScissors,', 'HLE_STDCALL(D3DDevice_SetPixelShaderConstant,',
    'HLE_STDCALL(D3DDevice_SetScreenSpaceOffset,', 'void SyncDeferred(',
    'HLE_FASTCALL(D3DDevice_SetVertexShaderConstant4,',
    'HLE_FASTCALL(D3DDevice_SetVertexShaderConstantNotInlineFast,'])
source = (a.runtime / 'gpu/texture.cpp').read_text()
text += '\nnamespace gpu {\n' + function('uint32_t PackColor(') + '\n' + function('void ApplyPixelConstants(') + '\n}\n'
source = d3d_source
text += """
namespace immediate {
uint32_t g_im_prim = 8, g_im_mask = 0, g_im_count = 0;
float g_im_attr[64]{};
std::vector<float> g_im_packed;
constexpr bool g_im_check = false;
""" + function('uint32_t PackQuadRun(') + """
}
struct X86Context {};
namespace d3d {
gpu::State& State() { return g_state; }
std::recursive_mutex& Lock() { return g_lock; }
}
"""
source = (repo / 'src/game/hooks.cpp').read_text()
text += function('void StoreViewport(')
source = saved_source
text += """
namespace kernel {
uint32_t R32(uint32_t p) { return ::R32(p); }
void* HostPtr(uint32_t p) { return ::HostPtr(p); }
}
constexpr uint32_t kHeaderBytes = 20, kHeaderSlot = 32, kHeaderRing = 1u << 20;
struct HeaderCapture : Capture {
    static constexpr bool stats_ = true;
""" + source[source.index('    struct HeaderCopy {'):source.index('    uint32_t ring_ = 0;')] + range_members + """
    uint32_t ring_ = 0x10000;
    uint64_t ring_pos_ = 0, header_copies_ = 0;
""" + '\n'.join(function(s) for s in ['uint32_t Scratch(', 'uint32_t Header(', 'void SendState(']) + '\n};\n'
source = (repo / 'switch/deko3d/deko3d_backend.cpp').read_text()
text += '\n' + next(line for line in source.splitlines() if line.startswith('constexpr uint32_t kFrames ='))
text += """
struct Target { struct { uint64_t render; } img; };
""" + function('bool TargetReady(') + '\n' + function('int LatestReadback(') + '\n'
text += """
#define LOG_FIRST(...) ((void)0)
struct DekoBackend {
    float dyn_ = 1, dyn_target_ = 15;
    double dyn_ms_ = 0, burst_ms_ = 0;
    uint32_t dyn_frames_ = 0, over_budget_ = 0;
    void DynamicResolution(double);
};
""" + function('void DekoBackend::DynamicResolution(') + '\n'
text += '\n'.join(function(s) for s in ['void CopyRows(', 'uint32_t Simple(', 'bool IsGlowComposite(', 'void AlignGlow(',
                                        'bool CanAliasTarget(', 'constexpr uint32_t ClearColorMask('])
text += (repo / 'tests/render_capture_test.inc').read_text()
path = a.output / 'capture.cpp'
path.write_text(text)
exe = a.output / ('capture-' + a.arch)
compiler = ['g++', '-msse4.1'] if a.arch == 'x86' else ['aarch64-linux-gnu-g++', '-static', '-mcpu=cortex-a57']
subprocess.run(compiler + ['-std=c++20', '-O2', *(['-DCAPTURE_BENCH'] if a.bench else []), '-I' + str(a.runtime.resolve()), '-I' + str(repo / 'src'), str(path), '-o', str(exe)], check=True)
runner = [] if a.arch == 'x86' else ['qemu-aarch64']
subprocess.run(runner + [str(exe.resolve())], check=True)

shader_test = a.output / ('particle-shader-' + a.arch)
deko = repo / 'switch/deko3d'
subprocess.run(compiler + ['-std=c++20', '-O2', '-I' + str(a.runtime.resolve()), '-I' + str(deko),
                           str(repo / 'tests/particle_shader_test.cpp'), str(deko / 'nv2a_glsl.cpp'),
                           '-o', str(shader_test)], check=True)
subprocess.run(runner + [str(shader_test.resolve())], check=True)
