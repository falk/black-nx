#pragma once

#include <algorithm>
#include <cstdint>

#include "core/input.h"

namespace input {

bool ModernControls();

// Game layout entries are pad channel numbers. Channels 14 and 15 are
// the stick clicks, followed by the eight Xbox analog buttons.
struct Bindings {
    unsigned aim, fire, grenade, reload, interact, crouch, melee, auxiliary, health;
};

struct ModernButtons {
    uint64_t hold_at = 0, reload_until = 0;
    bool interacting = false;

    void Apply(Pad& pad, const Bindings& map, uint64_t now_ms) {
        const Pad in = pad;
        // A short pulse survives multiple polls within the same game tick.
        if (in.analog[3]) {
            if (!hold_at) hold_at = now_ms + 200;
            interacting = now_ms >= hold_at;
            reload_until = 0;
        } else if (hold_at) {
            if (!interacting) reload_until = now_ms + 40;
            hold_at = 0;
            interacting = false;
        }

        pad.buttons &= 0x3f; // D-pad, Start and Back
        std::fill_n(pad.analog, 8, 0);
        auto press = [&](unsigned slot, bool held) {
            if (!held) return;
            if (slot < 4) pad.buttons |= 1u << slot;
            else if (slot == 14 || slot == 15) pad.buttons |= 1u << (slot - 8);
            else if (slot >= 16 && slot < 24) pad.analog[slot - 16] = 255;
        };
        press(map.aim, in.analog[6]);                         // ZL
        press(map.fire, in.analog[7]);                        // ZR
        press(map.grenade, in.analog[4]);                     // R
        press(map.health, in.analog[5]);                      // L
        press(map.melee, in.analog[0] || (in.buttons & 128)); // A or right click
        press(map.crouch, in.analog[1]);                      // B
        press(3, in.analog[2]);                               // X also sends D-pad right
        press(map.reload, now_ms < reload_until);
        press(map.interact, interacting);
        press(map.auxiliary, in.buttons & 64);                // left click
    }
};

void MapButtons(Pad& pad, const Bindings* map);

struct LookSpeed {
    float yaw, pitch;
};

LookSpeed ModernLook(bool left_stick, bool zoomed, bool invert_y);

}  // namespace input
