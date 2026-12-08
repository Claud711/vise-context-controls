// vise-ctx: contextual mouse & keyboard controls for GTA VI (1.0.2.1) as a VISE plugin.
// Copyright (C) 2026 Claud711 - https://github.com/Claud711/vise-context-controls
// SPDX-License-Identifier: GPL-3.0-or-later
// Additional terms (GPL-3.0 section 7): keep the credit, mark changed copies. See NOTICE.md.
// Portable core: bindings.ini parsing, context layers and the virtual pad they make.
// No Windows or VISE types here, so the unit tests build anywhere.
//
// The bindings format, the layer rules and the sprint / key-mode behaviour follow the
// mouse-and-keyboard code of the VIctory larp build (GPL-3.0); key modes after
// larp-dilih's controls.ini (GPL-3.0).
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace vctx {

// XInput button bits (XINPUT_GAMEPAD layout).
inline constexpr std::uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008;
inline constexpr std::uint16_t kMenu = 0x0010, kView = 0x0020, kLS = 0x0040, kRS = 0x0080;
inline constexpr std::uint16_t kLB = 0x0100, kRB = 0x0200, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;

struct Pad {
    std::uint16_t buttons = 0;
    std::uint8_t lt = 0, rt = 0;
    std::int16_t lx = 0, ly = 0, rx = 0, ry = 0;
    bool operator==(const Pad&) const = default;
};

// Pseudo virtual keys for the wheel (unassigned VK codes).
inline constexpr std::uint8_t kWheelUp = 0x0E, kWheelDown = 0x0F, kWheelLeft = 0x0A, kWheelRight = 0x0B;
inline constexpr bool is_pseudo_key(std::uint8_t vk) { return vk == kWheelUp || vk == kWheelDown || vk == kWheelLeft || vk == kWheelRight; }

inline bool is_wheel(std::uint8_t vk) {
    return vk == kWheelUp || vk == kWheelDown || vk == kWheelLeft || vk == kWheelRight;
}
inline bool is_mouse_button(std::uint8_t vk) { return vk == 1 || vk == 2 || vk == 4 || vk == 5 || vk == 6; }

namespace detail {
inline std::string trim(std::string_view s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}
inline std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline bool ieq(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
inline std::vector<std::string> split(std::string_view s, char sep) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == sep) {
            out.push_back(trim(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    return out;
}
inline std::optional<float> number(std::string_view s) {
    const std::string t = trim(s);
    if (t.empty()) return std::nullopt;
    char* end = nullptr;
    const float v = std::strtof(t.c_str(), &end);
    if (end == t.c_str() || *end != '\0' || !std::isfinite(v)) return std::nullopt;
    return v;
}
inline std::optional<bool> flag(std::string_view s) {
    const std::string t = upper(trim(s));
    if (t == "1" || t == "ON" || t == "TRUE" || t == "YES") return true;
    if (t == "0" || t == "OFF" || t == "FALSE" || t == "NO") return false;
    return std::nullopt;
}
} // namespace detail

// A key name of bindings.ini as a virtual key (or a wheel pseudo key).
inline std::optional<std::uint8_t> key(std::string_view raw) {
    const std::string n = detail::upper(detail::trim(raw));
    if (n.size() == 1 && std::isalnum(static_cast<unsigned char>(n[0]))) return static_cast<std::uint8_t>(n[0]);
    if (n.rfind("0X", 0) == 0 && n.size() > 2) {
        char* end = nullptr;
        const unsigned long v = std::strtoul(n.c_str() + 2, &end, 16);
        if (*end == '\0' && v > 0 && v < 255) return static_cast<std::uint8_t>(v);
        return std::nullopt;
    }
    auto digits = [](std::string_view s) -> std::optional<int> {
        if (s.empty() || s.size() > 2) return std::nullopt;
        for (char c : s) if (!std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
        return std::atoi(std::string(s).c_str());
    };
    if (n.size() > 1 && n[0] == 'F') {
        if (auto f = digits(std::string_view(n).substr(1)); f && *f >= 1 && *f <= 24) return static_cast<std::uint8_t>(0x70 + *f - 1);
    }
    if (n.rfind("NUM", 0) == 0) {
        if (auto d = digits(std::string_view(n).substr(3)); d && *d <= 9) return static_cast<std::uint8_t>(0x60 + *d);
    }
    static const std::map<std::string, std::uint8_t> names = {
        {"CAPSLOCK", 0x14}, {"CAPS", 0x14}, {"PGUP", 0x21}, {"PAGEUP", 0x21}, {"PGDN", 0x22}, {"PAGEDOWN", 0x22},
        {"END", 0x23}, {"HOME", 0x24}, {"INSERT", 0x2D}, {"INS", 0x2D}, {"DELETE", 0x2E}, {"DEL", 0x2E},
        {"SEMICOLON", 0xBA}, {"EQUALS", 0xBB}, {"COMMA", 0xBC}, {"MINUS", 0xBD}, {"PERIOD", 0xBE}, {"SLASH", 0xBF},
        {"BACKQUOTE", 0xC0}, {"GRAVE", 0xC0}, {"LBRACKET", 0xDB}, {"BACKSLASH", 0xDC}, {"RBRACKET", 0xDD}, {"QUOTE", 0xDE},
        {"MOUSE1", 1}, {"MOUSE2", 2}, {"MOUSE3", 4}, {"MOUSE4", 5}, {"MOUSE5", 6},
        {"WHEELUP", kWheelUp}, {"WHEELDOWN", kWheelDown}, {"WHEELLEFT", kWheelLeft}, {"WHEELRIGHT", kWheelRight},
        {"BACKSPACE", 8}, {"TAB", 9}, {"ENTER", 13}, {"SHIFT", 16}, {"CTRL", 17}, {"ALT", 18}, {"LSHIFT", 0xA0}, {"RSHIFT", 0xA1}, {"LCTRL", 0xA2}, {"RCTRL", 0xA3}, {"LALT", 0xA4}, {"RALT", 0xA5}, {"ESC", 27},
        {"SPACE", 32}, {"LEFT", 37}, {"UP", 38}, {"RIGHT", 39}, {"DOWN", 40},
    };
    if (auto it = names.find(n); it != names.end()) return it->second;
    return std::nullopt;
}

// Outputs: buttons by name, axes by index.
struct NamedButton { const char* name; std::uint16_t bit; };
inline constexpr std::array<NamedButton, 14> kButtons = {{
    {"A", kA}, {"B", kB}, {"X", kX}, {"Y", kY}, {"LB", kLB}, {"RB", kRB}, {"LS", kLS}, {"RS", kRS},
    {"Menu", kMenu}, {"View", kView}, {"DpadUp", kUp}, {"DpadDown", kDown}, {"DpadLeft", kLeft}, {"DpadRight", kRight},
}};
enum Axis : std::uint8_t { LT, RT, MoveLeft, MoveRight, MoveDown, MoveUp, LookLeft, LookRight, LookDown, LookUp, AxisCount };
inline constexpr std::array<const char*, AxisCount> kAxes = {
    "LT", "RT", "MoveLeft", "MoveRight", "MoveDown", "MoveUp", "LookLeft", "LookRight", "LookDown", "LookUp"};

enum class Mode { Held, Tap, Long, Toggle };
inline std::optional<Mode> parse_mode(std::string_view s) {
    const std::string t = detail::upper(detail::trim(s));
    if (t == "HELD" || t == "HOLD") return Mode::Held;
    if (t == "TAP") return Mode::Tap;
    if (t == "LONG") return Mode::Long;
    if (t == "TOGGLE") return Mode::Toggle;
    return std::nullopt;
}

enum class SprintMode { Click, HoldLs, TapA, HoldA };
inline std::optional<SprintMode> parse_sprint(std::string_view s) {
    const std::string t = detail::upper(detail::trim(s));
    if (t == "CLICK") return SprintMode::Click;
    if (t == "HOLD" || t == "HOLDLS") return SprintMode::HoldLs;
    if (t == "TAP" || t == "TAPA") return SprintMode::TapA;
    if (t == "HOLDA") return SprintMode::HoldA;
    return std::nullopt;
}

enum class MouseLook { Game, Stick };

struct Layer {
    std::vector<std::pair<std::uint8_t, std::uint16_t>> buttons;
    std::array<std::vector<std::uint8_t>, AxisCount> axes{};
    std::optional<float> sensitivity;
    bool empty() const {
        if (!buttons.empty() || sensitivity) return false;
        for (const auto& a : axes) if (!a.empty()) return false;
        return true;
    }
    bool binds(std::uint8_t vk) const {
        for (const auto& b : buttons) if (b.first == vk) return true;
        for (const auto& a : axes) if (std::find(a.begin(), a.end(), vk) != a.end()) return true;
        return false;
    }
};

inline constexpr std::array<const char*, 4> kLayers = {"Aiming", "Driving", "Flying", "Unarmed"};

// Output of a line: a button bit, or an axis (bit 0x10000 + index).
using Out = std::uint32_t;
inline Out out_button(std::uint16_t bit) { return bit; }
inline Out out_axis(std::uint8_t axis) { return 0x10000u + axis; }

// The vehicle camera's auto-centre: auto = held off for 1.5 s after the mouse last moved,
// off = never (the camera stays where the mouse left it), on = the game's own.
enum class VehicleCamera : std::uint8_t { Auto, Off, On };

struct Bindings {
    Layer base;
    std::array<Layer, 4> layers{};
    // Modes other than held, by (scope, key, output); scope 0 = base, 1..4 = layer index + 1.
    std::map<std::tuple<std::uint8_t, std::uint8_t, Out>, Mode> modes;
    std::uint32_t long_press_ms = 600;
    std::vector<std::uint8_t> sprint;
    SprintMode sprint_mode = SprintMode::Click;
    float sensitivity = 0.135f;    // stick look: stick per count per 8 ms (MouseLook = stick)
    float ads = 1.0f;              // look multiplier while LT held on foot
    bool invert_y = false;
    MouseLook mouse_look = MouseLook::Game;
    // Keys = layers: only the keys a context layer re-binds are taken (while in that context);
    // the runner's own mouse & keyboard (its bindings.ini) does everything else. Keys = all:
    // this plugin plays every bound key itself (runners without their own keyboard mapping).
    bool layers_only = false;
    VehicleCamera vehicle_camera = VehicleCamera::Auto;
    bool enabled = true;
    std::array<bool, 256> bound{}; // every key any line binds

    std::optional<Mode> mode_of(std::uint8_t scope, std::uint8_t vk, Out out) const {
        auto it = modes.find({scope, vk, out});
        if (it == modes.end()) return std::nullopt;
        return it->second;
    }
};

struct ParseResult {
    std::optional<Bindings> bindings;
    std::string error;            // first error, "line N: text"
    std::vector<std::string> ignored; // lines of the larp exe's format this plugin does not use
};

inline ParseResult parse(std::string_view file) {
    bool keys_set = false;
    using namespace detail;
    ParseResult r;
    Bindings b;
    if (file.size() >= 3 && static_cast<unsigned char>(file[0]) == 0xEF && static_cast<unsigned char>(file[1]) == 0xBB &&
        static_cast<unsigned char>(file[2]) == 0xBF)
        file.remove_prefix(3);
    int section = -1;
    std::size_t line_no = 0, pos = 0;
    auto fail = [&](const std::string& text) {
        r.error = "line " + std::to_string(line_no) + ": " + text;
        return r;
    };
    while (pos <= file.size()) {
        std::size_t nl = file.find('\n', pos);
        if (nl == std::string_view::npos) nl = file.size();
        std::string_view raw = file.substr(pos, nl - pos);
        pos = nl + 1;
        ++line_no;
        if (auto hash = raw.find_first_of("#;"); hash != std::string_view::npos) raw = raw.substr(0, hash);
        const std::string line = trim(raw);
        if (line.empty()) {
            if (nl == file.size()) break;
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            const std::string name = trim(std::string_view(line).substr(1, line.size() - 2));
            section = -2;
            for (std::size_t i = 0; i < kLayers.size(); ++i)
                if (ieq(name, kLayers[i])) section = static_cast<int>(i);
            if (section == -2) {
                if (ieq(name, "vise-ctx") || ieq(name, "Plugin")) { section = -1; continue; }
                return fail(line);
            }
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) return fail(line);
        const std::string out = trim(std::string_view(line).substr(0, eq));
        std::string input = trim(std::string_view(line).substr(eq + 1));
        Mode mode = Mode::Held;
        if (auto bar = input.find('|'); bar != std::string::npos) {
            auto m = parse_mode(std::string_view(input).substr(bar + 1));
            if (!m) return fail(line);
            mode = *m;
            input = trim(std::string_view(input).substr(0, bar));
        }
        // Settings.
        if (section < 0) {
            if (ieq(out, "Sensitivity")) { auto v = number(input); if (!v || *v <= 0) return fail(line); b.sensitivity = *v; continue; }
            if (ieq(out, "AdsSensitivity")) { auto v = number(input); if (!v) return fail(line); b.ads = std::clamp(*v, 0.05f, 4.0f); continue; }
            if (ieq(out, "InvertY")) { auto v = flag(input); if (!v) return fail(line); b.invert_y = *v; continue; }
            if (ieq(out, "SprintMode")) { auto v = parse_sprint(input); if (!v) return fail(line); b.sprint_mode = *v; continue; }
            if (ieq(out, "LongPressMs")) { auto v = number(input); if (!v || *v < 100 || *v > 3000) return fail(line); b.long_press_ms = static_cast<std::uint32_t>(*v); continue; }
            if (ieq(out, "Keys")) {
                const std::string t = upper(input);
                if (t == "LAYERS") b.layers_only = true;
                else if (t == "ALL") b.layers_only = false;
                else return fail(line);
                keys_set = true;
                continue;
            }
            if (ieq(out, "MouseLook")) {
                const std::string t = upper(input);
                if (t == "GAME" || t == "RUNNER") b.mouse_look = MouseLook::Game;
                else if (t == "STICK") b.mouse_look = MouseLook::Stick;
                else return fail(line);
                continue;
            }
            // Old (0.1.0) setting: keyboard and controller now always work together.
            if (ieq(out, "YieldToPad")) { r.ignored.push_back(line); continue; }
            if (ieq(out, "Enabled")) { auto v = flag(input); if (!v) return fail(line); b.enabled = *v; continue; }
            // The larp exe's own settings: accepted so the same file works, not used here.
            if (ieq(out, "VehicleCamera")) {
                const std::string t = upper(input);
                if (t == "AUTO") b.vehicle_camera = VehicleCamera::Auto;
                else if (t == "OFF" || t == "0" || t == "FALSE") b.vehicle_camera = VehicleCamera::Off;
                else if (t == "ON" || t == "1" || t == "TRUE") b.vehicle_camera = VehicleCamera::On;
                else return fail(line);
                continue;
            }
            if (ieq(out, "NativeAim") || ieq(out, "AimSensitivity") || ieq(out, "MenuMouse") || ieq(out, "Prompts")) {
                r.ignored.push_back(line);
                continue;
            }
        } else {
            if (ieq(out, "Sensitivity")) { auto v = number(input); if (!v || *v <= 0) return fail(line); b.layers[section].sensitivity = *v; continue; }
            if (ieq(out, "AimSensitivity")) { r.ignored.push_back(line); continue; }
        }
        std::vector<std::uint8_t> keys;
        for (const auto& k : split(input, ',')) {
            auto vk = key(k);
            if (!vk) return fail(line);
            keys.push_back(*vk);
        }
        const std::uint8_t scope = static_cast<std::uint8_t>(section < 0 ? 0 : section + 1);
        Layer& layer = section < 0 ? b.base : b.layers[section];
        if (section < 0 && ieq(out, "Sprint")) {
            if (mode != Mode::Held) return fail(line);
            b.sprint.insert(b.sprint.end(), keys.begin(), keys.end());
            for (auto k : keys) b.bound[k] = true;
            continue;
        }
        std::optional<Out> output;
        for (const auto& nb : kButtons)
            if (ieq(out, nb.name)) {
                for (auto k : keys) layer.buttons.emplace_back(k, nb.bit);
                output = out_button(nb.bit);
            }
        if (!output) {
            for (std::size_t i = 0; i < kAxes.size(); ++i)
                if (ieq(out, kAxes[i])) {
                    layer.axes[i].insert(layer.axes[i].end(), keys.begin(), keys.end());
                    output = out_axis(static_cast<std::uint8_t>(i));
                }
        }
        if (!output) return fail(line);
        for (auto k : keys) {
            b.bound[k] = true;
            if (mode != Mode::Held) b.modes[{scope, k, *output}] = mode;
        }
    }
    // No Keys line (files from 0.1 / 0.2): layers on top of the runner's own mouse & keyboard,
    // unless the file turns the mouse into the stick (then the runner has no aim to sit on).
    if (!keys_set) b.layers_only = b.mouse_look == MouseLook::Game;
    r.bindings = std::move(b);
    return r;
}

enum class Seat { None, Driver, Pilot };
enum class Context { Base, Aiming, Driving, Flying, Unarmed };

inline const char* context_name(Context c) {
    switch (c) {
    case Context::Aiming: return "Aiming";
    case Context::Driving: return "Driving";
    case Context::Flying: return "Flying";
    case Context::Unarmed: return "Unarmed";
    default: return "Base";
    }
}
inline std::optional<std::size_t> layer_of(Context c) {
    switch (c) {
    case Context::Aiming: return 0;
    case Context::Driving: return 1;
    case Context::Flying: return 2;
    case Context::Unarmed: return 3;
    default: return std::nullopt;
    }
}

// Flying over Driving over Aiming over Unarmed over the base; a context holds only if its layer has lines.
inline Context context(const Bindings& b, Seat seat, bool aiming, std::optional<bool> unarmed) {
    if (seat == Seat::Pilot && !b.layers[2].empty()) return Context::Flying;
    if (seat == Seat::Driver && !b.layers[1].empty()) return Context::Driving;
    if (seat == Seat::None && aiming && !b.layers[0].empty()) return Context::Aiming;
    if (seat == Seat::None && unarmed == true && !b.layers[3].empty()) return Context::Unarmed;
    return Context::Base;
}

// Whose binding vk follows in ctx: layer index + 1, or 0 for the base.
inline std::uint8_t owner(const Bindings& b, Context ctx, std::uint8_t vk) {
    if (auto i = layer_of(ctx); i && b.layers[*i].binds(vk)) return static_cast<std::uint8_t>(*i + 1);
    return 0;
}

// Wheel notches as short presses of its pseudo keys, one after another.
class WheelQueue {
public:
    void scroll(int delta, std::uint8_t pos, std::uint8_t neg) {
        if (delta != 0 && rest_ != 0 && ((delta < 0) != (rest_ < 0))) { rest_ = 0; queue_.clear(); }
        rest_ += delta;
        while (rest_ >= 120) { rest_ -= 120; push(pos); }
        while (rest_ <= -120) { rest_ += 120; push(neg); }
    }
    // The key pressed now, if any.
    std::optional<std::uint8_t> poll(std::uint64_t now_ms) {
        if (now_key_ && now_ms < until_) return now_key_;
        if (now_key_) { now_key_.reset(); free_at_ = now_ms + kGap; }
        if (!queue_.empty() && now_ms >= free_at_) {
            now_key_ = queue_.front();
            queue_.erase(queue_.begin());
            until_ = now_ms + kPulse;
        }
        return now_key_;
    }
    void clear() { *this = WheelQueue{}; }
private:
    static constexpr std::uint64_t kPulse = 70, kGap = 40;
    void push(std::uint8_t k) { if (queue_.size() < 16) queue_.push_back(k); }
    int rest_ = 0;
    std::vector<std::uint8_t> queue_;
    std::optional<std::uint8_t> now_key_;
    std::uint64_t until_ = 0, free_at_ = 0;
};

struct StepInput {
    std::uint64_t now_ms = 0;
    std::function<bool(std::uint8_t)> held; // keys, mouse buttons and wheel pseudo keys
    Seat seat = Seat::None;
    std::optional<bool> unarmed;
    float mouse_dx = 0, mouse_dy = 0;       // counts since the last step (MouseLook = stick)
    float elapsed_s = 0.008f;
};

struct StepOutput {
    Pad pad;
    Context ctx = Context::Base;
};

// The pad the keys make, step by step (about every 8 ms).
class Engine {
public:
    // A held key starts over in the current context (no "rest until let go"): for keys handed
    // over when the player gets in or out of a vehicle.
    void take_over(std::uint8_t vk) { pressed_in_[vk] = 0; }
    void reset() {
        pressed_in_.fill(0);
        modal_.clear();
        sprint_since_.reset();
        vel_ = {0, 0};
        stick_ = {0, 0};
        last_motion_ms_.reset();
    }

    StepOutput step(const Bindings& b, const StepInput& in) {
        StepOutput o;
        const auto held = [&](std::uint8_t vk) { return in.held && in.held(vk); };
        bool aiming = false;
        for (auto vk : b.base.axes[LT]) aiming = aiming || held(vk);
        // While the weapon wheel's key (the base layout's LB, e.g. Tab) is held, the layers step
        // aside: every key has its base job, so Q / E cycle the wheel's tabs in a plane too.
        bool wheel = false;
        for (const auto& [vk, bit] : b.base.buttons) wheel = wheel || (bit == kLB && held(vk));
        o.ctx = wheel ? Context::Base : context(b, in.seat, aiming, in.unarmed);
        const auto scope_now = static_cast<std::uint8_t>(layer_of(o.ctx) ? *layer_of(o.ctx) + 1 : 0);

        // A key held across a change of context rests until let go.
        std::array<bool, 256> acting{};
        for (int vk = 0; vk < 256; ++vk) {
            if (!b.bound[vk]) continue;
            const auto k = static_cast<std::uint8_t>(vk);
            const std::uint8_t own = owner(b, o.ctx, k);
            auto& slot = pressed_in_[vk];
            if (!held(k)) { slot = 0; continue; }
            if (slot == 0) slot = static_cast<std::uint8_t>(own + 1);
            acting[vk] = slot == own + 1;
        }
        const auto press = [&](std::uint8_t scope, std::uint8_t vk, Out out) {
            const bool owned = owner(b, o.ctx, vk) == scope && (scope == 0 || scope == scope_now);
            const auto mode = b.mode_of(scope, vk, out);
            if (scope == 0 && b.layers_only) return false; // the runner plays the base layout
            // A plain Shift / Ctrl / Alt in the base layout gives way while the side held is one the
            // current layer re-binds (e.g. [Flying] MoveDown = LCtrl over B = Ctrl).
            if (scope == 0 && (vk == 16 || vk == 17 || vk == 18)) {
                const std::uint8_t l = vk == 16 ? 0xA0 : vk == 17 ? 0xA2 : 0xA4, r = static_cast<std::uint8_t>(l + 1);
                const bool layer_side = (held(l) && owner(b, o.ctx, l) != 0) || (held(r) && owner(b, o.ctx, r) != 0);
                const bool free_side = (held(l) && owner(b, o.ctx, l) == 0) || (held(r) && owner(b, o.ctx, r) == 0);
                if (layer_side && !free_side) return false;
            }
            if (!mode || *mode == Mode::Held) return owned && acting[vk];
            auto& st = modal_[{scope, vk, out}];
            if (!owned) { st = Modal{}; return false; }
            const bool now_on = acting[vk];
            const bool pressed = now_on && !st.was;
            st.was = now_on;
            switch (*mode) {
            case Mode::Tap: if (pressed) st.until = in.now_ms + 100; return in.now_ms < st.until;
            case Mode::Long: if (pressed) st.until = in.now_ms + b.long_press_ms; return now_on || in.now_ms < st.until;
            case Mode::Toggle: if (pressed) st.on = !st.on; return st.on;
            default: return now_on;
            }
        };

        std::array<bool, AxisCount> axes{};
        for (std::size_t i = 0; i < AxisCount; ++i) {
            for (auto vk : b.base.axes[i]) axes[i] = press(0, vk, out_axis(static_cast<std::uint8_t>(i))) || axes[i];
            for (std::size_t li = 0; li < 4; ++li)
                for (auto vk : b.layers[li].axes[i])
                    axes[i] = press(static_cast<std::uint8_t>(li + 1), vk, out_axis(static_cast<std::uint8_t>(i))) || axes[i];
        }
        std::uint16_t buttons = 0;
        for (const auto& [vk, bit] : b.base.buttons) if (press(0, vk, out_button(bit))) buttons |= bit;
        for (std::size_t li = 0; li < 4; ++li)
            for (const auto& [vk, bit] : b.layers[li].buttons)
                if (press(static_cast<std::uint8_t>(li + 1), vk, out_button(bit))) buttons |= bit;

        // Sprint: on foot only, while moving with a sprint key held.
        const bool moving = axes[MoveLeft] || axes[MoveRight] || axes[MoveDown] || axes[MoveUp];
        bool sprint_key = false;
        for (auto vk : b.sprint) sprint_key = sprint_key || (acting[vk] && owner(b, o.ctx, vk) == 0);
        const bool on_foot = o.ctx != Context::Driving && o.ctx != Context::Flying;
        if (!b.layers_only) buttons |= sprint_step(on_foot && moving && sprint_key, in.now_ms, b.sprint_mode);

        // Stick look from the mouse (MouseLook = stick); the look keys win while held.
        const bool vehicle = !on_foot;
        float scale = b.sensitivity;
        if (auto li = layer_of(o.ctx); li && b.layers[*li].sensitivity) scale = *b.layers[*li].sensitivity;
        if (axes[LT] && !vehicle) scale *= b.ads;
        if (b.mouse_look == MouseLook::Stick) look(in, scale, b.invert_y);
        else stick_ = {0, 0};

        o.pad.buttons = buttons;
        o.pad.lt = axes[LT] ? 255 : 0;
        o.pad.rt = axes[RT] ? 255 : 0;
        o.pad.lx = axis(static_cast<float>(axes[MoveRight]) - static_cast<float>(axes[MoveLeft]));
        o.pad.ly = axis(static_cast<float>(axes[MoveUp]) - static_cast<float>(axes[MoveDown]));
        const float kx = static_cast<float>(axes[LookRight]) - static_cast<float>(axes[LookLeft]);
        const float ky = static_cast<float>(axes[LookUp]) - static_cast<float>(axes[LookDown]);
        o.pad.rx = axis(kx != 0 ? kx : stick_[0]);
        o.pad.ry = axis(ky != 0 ? ky : stick_[1]);
        return o;
    }

private:
    struct Modal { bool was = false; std::uint64_t until = 0; bool on = false; };

    static std::int16_t axis(float v) {
        v = std::clamp(std::isfinite(v) ? v : 0.0f, -1.0f, 1.0f);
        return static_cast<std::int16_t>(std::lround(v * 32767.0f));
    }

    std::uint16_t sprint_step(bool wanted, std::uint64_t now, SprintMode mode) {
        if (!wanted) { sprint_since_.reset(); return 0; }
        if (!sprint_since_) sprint_since_ = now;
        const std::uint64_t t = now - *sprint_since_;
        switch (mode) {
        case SprintMode::Click: return (t >= 60 && t < 180) ? kLS : 0;
        case SprintMode::HoldLs: return kLS;
        case SprintMode::HoldA: return kA;
        case SprintMode::TapA: return (t % 160) < 70 ? kA : 0;
        }
        return 0;
    }

    void look(const StepInput& in, float sensitivity, bool invert_y) {
        if (in.mouse_dx != 0 || in.mouse_dy != 0) last_motion_ms_ = in.now_ms;
        if (!last_motion_ms_ || in.now_ms - *last_motion_ms_ >= 40) { vel_ = {0, 0}; stick_ = {0, 0}; return; }
        const float seconds = std::max(in.elapsed_s, 0.001f);
        const float weight = 1.0f - std::exp(-seconds / 0.020f);
        const float dy = invert_y ? in.mouse_dy : -in.mouse_dy;
        const float d[2] = {in.mouse_dx, dy};
        for (int i = 0; i < 2; ++i) {
            const float target = d[i] * sensitivity * 0.008f / seconds;
            vel_[i] += weight * (target - vel_[i]);
        }
        const float len = std::hypot(vel_[0], vel_[1]);
        if (len <= 0.001f) { stick_ = {0, 0}; return; }
        const float gain = (0.24f + 0.76f * std::min(len, 1.0f)) / len;
        stick_ = {vel_[0] * gain, vel_[1] * gain};
    }

    std::array<std::uint8_t, 256> pressed_in_{};
    std::map<std::tuple<std::uint8_t, std::uint8_t, Out>, Modal> modal_;
    std::optional<std::uint64_t> sprint_since_;
    std::array<float, 2> vel_{0, 0}, stick_{0, 0};
    std::optional<std::uint64_t> last_motion_ms_;
};

} // namespace vctx
