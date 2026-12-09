// vise-ctx: contextual mouse & keyboard controls for GTA VI (1.0.2.1) as a VISE plugin.
// Copyright (C) 2026 Claud711 - https://github.com/Claud711/vise-context-controls
// SPDX-License-Identifier: GPL-3.0-or-later
// Additional terms (GPL-3.0 section 7): keep the credit, mark changed copies. See NOTICE.md.
//
// - Reads plugins/vise-ctx.ini (the larp bindings.ini format: base lines, then [Aiming],
//   [Driving], [Flying], [Unarmed] layers).
// - Asks the game each frame where the player is (natives on the script thread).
// - Takes the keys and mouse buttons the file binds away from the runner (low-level hooks,
//   only while the game window has focus), so the runner's own keyboard mapping never sees
//   them, and drives VISE's virtual controller (SDL3 + XInput bridges of vise-mnk) instead.
// - Mouse movement stays the runner's (MouseLook = game), so a runner's own mouse aim keeps
//   working; MouseLook = stick turns it into the right stick instead.
//

#include "ctx_core.hpp"

#include <vise.hpp>

#include "sdl3_bridge.hpp"   // vise-mnk (MIT)
#include "xinput_bridge.hpp" // vise-mnk (MIT)

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <cwctype>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace {

constexpr std::string_view kName = "vise-ctx";
constexpr std::string_view kVersion = "0.4.3";
constexpr std::string_view kAuthor = "Claud711";
constexpr std::string_view kHome = "https://github.com/Claud711/vise-context-controls";
// Origin marker: lets a copy of this plugin be recognised (search a binary for it).
extern "C" __declspec(dllexport) const char vise_ctx_origin[] =
    "vise-ctx-origin:74f7bba0-08d8-4cc8-b57e-cd0e3c28f298 by Claud711 https://github.com/Claud711/vise-context-controls GPL-3.0-or-later, credit required";

// Natives used (GTA VI 1.0.2.1, signatures as VISE documents them).
constexpr std::uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ULL;                 // ->h
constexpr std::uint64_t IS_PED_SITTING_IN_ANY_VEHICLE = 0x124601077D955A79ULL; // h->b
constexpr std::uint64_t GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FEULL;      // h,b->h
constexpr std::uint64_t GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DDULL;       // h,i32->h
constexpr std::uint64_t GET_ENTITY_MODEL = 0x6DEF2C9A2589560CULL;              // h->u64
constexpr std::uint64_t IS_THIS_MODEL_A_PLANE = 0x535078529427C5E3ULL;         // u64->b
// The real helicopter check ([mi+0x1DC] == 5). VISE 0.3.2 and older catalogue it as IS_THIS_MODEL_A_CAR;
// the hash they call IS_THIS_MODEL_A_HELI (0xB9874E62FB539C94) is the jetski check (VISE #80 / #89).
constexpr std::uint64_t IS_THIS_MODEL_A_HELI = 0x6241EB3F464A92E9ULL;          // u64->b
constexpr std::uint64_t GET_VEHICLE_CLASS = 0xB9A1D69F41F0839EULL;             // h->i32
constexpr std::uint64_t IS_PED_ARMED = 0xF5C1568E3496F097ULL;                  // h,i32->b

const char* kDefaultIni = R"(# vise-ctx - contextual mouse & keyboard controls (VISE plugin)
# by Claud711 - https://github.com/Claud711/vise-context-controls
# GPL-3.0-or-later, credit required (NOTICE.md). id 74f7bba0-08d8-4cc8-b57e-cd0e3c28f298
# Uses the same format as larp's bindings.ini. Edit while the game is closed, or just save the
# file (it reloads automatically).
# Separate multiple keys for one button with commas. The first key is the one shown on prompts.
# Available keys: A-Z, 0-9, Space, Enter, Shift, Ctrl, Alt, Tab, Esc, Backspace,
# Up/Down/Left/Right, F1-F24, Num0-Num9, Mouse1 (left), Mouse2 (right), Mouse3 (wheel click),
# Mouse4/Mouse5 (side), WheelUp/WheelDown/WheelLeft/WheelRight, or Windows key codes such as 0x68.
# Add "| tap", "| long" (held for at least LongPressMs), or "| toggle" to change how a key press
# works (for example, "Control = keys | tap").

# Keys mode:
#   layers = only takes over keys rebound in the [layers] below when you are in those contexts;
#            your runner's own mouse & keyboard setup (its bindings.ini) handles everything else.
#   all    = this plugin handles every key itself (for a runner without its own keyboard mapping;
#            if you use this, also set MouseLook = stick).
Keys = layers
# Mouse movement: game = handled by the runner (uses its own mouse aim);
# stick = emulates the controller's right stick.
MouseLook = game
# Vehicle camera (game 1.0.2.1):
#   auto = swings back behind the vehicle 1.5 s after the mouse stops, like a controller's right
#          stick.
#   off  = stays where the mouse left it.
#   on   = uses the game's default camera (constantly pulls back against the mouse).
VehicleCamera = auto
# Aiming speed while on foot (LT held): 1 = unchanged, 0.6 = 60%. Works with stick look and with
# a cnf-based runner's own 1:1 aim. If your runner already has its own AdsSensitivity (in its
# bindings.ini), leave this at 1 so the two don't multiply.
AdsSensitivity = 1
# Mouse speed for stick look (only applies when MouseLook = stick).
Sensitivity = 0.135
InvertY = 0
# Sprint: click (clicks the left stick as you start moving), hold, tap (taps A, like in GTA V),
# or holda.
Sprint = Shift
SprintMode = click

MoveUp = W
MoveDown = S
MoveLeft = A
MoveRight = D
RT = Mouse1
LT = Mouse2
A = Space, Enter
B = Ctrl, H, Backspace
X = R
Y = F
LB = Tab
RB = Q
LS = E
RS = C, Mouse3
Menu = Esc, P
View = M, V
DpadUp = T, Up
DpadDown = Z, Down
DpadLeft = Mouse4, Left
DpadRight = Mouse5, G, Right

[Aiming]
# While aiming on foot (with the aim key, LT, held): mouse wheel controls scope zoom.
DpadUp = WheelUp
DpadDown = WheelDown

[Driving]
# Active when in the driver's seat of a car, boat, or bike.
RT = W
LT = S
RB = Mouse1
LB = Mouse2
MoveDown = Shift

[Flying]
# Active when in the pilot's seat: W/S for throttle, A/D for roll, left Shift / left Ctrl for
# pitch (nose down / up), Q/E for yaw, and G for landing gear.
RT = W
LT = S
X = Q
B = E
MoveUp = LShift
MoveDown = LCtrl
MoveLeft = A
MoveRight = D
LS = G
RB = Mouse1
LB = Mouse2
)";

struct Runtime {
    const vise_host_api_v1* host = nullptr;
    vise_handle_t tick{};
    std::filesystem::path ini;

    std::mutex bindings_mutex;
    std::shared_ptr<const vctx::Bindings> bindings;
    std::filesystem::file_time_type ini_time{};

    // From the script thread.
    std::atomic<int> seat{0};      // vctx::Seat
    std::atomic<int> unarmed{-1};  // -1 unknown, 0 armed, 1 unarmed
    std::atomic<bool> want_seat{false}, want_weapon{false};

    // Input state from the hooks.
    std::atomic<bool> active{false};
    std::atomic<int> ctx{0}; // vctx::Context of the last step
    std::atomic<bool> in_vehicle{false}; // any seat (the vehicle camera)
    std::atomic<HWND> game_wnd{nullptr}; // the game's foreground window while active
    // Its picture (client area) on screen, real pixels, kept by the input thread for the hooks.
    std::atomic<long> game_l{0}, game_t{0}, game_r{0}, game_b{0};
    std::atomic<bool> focused{false}; // the game window has focus (the rectangle is kept then)
    // Map / menu click steadying (hook thread only).
    bool click_hold = false;
    POINT click_at{};
    long click_dx = 0, click_dy = 0;
    ULONGLONG click_t = 0;
    std::thread hook_thread;
    std::atomic<DWORD> hook_tid{0};
    // Stick look hides the pointer: the game window's WM_SETCURSOR is answered with no cursor.
    std::atomic<bool> hide_cursor{false};
    HWND cursor_wnd = nullptr;
    WNDPROC cursor_orig = nullptr;
    std::array<std::atomic<bool>, 256> down{};
    std::array<std::atomic<bool>, 256> swallowed_down{};
    std::array<std::atomic<bool>, 256> extended{}; // the key's last press had LLKHF_EXTENDED
    std::mutex wheel_mutex;
    vctx::WheelQueue wheel, tilt;
    std::atomic<long> raw_dx{0}, raw_dy{0};

    vise_mnk::XInputVirtualBridge xinput;
    vise_mnk::Sdl3VirtualBridge sdl;
    // The system's own XInputGetState, to read a real pad on slot 0 past VISE's proxy (whose
    // virtual pad takes over slot 0) and fold it into ours: keyboard and pad work together.
    using GetStateFn = DWORD(WINAPI*)(DWORD, void*);
    GetStateFn real_get_state = nullptr;

    HANDLE stop = nullptr;
    std::thread thread;
    std::atomic<DWORD> thread_id{0};
};

std::unique_ptr<Runtime> g;
std::atomic<std::uint64_t> g_last_mouse_ms{0};
std::atomic<std::uint64_t> g_lbutton_up_ms{0}; // when the left button last went up (the hook)
std::uint64_t tick_ms() { return GetTickCount64(); }
void note_mouse_motion() { g_last_mouse_ms.store(tick_ms(), std::memory_order_relaxed); }
std::atomic<int> g_cam_mode{static_cast<int>(vctx::VehicleCamera::Auto)};

// Folds the real pad on slot 0 into ours: buttons together, the stronger trigger, sticks added.
void merge_real_pad(vise_mnk::VirtualGamepad& pad) {
    struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } s{};
    if (g->real_get_state(0, &s) != ERROR_SUCCESS) return;
    const auto add = [](std::int16_t a, SHORT b) {
        return static_cast<std::int16_t>(std::clamp<int>(int{a} + int{b}, -32768, 32767));
    };
    pad.wButtons = static_cast<std::uint16_t>(pad.wButtons | s.buttons);
    pad.bLeftTrigger = std::max<std::uint8_t>(pad.bLeftTrigger, s.lt);
    pad.bRightTrigger = std::max<std::uint8_t>(pad.bRightTrigger, s.rt);
    pad.sThumbLX = add(pad.sThumbLX, s.lx);
    pad.sThumbLY = add(pad.sThumbLY, s.ly);
    pad.sThumbRX = add(pad.sThumbRX, s.rx);
    pad.sThumbRY = add(pad.sThumbRY, s.ry);
}

void log(vise_log_level_t level, const std::string& msg) {
    if (g && g->host) vise::Host(g->host).log(level, std::string("[vise-ctx] ") + msg);
}

std::filesystem::path module_dir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&module_dir), &self);
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(self, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}

// Whether the runner's exe holds `text` in one of its data sections (read once, at load).
bool exe_has_string(std::string_view text) {
    const auto base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    if (!base) return false;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    const std::boyer_moore_horspool_searcher searcher(text.begin(), text.end());
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        const DWORD c = sec->Characteristics;
        if (!(c & IMAGE_SCN_MEM_READ) || (c & IMAGE_SCN_MEM_EXECUTE) || (c & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        const DWORD size = std::min(sec->Misc.VirtualSize, sec->SizeOfRawData);
        const char* first = reinterpret_cast<const char*>(base + sec->VirtualAddress);
        if (std::search(first, first + size, searcher) != first + size) return true;
    }
    return false;
}

// A larp-based runner (cnf, Gimzzy, larpcity, dilih...) started with no mouse & keyboard of
// its own. cnf (and Gimzzy V4) have one only with a bindings.ini (LARP_MNK_BINDINGS). larpcity,
// dilih and older Gimzzy carry the full mouse & keyboard module (from gamingwithhomie/larp), on
// by default (keys in controls.ini, which may not exist yet) unless LARP_CONTROLS says pad;
// only that module reads DARNER_CONTROLS, so its name in the exe tells them apart.
bool larp_runner_without_mnk() {
    const auto has = [](const wchar_t* name) { return GetEnvironmentVariableW(name, nullptr, 0) > 0; };
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const std::wstring name = std::filesystem::path(exe).filename().wstring();
    const bool larp = _wcsicmp(name.c_str(), L"larp.exe") == 0 || has(L"LARP_DATA_DIR") || has(L"LARP_CACHE_DIR");
    if (!larp || has(L"LARP_MNK_BINDINGS") || has(L"LARP_CONTROLS_INI")) return false;
    wchar_t mode[32] = {};
    if (GetEnvironmentVariableW(L"LARP_CONTROLS", mode, 32) > 0) {
        std::wstring m(mode);
        while (!m.empty() && iswspace(m.back())) m.pop_back();
        while (!m.empty() && iswspace(m.front())) m.erase(m.begin());
        return _wcsicmp(m.c_str(), L"pad") == 0 || _wcsicmp(m.c_str(), L"controller") == 0 ||
               _wcsicmp(m.c_str(), L"gamepad") == 0;
    }
    return !exe_has_string("DARNER_CONTROLS");
}

std::shared_ptr<const vctx::Bindings> current_bindings() {
    std::lock_guard lock(g->bindings_mutex);
    return g->bindings;
}

// (Re)reads the ini; writes the default one if there is none.
void load_bindings(bool first) {
    std::error_code ec;
    if (!std::filesystem::exists(g->ini, ec)) {
        std::ofstream(g->ini, std::ios::binary) << kDefaultIni;
        log(VISE_LOG_INFO, "wrote the default " + g->ini.filename().string());
    }
    const auto t = std::filesystem::last_write_time(g->ini, ec);
    if (!first && !ec && t == g->ini_time) return;
    g->ini_time = t;
    std::ifstream f(g->ini, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    auto r = vctx::parse(ss.str());
    if (!r.bindings) {
        log(VISE_LOG_ERROR, g->ini.filename().string() + " not used, " + r.error +
                                (first ? " (controls off until fixed)" : " (keeping the previous bindings)"));
        return;
    }
    // Keys = layers leans on the runner's own mouse & keyboard. A larp runner started without
    // one (no bindings.ini) has only a built-in key table that switches itself off for good the
    // first time any controller, ours too, presses something: the keyboard would die on foot.
    // Then this plugin plays every key, and the mouse turns the right stick.
    if (r.bindings->layers_only && larp_runner_without_mnk()) {
        r.bindings->layers_only = false;
        r.bindings->mouse_look = vctx::MouseLook::Stick;
        log(VISE_LOG_WARN, "the runner has no mouse & keyboard of its own (no bindings.ini), so "
                           "Keys = layers can't work: playing every key here, mouse = right stick. Put a "
                           "bindings.ini beside the runner's options.ini for its 1:1 aim.");
    }
    auto b = std::make_shared<const vctx::Bindings>(std::move(*r.bindings));
    g->want_seat = !b->layers[1].empty() || !b->layers[2].empty() || b->vehicle_camera != vctx::VehicleCamera::On;
    g_cam_mode = static_cast<int>(b->vehicle_camera);
    g->want_weapon = !b->layers[3].empty();
    {
        std::lock_guard lock(g->bindings_mutex);
        g->bindings = b;
    }
    std::string msg = std::string(first ? "loaded " : "reloaded ") + g->ini.filename().string() + ": layers";
    for (std::size_t i = 0; i < 4; ++i)
        if (!b->layers[i].empty()) msg += std::string(" [") + vctx::kLayers[i] + "]";
    msg += b->mouse_look == vctx::MouseLook::Game ? ", mouse movement left to the game" : ", mouse = right stick";
    log(VISE_LOG_INFO, msg);
    for (const auto& line : r.ignored) log(VISE_LOG_DEBUG, "ignored (larp exe setting): " + line);
}

// --- Script thread: where the player is ------------------------------------------------

vise::NativeHandle call_handle(vise::Host h, std::uint64_t hash, vise::NativeCall& c) {
    if (h.invoke_native(hash, c) != VISE_OK) return {};
    return c.return_handle();
}

void VISE_CALL on_tick(void*, double) {
    if (!g) return;
    const vise::Host h(g->host);
    if (!g->want_seat && !g->want_weapon) return;
    vise::NativeCall c;
    const vise::NativeHandle ped = call_handle(h, PLAYER_PED_ID, c);
    if (!ped.valid()) { g->seat = 0; g->unarmed = -1; g->in_vehicle = false; return; }

    vctx::Seat seat = vctx::Seat::None;
    if (g->want_seat) {
        c.reset(); c.push_handle(ped);
        const bool sitting = h.invoke_native(IS_PED_SITTING_IN_ANY_VEHICLE, c) == VISE_OK && c.return_bool();
        g->in_vehicle = sitting;
        if (sitting) {
            c.reset(); c.push_handle(ped); c.push_bool(false);
            const vise::NativeHandle veh = call_handle(h, GET_VEHICLE_PED_IS_USING, c);
            if (veh.valid()) {
                c.reset(); c.push_handle(veh); c.push_i32(-1);
                const vise::NativeHandle driver = call_handle(h, GET_PED_IN_VEHICLE_SEAT, c);
                if (driver.lo == ped.lo && driver.hi == ped.hi) {
                    c.reset(); c.push_handle(veh);
                    const std::uint64_t model = h.invoke_native(GET_ENTITY_MODEL, c) == VISE_OK ? c.return_u64() : 0;
                    bool air = false;
                    if (model != 0) {
                        c.reset(); c.push_u64(model);
                        const vise_status_t rp = h.invoke_native(IS_THIS_MODEL_A_PLANE, c);
                        const bool plane = rp == VISE_OK && c.return_bool();
                        c.reset(); c.push_u64(model);
                        const vise_status_t rh = h.invoke_native(IS_THIS_MODEL_A_HELI, c);
                        const bool heli = rh == VISE_OK && c.return_bool();
                        c.reset(); c.push_handle(veh);
                        const vise_status_t rc = h.invoke_native(GET_VEHICLE_CLASS, c);
                        const int cls = rc == VISE_OK ? static_cast<int>(c.return_u64() & 0xffffffffu) : -1;
                        // The vehicle class backs the natives up: 15 helicopters, 16 planes (as in GTA V).
                        air = plane || heli || cls == 15 || cls == 16;
                        static std::uint64_t logged_model = 0;
                        if (model != logged_model) {
                            logged_model = model;
                            char buf[200];
                            std::snprintf(buf, sizeof(buf),
                                          "vehicle: model=0x%llX plane=%d (status %d) heli=%d (status %d) class=%d (status %d)",
                                          static_cast<unsigned long long>(model), plane, static_cast<int>(rp), heli,
                                          static_cast<int>(rh), cls, static_cast<int>(rc));
                            log(VISE_LOG_DEBUG, buf);
                        }
                    }
                    seat = air ? vctx::Seat::Pilot : vctx::Seat::Driver;
                }
            }
        }
    }
    const int seat_i = static_cast<int>(seat);
    if (g->seat.exchange(seat_i) != seat_i)
        log(VISE_LOG_DEBUG, seat == vctx::Seat::Pilot ? "seat: pilot" : seat == vctx::Seat::Driver ? "seat: driver" : "seat: none");

    if (g->want_weapon && seat == vctx::Seat::None) {
        c.reset(); c.push_handle(ped); c.push_i32(7); // melee | explosives | guns
        if (h.invoke_native(IS_PED_ARMED, c) == VISE_OK) g->unarmed = c.return_bool() ? 0 : 1;
        else g->unarmed = -1;
    } else {
        g->unarmed = -1;
    }
}

// --- Input thread: hooks, pad ------------------------------------------------------------

// The pointer is over the game's picture (its client area): clicks elsewhere are never taken.
bool in_game_rect(POINT pt) {
    return g->focused.load() && pt.x >= g->game_l.load() && pt.x < g->game_r.load() && pt.y >= g->game_t.load() &&
           pt.y < g->game_b.load();
}
bool over_game(POINT pt) { return g->game_wnd.load() && in_game_rect(pt); }

LRESULT CALLBACK cursor_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT && g->hide_cursor) {
        SetCursor(nullptr);
        return TRUE;
    }
    return CallWindowProcW(g->cursor_orig, hwnd, msg, wparam, lparam);
}

// Puts cursor_proc in front of the game window's own (once per window); undone on shutdown.
void cursor_unhook() {
    if (g->cursor_wnd && IsWindow(g->cursor_wnd) &&
        GetWindowLongPtrW(g->cursor_wnd, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(cursor_proc))
        SetWindowLongPtrW(g->cursor_wnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g->cursor_orig));
    g->cursor_wnd = nullptr;
}
void cursor_hook(HWND w) {
    if (w == g->cursor_wnd) return;
    cursor_unhook();
    g->cursor_orig = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(w, GWLP_WNDPROC));
    if (!g->cursor_orig) return;
    g->cursor_wnd = w;
    SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(cursor_proc));
}
// A cursor move makes Windows ask the window under it for its cursor again (WM_SETCURSOR).
void cursor_refresh() {
    POINT p{};
    if (GetCursorPos(&p)) SetCursorPos(p.x, p.y);
}

// ---- AdsSensitivity for a runner's own 1:1 aim (MouseLook = game) ----
// cnf larp-based runners add up the raw mouse counts GetRawInputData gives them. larp.exe's
// import of it is pointed here: while aiming on foot the counts are scaled (remainders kept, so
// slow movement isn't lost). Nothing else changes; the import is put back on shutdown.
using GetRawInputDataFn = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
std::atomic<GetRawInputDataFn> g_real_raw{nullptr};
std::atomic<float> g_ads_now{1.0f};
GetRawInputDataFn* g_raw_slot = nullptr;
float g_rest_x = 0, g_rest_y = 0; // the window's thread only

UINT WINAPI raw_data_hook(HRAWINPUT h, UINT cmd, LPVOID data, PUINT size, UINT header) {
    const auto real = g_real_raw.load();
    const UINT r = real(h, cmd, data, size, header);
    const float k = g_ads_now.load(std::memory_order_relaxed);
    if (cmd != RID_INPUT || !data || r == UINT(-1) || r < sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE)) return r;
    auto* ri = static_cast<RAWINPUT*>(data);
    if (ri->header.dwType != RIM_TYPEMOUSE || (ri->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return r;
    if (ri->data.mouse.lLastX != 0 || ri->data.mouse.lLastY != 0) note_mouse_motion();
    if (k == 1.0f) { g_rest_x = g_rest_y = 0; return r; }
    const float x = static_cast<float>(ri->data.mouse.lLastX) * k + g_rest_x;
    const float y = static_cast<float>(ri->data.mouse.lLastY) * k + g_rest_y;
    ri->data.mouse.lLastX = static_cast<LONG>(x);
    ri->data.mouse.lLastY = static_cast<LONG>(y);
    g_rest_x = x - static_cast<float>(ri->data.mouse.lLastX);
    g_rest_y = y - static_cast<float>(ri->data.mouse.lLastY);
    return r;
}

// Finds larp.exe's import slot for user32's GetRawInputData and points it at raw_data_hook.
// larp.exe's import slot for a user32 function (still pointing at user32's own), or null.
void** user32_import_slot(const char* name) {
    auto* base = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(nullptr));
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    void* target = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, name)) : nullptr;
    if (!base || !target) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char*>(base + d->Name), "user32.dll") != 0) continue;
        for (auto* t = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk); t->u1.Function; ++t) {
            auto* slot = reinterpret_cast<void**>(&t->u1.Function);
            if (*slot == target) return slot;
        }
    }
    return nullptr;
}

// Swaps an import slot's value from `from` to `to` (only if it still holds `from`).
bool swap_import(void** slot, void* from, void* to) {
    DWORD old = 0;
    if (!slot || !VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    const bool ok = *slot == from;
    if (ok) *slot = to;
    VirtualProtect(slot, sizeof(void*), old, &old);
    return ok;
}

bool ads_hook_install() {
    void** slot = user32_import_slot("GetRawInputData");
    if (!slot) return false;
    const auto real = reinterpret_cast<GetRawInputDataFn>(*slot);
    g_real_raw = real;
    if (!swap_import(slot, reinterpret_cast<void*>(real), reinterpret_cast<void*>(&raw_data_hook))) return false;
    g_raw_slot = reinterpret_cast<GetRawInputDataFn*>(slot);
    return true;
}

void ads_hook_remove() {
    if (!g_raw_slot) return;
    DWORD old = 0;
    if (VirtualProtect(g_raw_slot, sizeof(*g_raw_slot), PAGE_READWRITE, &old)) {
        if (*g_raw_slot == &raw_data_hook) *g_raw_slot = g_real_raw.load();
        VirtualProtect(g_raw_slot, sizeof(*g_raw_slot), old, &old);
    }
    g_raw_slot = nullptr;
    g_ads_now = 1.0f;
}

// ---- VehicleCamera: the vehicle camera's auto-centre against the mouse (game 1.0.2.1) ----
// With a 1:1 mouse look the game's auto-centre pulls the camera back behind the vehicle
// against the mouse. Its update is called from one place; that call is pointed at
// cam_update, which lets the update run and then, while it is to be held off, puts the
// heading and pitch back and its springs at rest. Offsets and logic as the VIctory larp build's
// vehicle.rs (from LarpCity, larp-dilih, gamingwithhomie/larp and Darner; GPL-3.0).
constexpr std::uintptr_t kCamCallSite = 0x007c5ee1; // call AUTO_CENTER_UPDATE (rcx = it, edx = flag)
constexpr std::uintptr_t kCamUpdate = 0x00b69900;
constexpr std::uint64_t kCamIdleMs = 1500;
using CamUpdateFn = void(__fastcall*)(void*, std::uint32_t);
CamUpdateFn g_cam_orig = nullptr;
std::uint8_t* g_cam_site = nullptr;
std::int32_t g_cam_rel_orig = 0;


bool cam_ptr_ok(std::uint64_t at) { return at >= 0x10000 && (at >> 47) == 0 && (at & 3) == 0; }

bool cam_bypass() {
    switch (static_cast<vctx::VehicleCamera>(g_cam_mode.load(std::memory_order_relaxed))) {
    case vctx::VehicleCamera::Off: return true;
    case vctx::VehicleCamera::On: return false;
    default: {
        const std::uint64_t last = g_last_mouse_ms.load(std::memory_order_relaxed);
        return last != 0 && tick_ms() - last < kCamIdleMs;
    }
    }
}

void cam_reset_spring(std::uint8_t* s, float v) {
    std::memcpy(s, &v, 4);
    const float zero = 0.0f, one = 1.0f;
    std::memcpy(s + 0x04, &zero, 4);
    std::memcpy(s + 0x10, &v, 4);
    std::memcpy(s + 0x18, &one, 4);
}

void __fastcall cam_update(void* ac_ptr, std::uint32_t flag) {
    const auto ac = reinterpret_cast<std::uint64_t>(ac_ptr);
    bool hold = false;
    float h = 0, p = 0;
    if ((flag & 0xff) == 0 && cam_ptr_ok(ac) && g && g->in_vehicle.load(std::memory_order_relaxed) && cam_bypass()) {
        std::uint64_t hp = 0, pp = 0;
        std::memcpy(&hp, reinterpret_cast<void*>(ac + 0xd8), 8);
        std::memcpy(&pp, reinterpret_cast<void*>(ac + 0xe0), 8);
        if (cam_ptr_ok(hp) && cam_ptr_ok(pp)) {
            std::memcpy(&h, reinterpret_cast<void*>(hp), 4);
            std::memcpy(&p, reinterpret_cast<void*>(pp), 4);
            hold = std::isfinite(h) && std::isfinite(p);
        }
    }
    g_cam_orig(ac_ptr, flag);
    if (!hold) return;
    const float out[4] = {h, p, 0.0f, 0.0f};
    std::uint64_t op = 0;
    std::memcpy(&op, reinterpret_cast<void*>(ac + 0xe8), 8);
    if (cam_ptr_ok(op)) std::memcpy(reinterpret_cast<void*>(op), out, sizeof(out));
    auto* a = reinterpret_cast<std::uint8_t*>(ac);
    std::memcpy(a + 0xf0, out, sizeof(out));
    cam_reset_spring(a + 0x48, 0.0f);
    cam_reset_spring(a + 0x64, 0.0f);
    cam_reset_spring(a + 0x80, h);
    cam_reset_spring(a + 0x9c, p);
    const float zero = 0.0f;
    std::memcpy(a + 0x178, &zero, 4);
}

// Executable memory within 2 GB of `close_to` for a jump to `to` (a call's rel32 must reach it).
void* cam_jump_near(std::uint8_t* close_to, void* to) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const std::uintptr_t gran = si.dwAllocationGranularity;
    const auto origin = reinterpret_cast<std::uintptr_t>(close_to);
    for (std::uintptr_t off = gran; off < 0x7ff00000u; off += gran) {
        for (const std::uintptr_t at : {(origin & ~(gran - 1)) - off, (origin & ~(gran - 1)) + off}) {
            void* m = VirtualAlloc(reinterpret_cast<void*>(at), gran, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (!m) continue;
            auto* b = static_cast<std::uint8_t*>(m);
            const std::uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0}; // jmp [rip+0]
            std::memcpy(b, jmp, 6);
            std::memcpy(b + 6, &to, 8);
            DWORD old = 0;
            VirtualProtect(m, gran, PAGE_EXECUTE_READ, &old);
            FlushInstructionCache(GetCurrentProcess(), m, 14);
            return m;
        }
    }
    return nullptr;
}

// Writes a call's rel32 in one aligned 8-byte swap (the 4 bytes never straddle a qword here).
bool cam_write_rel(std::uint8_t* site, std::int32_t from, std::int32_t to) {
    auto* q = reinterpret_cast<volatile LONG64*>(reinterpret_cast<std::uintptr_t>(site + 1) & ~std::uintptr_t{7});
    const std::size_t at = static_cast<std::size_t>(site + 1 - reinterpret_cast<std::uint8_t*>(const_cast<LONG64*>(q)));
    if (at > 4) return false;
    DWORD old = 0;
    if (!VirtualProtect(const_cast<LONG64*>(q), 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    LONG64 cur = *q, want = cur;
    std::int32_t now = 0;
    std::memcpy(&now, reinterpret_cast<std::uint8_t*>(&cur) + at, 4);
    bool ok = now == from;
    if (ok) {
        std::memcpy(reinterpret_cast<std::uint8_t*>(&want) + at, &to, 4);
        ok = InterlockedCompareExchange64(q, want, cur) == cur;
    }
    VirtualProtect(const_cast<LONG64*>(q), 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), const_cast<LONG64*>(q), 8);
    return ok;
}

// Only on the exact 1.0.2.1 code: the call there must still be the game's own (a runner that
// already hooks it, such as larpcity's or the VIctory build, is left alone).
// The game image: a runner maps it itself (it is not a loaded module), so it is found as VISE
// finds it, by build 1.0.2.1's PE stamp and size, each header read safely.
std::uint8_t* find_game_image() {
    if (auto* m = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(L"game_scarlett_master.exe"))) return m;
    constexpr DWORD kStamp = 0x6AF783D4;
    constexpr DWORD kSize = 184995840;
    const HANDLE self = GetCurrentProcess();
    MEMORY_BASIC_INFORMATION mbi{};
    for (auto* at = static_cast<std::uint8_t*>(nullptr) + 0x10000;
         VirtualQuery(at, &mbi, sizeof(mbi)) == sizeof(mbi);
         at = static_cast<std::uint8_t*>(mbi.BaseAddress) + mbi.RegionSize) {
        if (mbi.State != MEM_COMMIT || mbi.BaseAddress != mbi.AllocationBase || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            continue;
        IMAGE_DOS_HEADER dos{};
        SIZE_T got = 0;
        if (!ReadProcessMemory(self, mbi.BaseAddress, &dos, sizeof(dos), &got) || dos.e_magic != IMAGE_DOS_SIGNATURE) continue;
        if (dos.e_lfanew <= 0 || dos.e_lfanew > 0x1000) continue;
        IMAGE_NT_HEADERS64 nt{};
        if (!ReadProcessMemory(self, static_cast<std::uint8_t*>(mbi.BaseAddress) + dos.e_lfanew, &nt, sizeof(nt), &got)) continue;
        if (nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.TimeDateStamp == kStamp && nt.OptionalHeader.SizeOfImage == kSize)
            return static_cast<std::uint8_t*>(mbi.BaseAddress);
    }
    return nullptr;
}

// The game's own "not in play" flags (1.0.2.1 .data, as the VIctory build's vehicle.rs reads
// them): front-end UI (map, pause menu), user / menu / system pause.
std::atomic<std::uint8_t*> g_game_base{nullptr};
bool game_menu_open() {
    const auto* base = g_game_base.load(std::memory_order_relaxed);
    if (!base) return false;
    const auto flag = [&](std::uintptr_t rva) { return *reinterpret_cast<const volatile std::uint8_t*>(base + rva) != 0; };
    return flag(0x09848c01) || flag(0x0abbe2e0) || flag(0x0abbe2e1) || flag(0x07446278);
}

const char* cam_install() {
    auto* base = find_game_image();
    g_game_base = base;
    if (!base) return "game build 1.0.2.1 was not found in memory";
    auto* site = base + kCamCallSite;
    if (site[0] != 0xE8) return "not game build 1.0.2.1, or the call is hooked by the runner already";
    std::int32_t rel = 0;
    std::memcpy(&rel, site + 1, 4);
    if (site + 5 + rel != base + kCamUpdate) return "the call is hooked by the runner already, so the runner's own stays";
    void* jump = cam_jump_near(site, reinterpret_cast<void*>(&cam_update));
    if (!jump) return "no memory near the game for the jump";
    const auto to = static_cast<std::int64_t>(reinterpret_cast<std::uint8_t*>(jump) - (site + 5));
    if (to < INT32_MIN || to > INT32_MAX) return "the jump is out of reach";
    g_cam_orig = reinterpret_cast<CamUpdateFn>(base + kCamUpdate);
    if (!cam_write_rel(site, rel, static_cast<std::int32_t>(to))) return "the call could not be patched";
    g_cam_site = site;
    g_cam_rel_orig = rel;
    return nullptr;
}

void cam_remove() {
    if (!g_cam_site) return;
    std::int32_t now = 0;
    std::memcpy(&now, g_cam_site + 1, 4);
    cam_write_rel(g_cam_site, now, g_cam_rel_orig);
    g_cam_site = nullptr;
}

// ---- Map and menu clicks: the runner's release race ----
// The runner's map sets a waypoint on the left button's release message, but only while it
// still remembers the press; its poll forgets the press as soon as GetAsyncKeyState says the
// button is up, which it does before the release message is handled. Clicks were hit and miss.
// While the game's map or a menu is open, larp.exe's GetAsyncKeyState says the left button is
// still down for 120 ms after it went up, so the release message always comes first.
using GetAsyncKeyStateFn = SHORT(WINAPI*)(int);
GetAsyncKeyStateFn g_real_aks = nullptr;
void** g_aks_slot = nullptr;

SHORT WINAPI aks_hook(int vk) {
    const SHORT r = g_real_aks(vk);
    if (vk == VK_LBUTTON && r >= 0) {
        const std::uint64_t up = g_lbutton_up_ms.load(std::memory_order_relaxed);
        if (up != 0 && GetTickCount64() - up < 120 && game_menu_open()) return static_cast<SHORT>(0x8000);
    }
    return r;
}

bool aks_hook_install() {
    void** slot = user32_import_slot("GetAsyncKeyState");
    if (!slot) return false;
    g_real_aks = reinterpret_cast<GetAsyncKeyStateFn>(*slot);
    if (!swap_import(slot, reinterpret_cast<void*>(g_real_aks), reinterpret_cast<void*>(&aks_hook))) return false;
    g_aks_slot = slot;
    return true;
}

void aks_hook_remove() {
    if (g_aks_slot) swap_import(g_aks_slot, reinterpret_cast<void*>(&aks_hook), reinterpret_cast<void*>(g_real_aks));
    g_aks_slot = nullptr;
}

bool game_focused() {
    const HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}

// Shift/Ctrl/Alt arrive by side; bindings may name either side's generic key.
std::uint8_t generic_of(DWORD vk) {
    switch (vk) {
    case VK_LSHIFT: case VK_RSHIFT: return VK_SHIFT;
    case VK_LCONTROL: case VK_RCONTROL: return VK_CONTROL;
    case VK_LMENU: case VK_RMENU: return VK_MENU;
    default: return 0;
    }
}

// Marks vk down/up; returns whether the event is taken from the runner.
// Records a key's state (always: contexts read it) and says whether to take it from the runner.
bool note(std::uint8_t vk, std::uint8_t generic, bool is_down, bool may_take = true) {
    auto b = current_bindings();
    const bool was_down = g->down[vk].exchange(is_down);
    if (generic == VK_SHIFT) g->down[VK_SHIFT] = g->down[VK_LSHIFT] || g->down[VK_RSHIFT];
    if (generic == VK_CONTROL) g->down[VK_CONTROL] = g->down[VK_LCONTROL] || g->down[VK_RCONTROL];
    if (generic == VK_MENU) g->down[VK_MENU] = g->down[VK_LMENU] || g->down[VK_RMENU];
    const bool bound = b && (b->bound[vk] || (generic && b->bound[generic]));
    if (is_down) {
        // A held key's repeats go where its first press went: a key the runner saw go down
        // must also reach it on the way up, or it stays held there (W stuck as "stick up").
        if (was_down) return g->swallowed_down[vk].load();
        bool take = bound && g->active && may_take;
        // Keys = layers: only a key the current context's layer re-binds is taken.
        if (take && b->layers_only) {
            const auto c = static_cast<vctx::Context>(g->ctx.load());
            take = vctx::owner(*b, c, vk) != 0 || (generic && vctx::owner(*b, c, generic) != 0);
        }
        if (take) g->swallowed_down[vk] = true;
        return take;
    }
    // An up is taken only if its down was, so the runner never sees a key stuck.
    return g->swallowed_down[vk].exchange(false);
}

// Our own hand-over key events (see hand_over): passed by the hook untouched.
constexpr ULONG_PTR kInjected = 0x56435458; // "VCTX"

LRESULT CALLBACK keyboard_hook(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && g) {
        const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        if (k->dwExtraInfo == kInjected) return CallNextHookEx(nullptr, code, wparam, lparam);
        const bool is_down = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
        if (is_down && k->vkCode < 256) g->extended[k->vkCode] = (k->flags & LLKHF_EXTENDED) != 0;
        // Windows' own shortcuts always pass: the Windows keys, and any key pressed with Alt
        // or a Windows key held (Alt+Tab, Alt+F4, Win+D...) or Ctrl+Esc. Their releases pass
        // too, since note() only takes a release whose press it took.
        const bool win_key = k->vkCode == VK_LWIN || k->vkCode == VK_RWIN;
        const bool shortcut = win_key || (k->flags & LLKHF_ALTDOWN) || g->down[VK_LWIN] || g->down[VK_RWIN] ||
                              (k->vkCode == VK_ESCAPE && g->down[VK_CONTROL]);
        if (is_down && shortcut) {
            if (win_key) g->down[k->vkCode] = true;
            return CallNextHookEx(nullptr, code, wparam, lparam);
        }
        if (k->vkCode < 256 && note(static_cast<std::uint8_t>(k->vkCode), generic_of(k->vkCode), is_down)) return 1;
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK mouse_hook(int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && g) {
        const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
        std::uint8_t vk = 0;
        bool is_down = false;
        switch (wparam) {
        case WM_LBUTTONDOWN:
            vk = 1; is_down = true;
            if (in_game_rect(m->pt) && game_menu_open()) {
                g->click_hold = true;
                g->click_at = m->pt;
                g->click_dx = g->click_dy = 0;
                g->click_t = GetTickCount64();
            }
            break;
        case WM_LBUTTONUP: vk = 1; g->click_hold = false; g_lbutton_up_ms = GetTickCount64(); break;
        case WM_RBUTTONDOWN: vk = 2; is_down = true; break;
        case WM_RBUTTONUP: vk = 2; break;
        case WM_MBUTTONDOWN: vk = 4; is_down = true; break;
        case WM_MBUTTONUP: vk = 4; break;
        case WM_XBUTTONDOWN: vk = HIWORD(m->mouseData) == XBUTTON1 ? 5 : 6; is_down = true; break;
        case WM_XBUTTONUP: vk = HIWORD(m->mouseData) == XBUTTON1 ? 5 : 6; break;
        case WM_MOUSEMOVE: {
            note_mouse_motion();
            // Map / menu click steadying: the runner takes a left click as A (on the map: set a
            // waypoint) only if the pointer moved under 4 pixels, else it pans. A high-DPI mouse
            // wobbles further than that in a plain click, so for its first 250 ms the pointer is
            // held still unless it is clearly dragged (16+ pixels); then it moves as usual.
            if (g->click_hold) {
                g->click_dx += m->pt.x - g->click_at.x;
                g->click_dy += m->pt.y - g->click_at.y;
                const long d2 = g->click_dx * g->click_dx + g->click_dy * g->click_dy;
                if (GetTickCount64() - g->click_t < 250 && d2 < 16 * 16) return 1;
                g->click_hold = false;
            }
            break;
        }
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            const int delta = static_cast<short>(HIWORD(m->mouseData));
            const bool vertical = wparam == WM_MOUSEWHEEL;
            const std::uint8_t pos = vertical ? vctx::kWheelUp : vctx::kWheelRight;
            const std::uint8_t neg = vertical ? vctx::kWheelDown : vctx::kWheelLeft;
            auto b = current_bindings();
            bool bound = b && (b->bound[pos] || b->bound[neg]);
            if (bound && b->layers_only) {
                const auto c = static_cast<vctx::Context>(g->ctx.load());
                bound = vctx::owner(*b, c, pos) != 0 || vctx::owner(*b, c, neg) != 0;
            }
            if (bound && g->active && over_game(m->pt)) {
                std::lock_guard lock(g->wheel_mutex);
                (vertical ? g->wheel : g->tilt).scroll(delta, pos, neg);
                return 1;
            }
            break;
        }
        default: break;
        }
        // A press outside the game's picture goes to whatever is there; its release then
        // passes too (note() only swallows a release whose press it swallowed).
        if (vk && note(vk, 0, is_down, !is_down || over_game(m->pt))) return 1;
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK raw_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_INPUT && g) {
        RAWINPUT ri{};
        UINT size = sizeof(ri);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
            ri.header.dwType == RIM_TYPEMOUSE && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            g->raw_dx += ri.data.mouse.lLastX;
            g->raw_dy += ri.data.mouse.lLastY;
        }
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

// The keyboard and mouse hooks get a thread that does nothing else: Windows quietly removes a
// low-level hook whose thread is ever slow to answer, and the input thread waits on SDL at times.
// Tells the game window a key went down or up (for the runner), marked as ours.
void inject_key(std::uint8_t vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (g->extended[vk] ? KEYEVENTF_EXTENDEDKEY : 0);
    in.ki.dwExtraInfo = kInjected;
    SendInput(1, &in, sizeof(in));
}

void hook_thread() {
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE); // the queue, for WM_QUIT
    g->hook_tid = GetCurrentThreadId();
    const HINSTANCE inst = GetModuleHandleW(nullptr);
    HHOOK kb = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_hook, inst, 0);
    HHOOK ms = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, inst, 0);
    log(kb && ms ? VISE_LOG_INFO : VISE_LOG_ERROR, kb && ms ? "keyboard and mouse hooks in place" : "could not place the input hooks");
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    if (kb) UnhookWindowsHookEx(kb);
    if (ms) UnhookWindowsHookEx(ms);
}

void input_thread() {
    g->thread_id = GetCurrentThreadId();
    // Real pixels on this thread (the hooks run here): the hooks' pointer positions, the game
    // window's rectangle and the pointer clip then agree on displays scaled to 125 %, 150 %...
    using SetDpiCtx = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);
    if (auto set = reinterpret_cast<SetDpiCtx>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext")))
        set(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HINSTANCE inst = GetModuleHandleW(nullptr);

    HWND raw_wnd = nullptr;
    bool raw_registered = false;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = raw_wnd_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"vise-ctx-raw";
    RegisterClassExW(&wc);

    vctx::Engine engine;
    bool pad_on = false;
    int sdl_probe = 0, phys_scan = 0, reload_ticks = 0;
    bool physical = false, via_sdl = false, via_xinput = false, clipped = false, last_game_menu = false, last_vise_menu = false;
    bool xinput_rest = false; // slot 0 kept connected at rest (real pad passed through) while standing aside
    // VISE's proxy merges a real pad on slot 0 with ours (VISE with letilav0/VISE#94). Without it, a
    // real pad on slot 0 hides our pad on current VISE; older proxies let ours take the slot, and
    // then merge_real_pad folds the real one in here.
    bool proxy_merges = false;
    const char* last_why = "";
    int prev_seat = 0;
    vise_mnk::VirtualGamepad last_pad{};
    {
        wchar_t sys[MAX_PATH];
        const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            const std::wstring path = std::wstring(sys, n) + L"\\xinput1_4.dll";
            if (HMODULE real = LoadLibraryW(path.c_str()))
                g->real_get_state = reinterpret_cast<Runtime::GetStateFn>(GetProcAddress(real, "XInputGetState"));
        }
    }
    vctx::Context last_ctx = vctx::Context::Base;
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    auto last = start;

    for (;;) {
        if (MsgWaitForMultipleObjects(1, &g->stop, FALSE, 8, QS_ALLINPUT) == WAIT_OBJECT_0) break;
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        const auto now = clock::now();
        if (now - last < std::chrono::milliseconds(7)) continue;
        const float elapsed = std::chrono::duration<float>(now - last).count();
        last = now;
        const auto now_ms = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count());

        if (++reload_ticks >= 125) { reload_ticks = 0; load_bindings(false); }
        auto b = current_bindings();

        // Bridges: SDL3 once the runner has started its gamepads, XInput through VISE's proxy.
        if (!g->sdl.available() && --sdl_probe <= 0) {
            sdl_probe = 25;
            if (g->sdl.try_attach()) log(VISE_LOG_INFO, "SDL3 virtual controller attached");
        }
        if (!g->xinput.available()) g->xinput.attach();
        if (--phys_scan <= 0) {
            phys_scan = 12;
            const bool now_physical = g->xinput.has_physical_pad(0) || (g->sdl.available() && g->sdl.has_physical_pad());
            if (now_physical != physical) {
                log(VISE_LOG_INFO, now_physical ? "controller connected: keyboard, mouse and controller all work"
                                                : "controller gone: keyboard and mouse");
                physical = now_physical;
            }
        }
        // SDL runners (cnf larp and forks) list our virtual pad beside the real ones and join
        // them; only runners without SDL get the XInput proxy's slot 0 (real pad folded in).
        const bool use_sdl = g->sdl.available();
        // XInput only once SDL had time to start (cnf starts it a few seconds in), so an SDL
        // runner never sees a passing XInput pad.
        const bool sdl_grace = now - start < std::chrono::seconds(20);
        const bool use_xinput = !use_sdl && !sdl_grace && g->xinput.available();
        if (use_sdl != via_sdl || use_xinput != via_xinput) {
            log(VISE_LOG_INFO, use_sdl      ? "output: SDL3 virtual controller (joined with any real pad by the runner)"
                               : use_xinput ? "output: XInput slot 0"
                                            : "output: none yet, keys go to the runner untouched");
            if (via_xinput && !use_xinput) {
                g->xinput.set_virtual_pad(nullptr, false);
                g->xinput.set_virtual_pad_merge(false);
                proxy_merges = false;
                xinput_rest = false;
            }
            if (use_xinput && !via_xinput) {
                proxy_merges = g->xinput.set_virtual_pad_merge(true);
                log(VISE_LOG_INFO, proxy_merges
                                       ? "XInput: VISE merges a real pad on slot 0 with the keys"
                                       : "XInput: this VISE can't merge pads; a real pad on slot 0 may take over from the keys "
                                         "(VISE newer than 0.3.2 merges them)");
            }
            via_sdl = use_sdl;
            via_xinput = use_xinput;
        }

        // Stick look needs raw mouse; only registered in that mode (it would take the runner's otherwise).
        const bool want_raw = b && b->mouse_look == vctx::MouseLook::Stick;
        if (want_raw && !raw_registered) {
            if (!raw_wnd) raw_wnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, inst, nullptr);
            RAWINPUTDEVICE rid{0x01, 0x02, RIDEV_INPUTSINK, raw_wnd};
            raw_registered = raw_wnd && RegisterRawInputDevices(&rid, 1, sizeof(rid));
        }

        // The VISE menu, or the game's map / pause menu: the runner's own mouse handles those
        // (hover, click = A, on the map click sets a waypoint), so nothing is taken.
        const bool game_menu = game_menu_open();
        if (game_menu != last_game_menu) {
            log(VISE_LOG_DEBUG, game_menu ? "game menu or map open: standing aside" : "back in play");
            last_game_menu = game_menu;
        }
        const bool vise_menu = g->xinput.suppress_mask() != 0;
        if (vise_menu != last_vise_menu) {
            log(VISE_LOG_INFO, vise_menu ? "VISE menu open: standing aside (close it to drive or fly with the keys)"
                                         : "VISE menu closed");
            last_vise_menu = vise_menu;
        }
        const bool menu = vise_menu || game_menu;
        // Keys are only taken while there is somewhere to send them.
        const bool on = b && b->enabled && game_focused() && !menu && (use_sdl || use_xinput);
        // The game's picture on screen, kept while it has focus (also on its map and menus).
        const bool focused = game_focused();
        if (focused) {
            const HWND w = GetForegroundWindow();
            RECT r{};
            if (GetClientRect(w, &r)) {
                POINT tl{r.left, r.top}, br{r.right, r.bottom};
                ClientToScreen(w, &tl);
                ClientToScreen(w, &br);
                g->game_l = tl.x; g->game_t = tl.y; g->game_r = br.x; g->game_b = br.y;
            }
        }
        g->focused = focused;
        g->game_wnd = on ? GetForegroundWindow() : nullptr;
        g->active = on;
        {
            const char* why = on ? "active"
                              : !b ? "off: no usable vise-ctx.ini"
                              : !b->enabled ? "off: Enabled = 0"
                              : !focused ? "off: game window not focused"
                              : vise_menu ? "off: VISE menu open"
                              : game_menu ? "off: game map / menu / pause"
                                          : "off: no output to the game yet";
            if (why != last_why) {
                log(VISE_LOG_DEBUG, std::string("state: ") + why);
                last_why = why;
            }
        }
        // Stick look: park the pointer in the middle of the game so it can't wander off
        // or click other windows; raw mouse movement still reaches the stick.
        const bool want_clip = on && b->mouse_look == vctx::MouseLook::Stick;
        if (want_clip) {
            RECT r{};
            const HWND w = g->game_wnd.load();
            if (w && GetClientRect(w, &r)) {
                POINT c{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
                ClientToScreen(w, &c);
                RECT box{c.x, c.y, c.x + 1, c.y + 1};
                ClipCursor(&box);
                cursor_hook(w);
                if (!clipped) {
                    g->hide_cursor = true;
                    SetCursorPos(c.x, c.y);
                }
                clipped = true;
            }
        } else if (clipped) {
            ClipCursor(nullptr);
            g->hide_cursor = false;
            cursor_refresh();
            clipped = false;
        }
        if (!on) {
            engine.reset();
            g_ads_now = 1.0f;
            { std::lock_guard lock(g->wheel_mutex); g->wheel.clear(); g->tilt.clear(); }
            g->raw_dx = 0; g->raw_dy = 0;
            if (pad_on) {
                // The virtual controller stays connected, at rest: unplugging it pauses the game
                // with "controller disconnected". SDL: once. XInput: below, every tick.
                const vise_mnk::VirtualGamepad rest{};
                if (via_sdl) g->sdl.set_virtual_pad(&rest, true);
                xinput_rest = via_xinput;
                pad_on = false;
            }
            if (xinput_rest) {
                // Slot 0 is ours now: pass a real pad on slot 0 through, so it still works here.
                vise_mnk::VirtualGamepad rest{};
                if (!proxy_merges && g->real_get_state) merge_real_pad(rest);
                g->xinput.set_virtual_pad(&rest, true);
            }
            continue;
        }

        std::optional<std::uint8_t> wheel_key, tilt_key;
        {
            std::lock_guard lock(g->wheel_mutex);
            wheel_key = g->wheel.poll(now_ms);
            tilt_key = g->tilt.poll(now_ms);
        }
        vctx::StepInput in;
        in.now_ms = now_ms;
        in.elapsed_s = elapsed;
        in.held = [&](std::uint8_t vk) {
            if (vk == vctx::kWheelUp || vk == vctx::kWheelDown) return wheel_key == vk;
            if (vk == vctx::kWheelLeft || vk == vctx::kWheelRight) return tilt_key == vk;
            return g->down[vk].load();
        };
        in.seat = static_cast<vctx::Seat>(g->seat.load());
        const int ua = g->unarmed.load();
        if (ua >= 0) in.unarmed = ua == 1;
        in.mouse_dx = static_cast<float>(g->raw_dx.exchange(0));
        in.mouse_dy = static_cast<float>(g->raw_dy.exchange(0));

        const auto out = engine.step(*b, in);
        g->ctx = static_cast<int>(out.ctx);

        // Getting in or out with keys held: keyboard keys change job at once, no re-press. In:
        // a held key the vehicle's layer re-binds (W = gas) is taken from the runner, which is
        // told it went up. Out: a held key the plugin had and the runner plays on foot goes back
        // to it, told it went down (the real release then reaches it). Mouse buttons are not
        // handed over (no surprise shot), nor is anything on the weapon wheel's step-aside.
        const int seat_now = static_cast<int>(in.seat);
        if (seat_now != prev_seat) {
            const bool in_now = seat_now != 0;
            for (int i = 8; i < 255; ++i) {
                const auto vk = static_cast<std::uint8_t>(i);
                if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN ||
                    vk == VK_LMENU || vk == VK_RMENU || vctx::is_pseudo_key(vk) || !g->down[vk].load())
                    continue;
                const std::uint8_t gen = generic_of(vk);
                const bool layer_key = vctx::owner(*b, out.ctx, vk) != 0 || (gen && vctx::owner(*b, out.ctx, gen) != 0);
                if (in_now && layer_key) {
                    if (b->layers_only && !g->swallowed_down[vk].exchange(true)) inject_key(vk, false);
                    engine.take_over(vk);
                    if (gen) engine.take_over(gen);
                } else if (!in_now) {
                    if (b->layers_only && !layer_key && g->swallowed_down[vk].exchange(false)) {
                        inject_key(vk, true);
                        if (!g->down[vk].load()) inject_key(vk, false); // let go meanwhile
                    }
                    engine.take_over(vk);
                    if (gen) engine.take_over(gen);
                }
            }
            prev_seat = seat_now;
        }
        // Aiming = a key of the base LT (aim) held, on foot; with or without an [Aiming] layer.
        bool aim_held = false;
        for (auto vk : b->base.axes[vctx::LT]) aim_held = aim_held || g->down[vk].load();
        const bool on_foot = static_cast<vctx::Seat>(g->seat.load()) == vctx::Seat::None && !g->in_vehicle.load();
        g_ads_now = (b->mouse_look == vctx::MouseLook::Game && aim_held && on_foot) ? b->ads : 1.0f;
        if (out.ctx != last_ctx) {
            log(VISE_LOG_DEBUG, std::string("context: ") + vctx::context_name(out.ctx));
            last_ctx = out.ctx;
        }
        vise_mnk::VirtualGamepad pad{};
        pad.wButtons = out.pad.buttons;
        pad.bLeftTrigger = out.pad.lt;
        pad.bRightTrigger = out.pad.rt;
        pad.sThumbLX = out.pad.lx;
        pad.sThumbLY = out.pad.ly;
        pad.sThumbRX = out.pad.rx;
        pad.sThumbRY = out.pad.ry;
        if (!(pad == last_pad)) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "pad out: buttons=%04X LT=%u RT=%u left=(%d,%d) right=(%d,%d) [%s]",
                          pad.wButtons, pad.bLeftTrigger, pad.bRightTrigger, pad.sThumbLX, pad.sThumbLY, pad.sThumbRX,
                          pad.sThumbRY, vctx::context_name(out.ctx));
            log(VISE_LOG_DEBUG, buf);
            last_pad = pad;
        }
        if (use_xinput) {
            if (!proxy_merges && g->real_get_state) merge_real_pad(pad);
            g->xinput.set_virtual_pad(&pad, true);
        }
        if (use_sdl) g->sdl.set_virtual_pad(&pad, true);
        pad_on = true;
    }

    g->active = false;
    if (clipped) ClipCursor(nullptr);
    g->hide_cursor = false;
    cursor_unhook();
    if (clipped) cursor_refresh();
    if (pad_on || xinput_rest) {
        g->xinput.set_virtual_pad(nullptr, false);
        g->sdl.set_virtual_pad(nullptr, false);
    }
    if (proxy_merges) g->xinput.set_virtual_pad_merge(false);
    if (raw_registered) {
        RAWINPUTDEVICE rid{0x01, 0x02, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&rid, 1, sizeof(rid));
    }
    if (raw_wnd) DestroyWindow(raw_wnd);
    UnregisterClassW(wc.lpszClassName, inst);
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    if (!info || !host->log || !host->register_tick) return VISE_ERR_INVALID_ARG;
    if (g) return VISE_ERR_ALREADY_REGISTERED;
    try {
        g = std::make_unique<Runtime>();
        g->host = host;
        g->ini = module_dir() / "vise-ctx.ini";
        load_bindings(true);
        if (GetModuleHandleW(L"vise-mnk.asi"))
            log(VISE_LOG_WARN, "vise-mnk.asi is loaded too: both drive the virtual controller. Move vise-mnk.asi to plugins\\.disabled.");
        const vise::Host h(host);
        if (!h.has_natives()) log(VISE_LOG_WARN, "no natives on this host: the [Driving], [Flying] and [Unarmed] layers stay off");
        else if (h.register_tick(&on_tick, nullptr, &g->tick) != VISE_OK) log(VISE_LOG_WARN, "no script tick: vehicle layers off");
        g->stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g->thread = std::thread(input_thread);
        g->hook_thread = std::thread(hook_thread);
        if (const char* why = cam_install()) log(VISE_LOG_WARN, std::string("VehicleCamera: not hooked: ") + why);
        else log(VISE_LOG_INFO, "VehicleCamera: auto-centre hooked (auto / off / on in vise-ctx.ini)");
        if (g_game_base.load()) {
            if (aks_hook_install()) log(VISE_LOG_INFO, "map and menu clicks: release race fixed");
            else log(VISE_LOG_WARN, "map and menu clicks: this runner's button check could not be wrapped");
        }
        log(VISE_LOG_INFO, ads_hook_install() ? "AdsSensitivity: on for the runner's own mouse aim"
                                              : "AdsSensitivity: this runner's mouse aim can't be scaled (stick look only)");
    } catch (...) {
        g.reset();
        return VISE_ERR_INTERNAL;
    }
    vise::fill_info(info, kName, kVersion, kAuthor);
    log(VISE_LOG_INFO, std::string("v") + std::string(kVersion) + " up - by Claud711, " + std::string(kHome) + " (" + vise_ctx_origin + ")");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (!g || host != g->host) return;
    if (vise_handle_valid(g->tick)) vise::Host(host).unregister_tick(g->tick);
    if (g->stop) SetEvent(g->stop);
    if (g->thread.joinable()) g->thread.join();
    for (int i = 0; i < 100 && !g->hook_tid.load(); ++i) Sleep(10);
    if (DWORD t = g->hook_tid.load()) PostThreadMessageW(t, WM_QUIT, 0, 0);
    if (g->hook_thread.joinable()) g->hook_thread.join();
    ads_hook_remove();
    aks_hook_remove();
    cam_remove();
    if (g->stop) CloseHandle(g->stop);
    log(VISE_LOG_INFO, "shut down");
    g.reset();
}
