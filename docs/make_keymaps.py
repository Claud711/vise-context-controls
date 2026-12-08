"""Draws docs/keys-<layer>.svg from examples/vise-ctx.ini: a keyboard and a mouse with the keys a
layer re-binds highlighted, and a legend of what each does. Run: python docs/make_keymaps.py"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
INI = (ROOT / "examples" / "vise-ctx.ini").read_text(encoding="utf-8")

# What each pad control does in each layer (the game's meaning, for the legend).
MEANING = {
    "Aiming": {"DpadUp": "scope zoom in", "DpadDown": "scope zoom out"},
    "Driving": {"RT": "gas", "LT": "brake / reverse", "RB": "drive-by shooting", "LB": "holster / loadout",
                "MoveDown": "lean back (wheelie on bikes)", "MoveUp": "lean forward"},
    "Flying": {"RT": "throttle up", "LT": "throttle down", "X": "yaw left", "B": "yaw right",
               "MoveUp": "pitch: nose down", "MoveDown": "pitch: nose up", "MoveLeft": "roll left",
               "MoveRight": "roll right", "LS": "landing gear", "RB": "shoot", "LB": "holster / loadout"},
}
TITLE = {"Aiming": "On foot, aim key (right mouse) held", "Driving": "Driver's seat: car, boat or bike",
         "Flying": "Pilot's seat: plane or helicopter"}

# Key names in the ini -> key id on the drawing.
ALIAS = {"SHIFT": "LSHIFT", "CTRL": "LCTRL", "ALT": "LALT", "0XA0": "LSHIFT", "0XA2": "LCTRL",
         "MOUSE1": "M1", "MOUSE2": "M2", "MOUSE3": "M3", "WHEELUP": "WU", "WHEELDOWN": "WD"}


def layer(name):
    m = re.search(r"(?ms)^\[" + name + r"\]\s*$(.*?)(?=^\[|\Z)", INI)
    out = []
    for line in m.group(1).splitlines():
        line = line.split("#")[0].strip()
        if "=" not in line:
            continue
        ctrl, keys = (p.strip() for p in line.split("=", 1))
        for k in keys.split("|")[0].split(","):
            k = k.strip().upper()
            out.append((ALIAS.get(k, k), ctrl, k))
    return out


U = 46  # key unit, px
ROWS = [
    [("ESC", "Esc", 1)] + [(c, c, 1) for c in "1234567890"],
    [("TAB", "Tab", 1.5)] + [(c, c, 1) for c in "QWERTYUIOP"],
    [("CAPS", "Caps", 1.75)] + [(c, c, 1) for c in "ASDFGHJKL"],
    [("LSHIFT", "Shift", 2.25)] + [(c, c, 1) for c in "ZXCVBNM"],
    [("LCTRL", "Ctrl", 1.5), ("WIN", "Win", 1.25), ("LALT", "Alt", 1.25), ("SPACE", "Space", 5.5)],
]

BG, KEY, KEY_EDGE, TXT, DIM = "#1f2328", "#2d333b", "#444c56", "#e6edf3", "#768390"
HI, HI_EDGE, HI_TXT = "#f0883e", "#ffa657", "#1f2328"


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def draw(name):
    binds = layer(name)
    hi, shown = {}, {}
    for key, ctrl, token in binds:
        hi.setdefault(key, []).append(MEANING[name].get(ctrl, ctrl))
        if token in ("SHIFT", "CTRL", "ALT"):
            shown[key] = token.capitalize()  # either side
    parts = []
    x0, y0 = 24, 64
    # keyboard
    for r, row in enumerate(ROWS):
        x = x0 + (0, 0.25, 0.5, 0.75, 0)[r] * U * 0
        for kid, label, w in row:
            on = kid in hi
            ww = w * U - 6
            parts.append(f'<rect x="{x:.0f}" y="{y0 + r * U:.0f}" width="{ww:.0f}" height="{U - 6}" rx="7" '
                         f'fill="{HI if on else KEY}" stroke="{HI_EDGE if on else KEY_EDGE}" stroke-width="1.5"/>')
            parts.append(f'<text x="{x + ww / 2:.0f}" y="{y0 + r * U + 26:.0f}" text-anchor="middle" '
                         f'font-size="{14 if len(label) > 1 else 16}" font-weight="{700 if on else 400}" '
                         f'fill="{HI_TXT if on else TXT}">{esc(label)}</text>')
            x += w * U
    kb_w = 11.5 * U
    # mouse
    mx, my = x0 + kb_w + 30, y0 + 10
    m1, m2, wheel = "M1" in hi, "M2" in hi, ("WU" in hi or "WD" in hi or "M3" in hi)
    parts.append(f'<rect x="{mx}" y="{my}" width="96" height="160" rx="46" fill="{KEY}" stroke="{KEY_EDGE}" stroke-width="1.5"/>')
    parts.append(f'<path d="M{mx + 2},{my + 62} L{mx + 2},{my + 46} A44,44 0 0 1 {mx + 46},{my + 2} L{mx + 46},{my + 62} Z" '
                 f'fill="{HI if m1 else KEY}" stroke="{HI_EDGE if m1 else KEY_EDGE}" stroke-width="1.5"/>')
    parts.append(f'<path d="M{mx + 50},{my + 62} L{mx + 50},{my + 2} A44,44 0 0 1 {mx + 94},{my + 46} L{mx + 94},{my + 62} Z" '
                 f'fill="{HI if m2 else KEY}" stroke="{HI_EDGE if m2 else KEY_EDGE}" stroke-width="1.5"/>')
    parts.append(f'<rect x="{mx + 41}" y="{my + 18}" width="14" height="30" rx="7" fill="{HI if wheel else "#545d68"}" '
                 f'stroke="{HI_EDGE if wheel else KEY_EDGE}" stroke-width="1.5"/>')
    parts.append(f'<text x="{mx + 24}" y="{my + 84}" text-anchor="middle" font-size="12" fill="{DIM}">L</text>')
    parts.append(f'<text x="{mx + 72}" y="{my + 84}" text-anchor="middle" font-size="12" fill="{DIM}">R</text>')
    # legend
    lx = mx + 130
    names = {"M1": "Left mouse", "M2": "Right mouse", "M3": "Wheel click", "WU": "Wheel up", "WD": "Wheel down",
             "LSHIFT": "Left Shift", "LCTRL": "Left Ctrl", "LALT": "Left Alt", "SPACE": "Space", "TAB": "Tab"}
    order = [k for r in ROWS for k, _, _ in r] + ["M1", "M2", "M3", "WU", "WD"]
    items = sorted(hi.items(), key=lambda kv: order.index(kv[0]) if kv[0] in order else 99)
    for i, (k, what) in enumerate(items):
        y = y0 + 18 + i * 24
        parts.append(f'<rect x="{lx}" y="{y - 13}" width="10" height="10" rx="2" fill="{HI}"/>')
        parts.append(f'<text x="{lx + 18}" y="{y - 3}" font-size="14" font-weight="700" fill="{TXT}">'
                     f'{esc(shown.get(k, names.get(k, k)))}</text>')
        parts.append(f'<text x="{lx + 118}" y="{y - 3}" font-size="14" fill="{TXT}">{esc(", ".join(what))}</text>')
    width = lx + 330
    height = max(y0 + 5 * U, y0 + 18 + len(items) * 24) + 34
    head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" '
            f'font-family="Segoe UI, Helvetica, Arial, sans-serif">'
            f'<rect width="{width}" height="{height}" rx="14" fill="{BG}"/>'
            f'<text x="24" y="38" font-size="19" font-weight="700" fill="{TXT}">[{name}]</text>'
            f'<text x="{24 + 14 * (len(name) + 2) + 10}" y="38" font-size="15" fill="{DIM}">{esc(TITLE[name])}</text>')
    foot = (f'<text x="24" y="{height - 14}" font-size="12" fill="{DIM}">Highlighted: keys this layer re-binds. '
            f'Every other key keeps its normal job. From examples/vise-ctx.ini.</text></svg>')
    (ROOT / "docs" / f"keys-{name.lower()}.svg").write_text(head + "".join(parts) + foot, encoding="utf-8", newline="\n")
    return items


for n in ("Driving", "Flying", "Aiming"):
    print(n, draw(n))
