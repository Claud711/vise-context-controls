<div align="center">

# vise-ctx

**Contextual mouse & keyboard controls for GTA VI (VISE plugin)**

[![Licence: GPL-3.0-or-later](https://img.shields.io/badge/licence-GPL--3.0--or--later-blue)](LICENSE)
![Game build: 1.0.2.1](https://img.shields.io/badge/game_build-1.0.2.1-informational)
[![VISE: 0.3.1+](https://img.shields.io/badge/VISE-0.3.1%2B-blueviolet)](https://github.com/letilav0/VISE)
![Status: experimental](https://img.shields.io/badge/status-experimental-orange)
![Platform: Windows 10/11 x64](https://img.shields.io/badge/platform-Windows_10%2F11_x64-lightgrey)

</div>

A [VISE](https://github.com/letilav0/VISE) plugin that gives GTA VI (Xbox build **1.0.2.1** on a larp-based PC runner) **GTA V-style keyboard and mouse controls with context layers**: keys that change their function depending on what you are doing in the game.

Because this is a plugin, it **does not need a recompiled exe**. It works with any runner that VISE supports (cnf larp, larpcity, Gimzzy, dilih and others), as long as the game build is 1.0.2.1.

> [!WARNING]
> **Status: 0.4.3, experimental.** Tested in-game on stock cnf larp (67a25de) with VISE 0.3.1. Working features include using keyboard, mouse and a real controller together, context switching (on foot, aiming, driving, flying planes and helicopters), handing held keys over when getting in or out of a vehicle, `Keys = layers` on top of the runner's own mouse and keyboard, mouse wheel zoom while aiming, `AdsSensitivity` on the runner's 1:1 aim, `VehicleCamera = auto`, stepping aside for the weapon wheel, doing bike wheelies (Shift), standing aside on the game's map, and the fix for unreliable waypoint clicks on the map. Please report what works and what doesn't in the issues.

## Contents

- [Context layers](#context-layers)
- [Quick start](#quick-start)
- [How it works](#how-it-works)
- [Requirements and troubleshooting](#requirements-and-troubleshooting)
- [The configuration file (`plugins/vise-ctx.ini`)](#the-configuration-file-pluginsvise-ctxini)
- [Not (yet) possible from a plugin](#not-yet-possible-from-a-plugin)
- [Build](#build)
- [Licence and credits](#licence-and-credits)

---

## Context layers

| Layer | When active | Example (default file) |
|---|---|---|
| base | always | WASD move, Space jump, F enter vehicle, R melee/reload, Q cover, Tab weapon wheel, T phone, M map |
| `[Aiming]` | on foot, while holding the aim key (LT) | mouse wheel = scope zoom |
| `[Driving]` | in the driver's seat of a car, boat or bike | W gas, S brake/reverse, left mouse drive-by, Shift lean back (wheelie on bikes) |
| `[Flying]` | in the pilot's seat of a plane or helicopter | W/S throttle, A/D roll, left Shift/Ctrl pitch, Q/E yaw, G landing gear |
| `[Unarmed]` | on foot, with no weapon in hand | not in default file (punches stay on R, from the base layer) |

Keys that are not listed in a layer keep their normal function. While you hold the weapon wheel key (`LB` in the base layout, which is Tab by default), the context layers pause so that Q and E can still cycle through the wheel when you are in a plane. If you hold a keyboard key while getting in or out of a vehicle, it switches functions right away: walk to a car holding W, and W becomes the gas as soon as you sit down, then goes back to walking when you step out. If you hold a mouse button during a context change, it does nothing until you let go, preventing accidental shots.

<details open>
<summary><strong>Default layer key maps</strong></summary>

#### `[Driving]` — W gas, S brake / reverse, Shift lean back (wheelie on bikes), left mouse drive-by, right mouse holster / loadout

![Default Driving layer keyboard and mouse map](docs/keys-driving.svg)

#### `[Flying]` — W / S throttle up / down, A / D roll, left Shift / left Ctrl pitch (nose down / up), Q / E yaw, G landing gear, left mouse shoot, right mouse holster / loadout

![Default Flying layer keyboard and mouse map](docs/keys-flying.svg)

#### `[Aiming]` — mouse wheel up / down = scope zoom in / out

![Default Aiming layer keyboard and mouse map](docs/keys-aiming.svg)

</details>

---

## Quick start

### Install

1. Install VISE into your runner's `bin` folder by running `Install-VISE.cmd` (see the VISE README for details).
2. Move `plugins\vise-mnk.asi` into `plugins\.disabled\`. Leaving VISE's own keyboard plugin enabled would conflict with the virtual controller.
3. Copy `vise-ctx.asi` into `plugins\`.
4. Start the game once. The plugin will create `plugins\vise-ctx.ini` with the default GTA V-style layout. You can edit this file to your liking; your changes apply automatically as soon as you save the file.
5. Check `vise.log` (next to the game exe) for `[vise-ctx]` lines (`loaded vise-ctx.ini: layers …`) to confirm it loaded.

> [!IMPORTANT]
> Make sure `plugins\vise-mnk.asi` is moved to `plugins\.disabled\`, otherwise VISE's own keyboard plugin will conflict with the virtual controller.

### Runner notes

> [!TIP]
> **cnf larp and its forks (recommended):** Keep your base controls in the runner's own mouse and keyboard setup (`bindings.ini` on cnf and Gimzzy V4; larpcity, dilih and older Gimzzy builds have theirs on by default, with keys in their `controls.ini`), and set `Keys = layers` and `MouseLook = game` in `vise-ctx.ini`. This lets the runner handle your normal keys, 1:1 mouse aim, cursor and menus as usual. The plugin only takes over the keys that change in a specific layer, and only while you are in that situation (for example, W only acts as the gas while driving). Because stock runners reject `[sections]` and unrecognised lines in their `bindings.ini`, put your context layers only in `vise-ctx.ini`.

- **Runners without built-in mouse & keyboard support:** Set `Keys = all` and `MouseLook = stick`. The plugin will handle all keys and convert mouse movement into right-stick input, which feels less direct than a runner's 1:1 mouse aim.
- **Other runners:** If a runner still reacts to keys you have bound in the plugin, please let us know which runner it is in the issues.

---

## How it works

```mermaid
flowchart LR
    KM["Keyboard & mouse"] --> VC["vise-ctx<br/>(context: on foot / aiming / driving / flying)"]
    VC -- "keys re-bound by active layer" --> PAD["VISE virtual controller"]
    VC -- "other keys & mouse aim" --> MK["Runner mouse & keyboard"]
    PAD --> RUN["Runner"]
    MK --> RUN
    RUN --> GTA["GTA VI"]
```

- **Context:** On every frame, the plugin asks the game (through VISE's verified built-in game functions, known as natives) where the player is: whether they are in a vehicle, in the driver's seat, or armed. Aircraft are also recognised by the game's vehicle class, as some helicopters are not recognised otherwise. The vehicle camera fix and the map and pause-menu detection read fixed locations in game build 1.0.2.1.
- **Input:** While the game window is active, the plugin intercepts the keys and mouse buttons bound in your configuration file using low-level Windows input capture, hiding them from the runner's own keyboard controls. Unbound keys (F10, F4, Alt+Tab, etc.) pass through normally.
- **Output:** It sends your inputs to the game through VISE's virtual controller (using the SDL3 and XInput bridges from VISE's `vise-mnk`).
- **Mouse movement stays with the runner** (`MouseLook = game`), so your runner's built-in mouse aim (such as cnf's 1:1 aim) keeps working. If your runner does not have mouse aim, setting `MouseLook = stick` makes the mouse act as the right controller stick instead.
- **Keyboard and controller together:** You can use a real controller alongside the keyboard. On SDL runners (cnf larp and its forks), the virtual controller works side-by-side with the real one, and the runner combines them. On XInput-only runners, VISE versions newer than 0.3.2 combine a real controller on slot 0 with the keys; on VISE 0.3.2, a plugged-in controller overrides the keys. The virtual controller stays connected when the plugin is inactive (menus, map, Alt+Tab), preventing "controller disconnected" pauses.
- **Hand-over:** The plugin stands aside automatically while the game's map or pause menu is open, when you open the VISE menu, or when you switch away from the game window.

---

## Requirements and troubleshooting

> [!IMPORTANT]
> - **Game 1.0.2.1 only.** VISE identifies the game exe by its build number. On any other build, VISE's game functions and the `VehicleCamera` hook stay off, which also disables the `[Driving]`, `[Flying]` and `[Unarmed]` layers.
> - **VISE 0.3.1 or newer** (plugin interface 1.1). It must be installed in the same folder the runner's exe starts from, so the game loads VISE's `xinput1_4.dll`.
> - **Windows 10 or 11, 64-bit.** No extra software or runtimes are needed.

> [!WARNING]
> **Stock cnf `bindings.ini`:** Do not put `[sections]`, mouse wheel keys or `AdsSensitivity` into the runner's `bindings.ini`. If the runner sees an unfamiliar line, it disables mouse and keyboard controls completely and writes "bindings.ini does not read" in its log.

- **Output:** Keys changed by a layer are sent to the game through VISE's virtual controller. This uses SDL3 on runners that include `SDL3.dll` (cnf larp and its forks), and XInput on others. If `vise.log` says `output: none yet`, the runner is not reading either system, and the plugin will leave your keys untouched.
- **Runners that already have context layers, `AdsSensitivity` or `VehicleCamera`** (VIctory-based builds): You do not need this plugin on those builds. If you use it anyway, keep `AdsSensitivity = 1` in `vise-ctx.ini`, otherwise both sensitivity settings will multiply together. The plugin's camera hook will detect that the runner already modified the camera and will stay off automatically.
- **Missing `bindings.ini` for the runner:** `Keys = layers` requires the runner's own mouse and keyboard controls to be active. If you start cnf larp or Gimzzy V4 without a `bindings.ini` file (or larpcity / dilih with `LARP_CONTROLS=pad`), the plugin automatically switches to `Keys = all` and `MouseLook = stick` (and logs this in `vise.log`). Without this fallback, the runner's built-in default keys would permanently shut off the first time the virtual controller sent an input.
- **Keyboard layouts:** Keys are read using Windows key codes. On AZERTY or QWERTZ keyboards, `W` refers to the key physically labelled W regardless of where it is located, matching how the runner's `bindings.ini` works.
- **Antivirus:** Because the plugin captures keyboard and mouse inputs and modifies one internal game function, antivirus heuristic scanners might flag it. The full source code is available here if you want to inspect it and build it yourself.
- **Check `vise.log`** for `[vise-ctx]` entries showing the version and credit, `output: ...`, `VehicleCamera: ...` and `AdsSensitivity: ...`.

---

## The configuration file (`plugins/vise-ctx.ini`)

This file uses the exact same format as larp's `bindings.ini`, so you can copy and paste your existing bindings right in. Settings meant only for the larp exe (`NativeAim`, `AimSensitivity`, `MenuMouse`, `Prompts`, `VehicleCamera`) are safely ignored if present.

```ini
Control = Key, Key        # several keys: commas
B = H | long              # | tap, | long (held at least LongPressMs), | toggle
[Driving]                 # [Aiming] [Driving] [Flying] [Unarmed]
RT = W
```

### Settings

| Setting | Values | Default |
|---|---|---|
| `Keys` | `layers` / `all` | `layers` (`all` when `MouseLook = stick`) |
| `MouseLook` | `game` / `stick` | `game` |
| `VehicleCamera` | `auto` (recentre 1.5 s after the mouse stops) / `off` (never) / `on` (the game's own) | `auto` |
| `AdsSensitivity` | aim speed while aiming on foot (0.05-4); also scales a cnf-based runner's own 1:1 aim | `1` |
| `Sensitivity`, `InvertY` | numbers / `0`/`1`, stick look only | |
| `SprintMode` | `click` / `hold` / `tap` / `holda` | `click` |
| `LongPressMs` | 100–3000 | `600` |
| `Enabled` | `1` / `0` | `1` |

You can also place `Sensitivity` inside a specific `[layer]`. `YieldToPad` (from version 0.1.0) is still accepted in the file, though it does nothing.

<details>
<summary><strong>Controls and key names reference</strong></summary>

- **Controls:** `A B X Y LB RB LS RS Menu View DpadUp DpadDown DpadLeft DpadRight LT RT MoveUp MoveDown MoveLeft MoveRight LookUp LookDown LookLeft LookRight`, plus `Sprint`.
- **Keys:**
  - Letters and numbers
  - `Space Enter Shift Ctrl Alt Tab Esc Backspace Up Down Left Right`, or specific left/right keys: `LShift RShift LCtrl RCtrl LAlt RAlt`
  - `F1`–`F24`, `Num0`–`Num9`, `PgUp PgDn Home End Insert Delete` and punctuation names
  - `Mouse1` (left click), `Mouse2` (right click), `Mouse3` (middle/wheel click), `Mouse4`/`Mouse5` (side buttons)
  - `WheelUp WheelDown WheelLeft WheelRight`
  - Raw Windows key codes such as `0x68`

</details>

---

## Not (yet) possible from a plugin

> [!NOTE]
> - **On-screen button prompts:** In-game prompts will still show Xbox controller buttons. Showing keyboard icons requires support from the runner itself (which some larp builds have).
> - **Aim key detection:** The `[Aiming]` layer activates whenever you hold down the key bound to LT, rather than checking if your character is actually aiming in-game.

---

## Build

To compile the plugin from source, you need Visual Studio 2022 or 2026 (with the C++ workload) and CMake ≥ 3.24. Clone a VISE version newer than 0.3.2; the plugin uses the XInput bridge's merge mode from letilav0/VISE#94.

```
git clone https://github.com/letilav0/VISE third_party/VISE
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

This creates `build/Release/vise-ctx.asi`. The file is standalone and does not require a VC++ redistributable runtime to be installed.

---

## Licence and credits

**vise-ctx by Claud711 - https://github.com/Claud711/vise-context-controls**

Licensed under GPL-3.0-or-later (see `LICENSE`), with additional terms under GPL-3.0 section 7 (see `NOTICE.md`):
- If you share this plugin or a modified version of it, you must keep this credit.
- If you modify it, clearly mark your version as changed and do not present it as the original.

While the GPL licence allows anyone to sell copies, anyone who does so must also provide the source code under the same licence, ensuring it always remains available for free.

Every compiled build embeds the identifier `vise-ctx-origin:74f7bba0-08d8-4cc8-b57e-cd0e3c28f298` (along with Claud711 in the file's Properties > Details tab) so copies can be recognised.

- **Bindings format, layer rules, sprint and key modes:** Based on the mouse-and-keyboard code from the VIctory larp build, which is based on cnf larp (GPL-3.0).
- **Key modes:** Inspired by larp-dilih's `controls.ini` (GPL-3.0).
- **Context detection:** Uses built-in game functions (natives) catalogued by VISE.
- **Virtual controller bridges:** Uses VISE's `vise-mnk` (MIT), pulled from the VISE repository when building.
