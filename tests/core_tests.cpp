// Unit tests for the portable core (parsing, contexts, the pad). No game, no VISE needed.
// Copyright (C) 2026 Claud711 - https://github.com/Claud711/vise-context-controls
// SPDX-License-Identifier: GPL-3.0-or-later
// Additional terms (GPL-3.0 section 7): keep the credit, mark changed copies. See NOTICE.md.
#include "ctx_core.hpp"

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

using namespace vctx;

static int failures = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #cond);           \
            ++failures;                                                             \
        }                                                                           \
    } while (0)

static Bindings must(std::string_view text) {
    auto r = parse(text);
    if (!r.bindings) {
        std::printf("parse error: %s\n", r.error.c_str());
        ++failures;
        return Bindings{};
    }
    return *r.bindings;
}

struct Keys {
    std::set<std::uint8_t> down;
    std::function<bool(std::uint8_t)> fn() { return [this](std::uint8_t vk) { return down.count(vk) != 0; }; }
};

static StepOutput run(Engine& e, const Bindings& b, Keys& k, std::uint64_t t, Seat seat = Seat::None,
                      std::optional<bool> unarmed = std::nullopt) {
    StepInput in;
    in.now_ms = t;
    in.held = k.fn();
    in.seat = seat;
    in.unarmed = unarmed;
    return e.step(b, in);
}

int main(int argc, char** argv) {
    // Key names.
    CHECK(key("W") == 'W');
    CHECK(key("space") == 32);
    CHECK(key("Mouse4") == 5);
    CHECK(key("0x68") == 0x68);
    CHECK(key("Num8") == 0x68);
    CHECK(key("F10") == 0x79);
    CHECK(key("LShift") == 0xA0 && key("lctrl") == 0xA2 && key("RAlt") == 0xA5);
    CHECK(key("WheelUp") == kWheelUp);
    CHECK(!key("Nope"));

    // Errors name the line.
    {
        auto r = parse("A = Space\nB = Bogus\n");
        CHECK(!r.bindings);
        CHECK(r.error.rfind("line 2:", 0) == 0);
        CHECK(!parse("[Nowhere]\n").bindings);
        CHECK(!parse("Sprint = Shift | tap\n").bindings);
    }

    // The larp exe's own settings are accepted (same file works) and a BOM is skipped.
    {
        auto r = parse("\xEF\xBB\xBFNativeAim = 1\nAimSensitivity = 0.0015\nMenuMouse = 1\nA = Space\n");
        CHECK(r.bindings.has_value());
        CHECK(r.ignored.size() == 3);
    }

    const char* file =
        "Keys = all\nSprint = Shift\nMoveUp = W\nMoveDown = S\nMoveLeft = A\nMoveRight = D\nRT = Mouse1\nLT = Mouse2\n"
        "A = Space\nX = R\nDpadUp = T, Up\nB = H | long\nY = F | toggle\n"
        "[Aiming]\nDpadUp = WheelUp\n"
        "[Driving]\nRT = W\nLT = S\n"
        "[Flying]\nX = A\nMoveUp = Num8\n"
        "[Unarmed]\nX = Mouse1\n";
    const Bindings b = must(file);

    // Contexts and their priority.
    CHECK(context(b, Seat::None, false, std::nullopt) == Context::Base);
    CHECK(context(b, Seat::None, true, true) == Context::Aiming);
    CHECK(context(b, Seat::None, false, true) == Context::Unarmed);
    CHECK(context(b, Seat::Driver, true, true) == Context::Driving);
    CHECK(context(b, Seat::Pilot, false, std::nullopt) == Context::Flying);
    CHECK(context(must("A = Space\n"), Seat::Driver, false, std::nullopt) == Context::Base); // no layer, no context

    // On foot W moves; at the wheel W is the throttle and does not move the stick.
    {
        Engine e; Keys k; k.down = {'W'};
        auto o = run(e, b, k, 0);
        CHECK(o.pad.ly == 32767 && o.pad.rt == 0);
        Engine e2;
        o = run(e2, b, k, 0, Seat::Driver);
        CHECK(o.ctx == Context::Driving && o.pad.rt == 255 && o.pad.ly == 0);
    }

    // A key held across a change of context rests until let go.
    {
        Engine e; Keys k; k.down = {'W'};
        CHECK(run(e, b, k, 0).pad.ly == 32767);
        auto o = run(e, b, k, 8, Seat::Driver);     // got in while holding W
        CHECK(o.pad.rt == 0 && o.pad.ly == 0);
        k.down.clear(); run(e, b, k, 16, Seat::Driver);
        k.down = {'W'};
        CHECK(run(e, b, k, 24, Seat::Driver).pad.rt == 255);
    }

    // Keys a layer does not bind keep their base job in it.
    {
        Engine e; Keys k; k.down = {32};
        CHECK((run(e, b, k, 0, Seat::Driver).pad.buttons & kA) != 0);
    }

    // Aiming: the wheel's pseudo key presses DpadUp only while LT is held; T keeps DpadUp in both.
    {
        Engine e; Keys k; k.down = {2, kWheelUp};
        auto o = run(e, b, k, 0);
        CHECK(o.ctx == Context::Aiming && (o.pad.buttons & kUp) && o.pad.lt == 255);
        Engine e2; Keys k2; k2.down = {kWheelUp};
        CHECK((run(e2, b, k2, 0).pad.buttons & kUp) == 0);
    }

    // Unarmed: a key bound in [Unarmed] replaces its base function (here left mouse becomes X instead of the trigger).
    {
        Engine e; Keys k; k.down = {1};
        auto o = run(e, b, k, 0, Seat::None, true);
        CHECK(o.ctx == Context::Unarmed && (o.pad.buttons & kX) && o.pad.rt == 0);
        Engine e2;
        o = run(e2, b, k, 0, Seat::None, false);
        CHECK(o.pad.rt == 255 && (o.pad.buttons & kX) == 0);
    }

    // Flying: numpad 8 pushes the stick up, A is X (yaw), not the stick.
    {
        Engine e; Keys k; k.down = {0x68, 'A'};
        auto o = run(e, b, k, 0, Seat::Pilot);
        CHECK(o.pad.ly == 32767 && o.pad.lx == 0 && (o.pad.buttons & kX));
    }

    // Modes: long holds B 600 ms after a tap; toggle flips Y on each press.
    {
        Engine e; Keys k; k.down = {'H'};
        CHECK(run(e, b, k, 0).pad.buttons & kB);
        k.down.clear();
        CHECK(run(e, b, k, 300).pad.buttons & kB);
        CHECK((run(e, b, k, 700).pad.buttons & kB) == 0);
        k.down = {'F'}; CHECK(run(e, b, k, 800).pad.buttons & kY);
        k.down.clear(); CHECK(run(e, b, k, 808).pad.buttons & kY);
        k.down = {'F'}; CHECK((run(e, b, k, 816).pad.buttons & kY) == 0);
    }

    // Sprint (click): left stick clicked 60-180 ms after starting to move with Shift; never in a car.
    {
        Engine e; Keys k; k.down = {'W', 16};
        CHECK((run(e, b, k, 0).pad.buttons & kLS) == 0);
        CHECK(run(e, b, k, 100).pad.buttons & kLS);
        CHECK((run(e, b, k, 300).pad.buttons & kLS) == 0);
        Engine e2;
        run(e2, b, k, 0, Seat::Driver);
        CHECK((run(e2, b, k, 100, Seat::Driver).pad.buttons & kLS) == 0);
    }

    // Wheel notches: one 70 ms press each, 40 ms apart.
    {
        WheelQueue w;
        w.scroll(240, kWheelUp, kWheelDown);
        CHECK(w.poll(0) == kWheelUp);
        CHECK(w.poll(60) == kWheelUp);
        CHECK(!w.poll(80));
        CHECK(w.poll(120) == kWheelUp);
        CHECK(!w.poll(200));
    }

    // Keys = layers: the base layout is the runner's; only layer keys play, in their context.
    {
        Bindings lb = b; lb.layers_only = true;
        Engine e; Keys k; k.down = {'W', 32};
        auto o = run(e, lb, k, 0);
        CHECK(o.pad.ly == 0 && o.pad.buttons == 0);              // on foot: nothing from us
        Engine e2;
        o = run(e2, lb, k, 0, Seat::Driver);
        CHECK(o.pad.rt == 255 && o.pad.ly == 0 && (o.pad.buttons & kA) == 0); // W = gas; Space stays the runner's
        CHECK(owner(lb, Context::Driving, 'W') != 0 && owner(lb, Context::Driving, 32) == 0);
        Engine e3; Keys k3; k3.down = {2, kWheelUp};
        o = run(e3, lb, k3, 0);
        CHECK(o.ctx == Context::Aiming && (o.pad.buttons & kUp) && o.pad.lt == 0); // wheel zooms; LT is the runner's
        CHECK(parse("Keys = layers\n").bindings->layers_only && !parse("Keys = all\n").bindings->layers_only);
        CHECK(!parse("Keys = some\n").bindings);
    }

    // No Keys line: layers with the runner's mouse, all with stick look.
    CHECK(parse("A = Space\n").bindings->layers_only);
    CHECK(!parse("MouseLook = stick\nA = Space\n").bindings->layers_only);

    // Weapon wheel: while the base LB key (Tab) is held, layers step aside (Q is RB again in a plane).
    {
        const Bindings wb = must("Keys = all\nLB = Tab\nRB = Q\n[Flying]\nX = Q\n");
        Engine e; Keys k; k.down = {'Q'};
        auto o = run(e, wb, k, 0, Seat::Pilot);
        CHECK(o.ctx == Context::Flying && (o.pad.buttons & kX) && !(o.pad.buttons & kRB));
        Engine e2; Keys k2; k2.down = {9};
        run(e2, wb, k2, 0, Seat::Pilot);                 // Tab first
        k2.down = {9, 'Q'};
        o = run(e2, wb, k2, 8, Seat::Pilot);
        CHECK(o.ctx == Context::Base && (o.pad.buttons & kRB) && (o.pad.buttons & kLB) && !(o.pad.buttons & kX));
    }

    // Keys = all: a layer's left Ctrl beats the base layout's plain Ctrl; the right Ctrl stays B.
    {
        const Bindings mb = must("Keys = all\nB = Ctrl\nMoveDown = S\n[Flying]\nMoveDown = LCtrl\n");
        Engine e; Keys k; k.down = {0xA2, 17}; // the hook keeps the plain key held with either side
        auto o = run(e, mb, k, 0, Seat::Pilot);
        CHECK(o.pad.ly == -32767 && (o.pad.buttons & kB) == 0);
        Engine e2; Keys k2; k2.down = {0xA3, 17};
        o = run(e2, mb, k2, 0, Seat::Pilot);
        CHECK(o.pad.ly == 0 && (o.pad.buttons & kB) != 0);
        Engine e3;
        o = run(e3, mb, k, 0); // on foot left Ctrl is B as usual
        CHECK((o.pad.buttons & kB) != 0);
    }

    // VehicleCamera: auto by default; auto / off / on (and 0 / 1).
    CHECK(parse("A = Space\n").bindings->vehicle_camera == VehicleCamera::Auto);
    CHECK(parse("VehicleCamera = off\n").bindings->vehicle_camera == VehicleCamera::Off);
    CHECK(parse("VehicleCamera = 1\n").bindings->vehicle_camera == VehicleCamera::On);
    CHECK(!parse("VehicleCamera = sometimes\n").bindings);

    // Every file given on the command line must parse (the shipped default and example files).
    for (int i = 1; i < argc; ++i) {
        std::ifstream f(argv[i], std::ios::binary);
        std::stringstream ss; ss << f.rdbuf();
        auto r = parse(ss.str());
        if (!r.bindings) { std::printf("FAILED %s: %s\n", argv[i], r.error.c_str()); ++failures; }
    }

    std::printf(failures ? "%d FAILED\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
