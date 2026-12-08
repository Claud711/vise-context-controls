# vise-ctx: contextual mouse & keyboard controls for GTA VI (VISE plugin)

A [VISE](https://github.com/letilav0/VISE) plugin that gives GTA VI (Xbox build **1.0.2.1** on a
larp-based PC runner) **GTA V-style keyboard and mouse controls with context layers**: keys that
change job depending on what you are doing.

| Layer | When | Example (default file) |
|---|---|---|
| base | always | WASD move, Space jump, F enter vehicle, R melee/reload, Q cover, Tab weapon wheel, T phone, M map |
| `[Aiming]` | on foot, aim key (LT) held | mouse wheel = scope zoom |
| `[Driving]` | driver's seat of a car, boat or bike | W gas, S brake/reverse, left mouse drive-by, Shift lean back (wheelie on bikes) |
| `[Flying]` | pilot's seat of a plane or helicopter | W/S throttle, A/D roll, left Shift/Ctrl pitch, Q/E yaw, G landing gear |
| `[Unarmed]` | on foot, no weapon in hand | left mouse = punch |

Keys a layer doesn't mention keep their normal job. While the weapon wheel's key is held (the
base layout's `LB`, Tab by default), the layers step aside, so Q / E cycle the wheel in a plane too. Keyboard keys held while you get in or out change job at once: walk to a car holding W and W is
the gas as soon as you sit in it, and still walking when you step out. Mouse buttons held through
a change of context do nothing until you let go, so there is no surprise shot.

Because it is a plugin, it **does not need a recompiled exe**: it works with any runner VISE
supports (cnf larp, larpcity, Gimzzy, dilih and the others), as long as the game is 1.0.2.1.

> **Status: 0.4.0, experimental.** Tested in game on stock cnf larp (67a25de) with VISE 0.3.1:
> the context switching (on foot, aiming, driving), `Keys = layers` on top of the runner's own
> mouse & keyboard, the aiming wheel, `AdsSensitivity` on the runner's 1:1 aim and
> `VehicleCamera = auto` work. Standing aside on the map and the bike wheelie (Shift) are new in
> 0.3.1 and not yet tested in game. Please report what works and what doesn't in the issues.

## How it works

- **Context:** every frame it asks the game, through VISE's verified natives, where the player is.
  It checks whether the player is in a vehicle and in the driver's seat, whether that vehicle is a
  plane or helicopter, and whether the player is armed. It reads no memory offsets.
- **Input:** it takes the keys and mouse buttons your file binds away from the runner, using
  low-level hooks and only while the game window has focus, so the runner's own keyboard mapping
  never sees them. Unbound keys (F10, F4, Alt+Tab…) pass through untouched.
- **Output:** it drives VISE's virtual controller (the SDL3 and XInput bridges of VISE's
  `vise-mnk`).
- **Mouse movement stays the runner's** (`MouseLook = game`), so a runner's own mouse aim (cnf's
  1:1 aim, for example) keeps working. `MouseLook = stick` turns the mouse into the right stick
  instead, for runners without mouse aim.
- **Keyboard and controller together:** a real controller keeps working alongside the keyboard.
  On SDL runners (cnf larp and its forks) the virtual controller sits beside the real one and the
  runner joins them. On XInput-only runners the real pad on slot 0 is merged into the virtual one.
- **Hand-over:** it stands down while the VISE menu is open and when the game loses focus.

## Install

1. Install VISE into your runner's `bin` folder (its `Install-VISE.cmd`, see the VISE README).
2. Move `plugins\vise-mnk.asi` to `plugins\.disabled\`: VISE's own keyboard plugin would drive the
   same virtual controller.
3. Copy `vise-ctx.asi` into `plugins\`.
4. Start the game once. It writes `plugins\vise-ctx.ini` with the default GTA V-style layout.
   Edit it to taste; it reloads by itself when saved.
5. Check `vise.log` next to the exe for `[vise-ctx]` lines (`loaded vise-ctx.ini: layers …`).

### Runner notes

- **cnf larp and its forks (recommended):** keep the runner's `bindings.ini` with your base layout,
  and use `Keys = layers` with `MouseLook = game`. The runner then plays the normal keys, aims 1:1
  and handles the pointer and menus as usual. The plugin only takes the keys a layer re-binds, and
  only in that context (W is gas only while driving, for example). Stock runners reject
  `[sections]` and unknown lines in their `bindings.ini`, so the layers go only in `vise-ctx.ini`.
- **Runners without their own mouse & keyboard:** `Keys = all` and `MouseLook = stick`. The plugin
  then plays every key and turns the mouse into the right stick, which is less direct than a
  runner's 1:1 aim.
- **Other runners:** if a runner still reacts to keys you bound, tell us which one in the issues.

## Requirements and troubleshooting

- **Game 1.0.2.1 only.** VISE matches the game exe by its build. On any other build VISE's natives
  and the `VehicleCamera` hook stay off, and so do the `[Driving]`, `[Flying]` and `[Unarmed]`
  layers.
- **VISE 0.3.1 or newer** (plugin interface 1.1), installed in the folder the runner's exe
  starts from, so that its `xinput1_4.dll` is the one loaded.
- **Windows 10 or 11, 64-bit.** No other runtime is needed.
- **Output:** the keys a layer re-binds reach the game through VISE's virtual controller. That is
  SDL3 on runners that ship `SDL3.dll` (cnf larp and its forks), XInput otherwise. If
  `vise.log` says `output: none yet`, the runner reads neither, and the plugin leaves your keys
  alone.
- **Runners that already have context layers, `AdsSensitivity` or `VehicleCamera`**
  (VIctory-based builds): you don't need this plugin there. If you use it anyway, leave
  `AdsSensitivity = 1` in `vise-ctx.ini`, or the two multiply. The camera hook sees that the
  runner hooked the call first and stays off.
- **No `bindings.ini` for the runner:** `Keys = layers` needs the runner's own mouse & keyboard.
  On a larp-based runner started without one, the plugin switches to `Keys = all` with
  `MouseLook = stick` by itself, and says so in `vise.log`. Without that, the runner's built-in key
  table would switch off for good the first time the virtual controller pressed something.
- **Stock cnf `bindings.ini`:** no `[sections]`, no wheel keys and no `AdsSensitivity` in it. The
  runner turns mouse and keyboard off over a line it doesn't know, and says so in its log with
  "bindings.ini does not read".
- **Keyboard layouts:** keys are Windows key codes. On AZERTY or QWERTZ, `W` is the key labelled
  W wherever it sits, as in the runner's own `bindings.ini`.
- **Antivirus:** the plugin uses keyboard and mouse hooks and patches one game call, so a
  heuristic scanner may flag it. The source is here to check and build yourself.
- **Check `vise.log`** for the `[vise-ctx]` lines: the version and credit, `output: ...`,
  `VehicleCamera: ...` and `AdsSensitivity: ...`.

## The file (`plugins/vise-ctx.ini`)

It uses the same format as larp's `bindings.ini`, so you can paste yours in. Lines that only the
larp exe uses (`NativeAim`, `AimSensitivity`, `MenuMouse`, `Prompts`, `VehicleCamera`) are
accepted and ignored.

```ini
Control = Key, Key        # several keys: commas
B = H | long              # | tap, | long (held at least LongPressMs), | toggle
[Driving]                 # [Aiming] [Driving] [Flying] [Unarmed]
RT = W
```

- **Controls:** `A B X Y LB RB LS RS Menu View DpadUp DpadDown DpadLeft DpadRight LT RT
  MoveUp MoveDown MoveLeft MoveRight LookUp LookDown LookLeft LookRight`, plus `Sprint`.
- **Keys:**
  - letters and digits
  - `Space Enter Shift Ctrl Alt Tab Esc Backspace Up Down Left Right`, and one side only:
    `LShift RShift LCtrl RCtrl LAlt RAlt`
  - `F1`–`F24`, `Num0`–`Num9`, `PgUp PgDn Home End Insert Delete` and punctuation names
  - `Mouse1` (left), `Mouse2` (right), `Mouse3` (wheel click), `Mouse4`/`Mouse5` (side buttons)
  - `WheelUp WheelDown WheelLeft WheelRight`
  - Windows key codes like `0x68`
- **Settings:**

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

  `Sensitivity` can also go inside a layer. `YieldToPad` (0.1.0) is accepted and ignored.

## Not (yet) possible from a plugin

- **On-screen prompt icons:** prompts keep showing Xbox buttons. Keyboard key icons on prompts
  need runner support (some larp builds have it).
- **Aim key detection:** "aiming" means the key bound to LT is held, not the game's own aim
  state.

## Build

You need Visual Studio 2022 or 2026 (C++ workload) and CMake ≥ 3.24.

```
git clone https://github.com/letilav0/VISE third_party/VISE
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

The output is `build/Release/vise-ctx.asi`. It is self-contained: it needs no VC++ runtime.

## Licence and credits

**vise-ctx by Claud711 - https://github.com/Claud711/vise-context-controls**

GPL-3.0-or-later (see `LICENSE`), with additional terms under GPL-3.0 section 7 (see
`NOTICE.md`):
- If you share it or a changed version, keep this credit.
- Mark a changed version as changed, and don't present it as the original.

The GPL lets anyone sell it, but whoever does must hand over the source under the same licence,
so it can always be had for free.

Every build carries the marker `vise-ctx-origin:74f7bba0-08d8-4cc8-b57e-cd0e3c28f298` (and
Claud711 in its Properties > Details), so copies can be recognised.

- **Bindings format, layer rules, sprint and key modes:** follow the mouse-and-keyboard code of
  the VIctory larp build, which is cnf larp-based (GPL-3.0).
- **Key modes:** after larp-dilih's `controls.ini` (GPL-3.0).
- **Context detection:** uses natives catalogued by VISE.
- **Virtual controller bridges:** VISE's `vise-mnk` (MIT), used from the VISE checkout at build
  time.
