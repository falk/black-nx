#pragma once
#include <switch.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace input {
// Accessed under the pad lock. The game consumes degrees once per look update.
struct Motion {
    int mode = 0, scale = 4;
    bool invert = false;
    u64 previous = 0, sample = 0, tick = 0, retry = 0;
    u32 style = 0;
    HidSixAxisSensorHandle sensor{};
    HidVector gravity{};

    void Load() {
        if (auto* f = std::fopen("motion.cfg", "r")) {
            int m, s, i;
            if (std::fscanf(f, "%d %d %d", &m, &s, &i) == 3 && m >= 0 && m <= 2 && s >= 1 && s <= 12) {
                mode = m;
                scale = s;
                invert = i != 0;
            }
            std::fclose(f);
        }
    }

    void Stop() {
        if (style) hidStopSixAxisSensor(sensor);
        style = 0;
        sample = tick = retry = 0;
        gravity = {};
    }

    void Controls(u64 buttons, u32 styles) {
        constexpr u64 chord = HidNpadButton_StickL | HidNpadButton_StickR;
        u64 pressed = buttons & ~previous;
        previous = buttons;
        if ((buttons & chord) == chord) {
            if (pressed & HidNpadButton_Up) mode = (mode + 1) % 3;
            else if (pressed & HidNpadButton_Down) invert = !invert;
            else if (pressed & HidNpadButton_Right) scale = std::min(scale + 1, 12);
            else if (pressed & HidNpadButton_Left) scale = std::max(scale - 1, 1);
            else pressed = 0;
            if (pressed) {
                if (auto* f = std::fopen("motion.cfg", "w")) {
                    std::fprintf(f, "%d %d %d\n", mode, scale, int(invert));
                    std::fclose(f);
                }
                tick = 0;
            }
        }
        if (style && (!mode || !(styles & style))) Stop();
    }

    bool Read(u32 styles, u64 buttons, float& yaw, float& pitch) {
        if (!mode || !styles) return false;
        const u64 now = armGetSystemTick();
        if (!style) {
            if (now < retry) return false;
            retry = now + armNsToTicks(1000000000);
            for (auto tag : {HidNpadStyleTag_NpadHandheld, HidNpadStyleTag_NpadFullKey, HidNpadStyleTag_NpadJoyDual}) {
                if (!(styles & tag)) continue;
                auto id = tag == HidNpadStyleTag_NpadHandheld ? HidNpadIdType_Handheld : HidNpadIdType_No1;
                int count = tag == HidNpadStyleTag_NpadJoyDual ? 2 : 1;
                HidSixAxisSensorHandle handles[2]{};
                if (R_FAILED(hidGetSixAxisSensorHandles(handles, count, id, tag))) continue;
                sensor = handles[count - 1];
                if (R_FAILED(hidStartSixAxisSensor(sensor))) continue;
                hidSetGyroscopeZeroDriftMode(sensor, HidGyroscopeZeroDriftMode_Standard);
                style = tag;
                break;
            }
            if (!style) return false;
        }
        HidSixAxisSensorState data[16];
        size_t n = hidGetSixAxisSensorStates(sensor, data, 16);
        bool active = mode == 1 || (buttons & HidNpadButton_ZR);
        bool fresh = tick && armTicksToNs(now - tick) < 150000000;
        tick = active ? now : 0;
        yaw = pitch = 0;
        // libnx returns newest first. Drain inactive samples to prevent a jump on resume.
        while (n) {
            const auto& s = data[--n];
            if (s.sampling_number <= sample) continue;
            sample = s.sampling_number;
            const auto& a = s.acceleration;
            const float length = std::sqrt(a.x*a.x + a.y*a.y + a.z*a.z);
            if (length > .8f && length < 1.2f) {
                float k = fresh ? .08f : 1.f;
                gravity.x += k * (a.x / length - gravity.x);
                gravity.y += k * (a.y / length - gravity.y);
                gravity.z += k * (a.z / length - gravity.z);
            }
            if (!active || !fresh || !s.delta_time || s.delta_time > 50000000) continue;
            const auto& w = s.angular_velocity;
            float degrees = float(s.delta_time) * 1e-9f * 360.f * (.5f * scale);
            yaw += degrees * (w.x * gravity.x + w.y * gravity.y + w.z * gravity.z);
            pitch += degrees * (invert ? w.x : -w.x);
        }
        return yaw != 0 || pitch != 0;
    }
};
}
