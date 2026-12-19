# black-nx Switch guide

black-nx is an unofficial Nintendo Switch port of the original Xbox version of **BLACK**.

## Installing

1. [Build with Docker](../README.md) using your own copy of the USA Xbox release.
2. Copy `out/switch-deko/black.nro` to `sdmc:/switch/black/black.nro`.
3. Copy **all files and folders from the extracted disc** into `sdmc:/switch/black/game/`. Check that `default.xbe` is directly inside `game/`.
4. Hold **R** while launching a game to open the Homebrew Menu in application mode, then select **Black**.

The game stores saves, settings and cached shaders under `sdmc:/switch/black/`.

## Controls

**Classic** is the default. At the main menu, hold both stick buttons and tap **X** for **Modern** or **Y** for **Classic**. The game remembers your choice.

### Classic

The sticks, D-pad and face buttons match their Xbox labels. **ZL / ZR** map to the triggers, **L / R** to White / Black, and **+ / −** to Start / Back.

### Modern

| Switch | Action |
|---|---|
| ZL | Hold to aim with weapons that support zoom |
| ZR | Fire |
| R | Throw a grenade |
| Y | Tap to reload or hold for 0.2 seconds to interact |
| X | Switch weapon |
| B | Crouch |
| A or right stick click | Melee |
| Left stick click | Toggle the suppressor on the default layout |
| D-pad down | Use a stored health pack on the default layout |

Menus use **A** to confirm and **B** to go back. In-game prompts may show Xbox buttons.

To change Modern sensitivity, close the game and edit `sdmc:/switch/black/controls.cfg`. The default Modern settings are `1 1 0.75`. The first number selects the layout (`0` Classic, `1` Modern). The next two set look and aim sensitivity, each from 0.1 to 4.0.

### Motion controls

Gyro is off by default. Hold both stick buttons and tap the D-pad.

| Direction | Action |
|---|---|
| Up | Cycle through always on, on while holding ZR, and off |
| Left / right | Decrease / increase sensitivity by 0.5× (default 2×, range 0.5–6×) |
| Down | Reverse vertical motion relative to the game's invert setting |

Gyro works in handheld mode, with a Pro Controller or with paired Joy-Cons. To reset controls or gyro, close the game and delete the corresponding `controls.cfg` or `motion.cfg` file from `sdmc:/switch/black/`.

## Credits

- [TGP482](https://github.com/TGP482) created [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) and the [original BLACK recompilation](https://github.com/TGP482/BLACK-XBERecomp).
- This port uses [falk/XboxXBERecomp](https://github.com/falk/XboxXBERecomp), [deko3d](https://github.com/devkitPro/deko3d), [UAM](https://github.com/devkitPro/uam) and [libnx](https://github.com/switchbrew/libnx).
- The [CoD4 Switch port](https://github.com/falk/KisakCOD-nx) and [portingpete/Black-2006-Recomp](https://github.com/portingpete/Black-2006-Recomp) served as references.
- BLACK is © Electronic Arts / Criterion Games. This project is not affiliated with or endorsed by them.
