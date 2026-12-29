#include "display.h"

#include "engine.h"
#include "features.h"
#include "log.h"
#include "overlay.h"
#include "settings.h"

#include <MinHook.h>
#include <d3d9.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>

// The game makes one window (0x784A10: without a frame, over the whole screen, above every other) and one kind of device:
// exclusive full screen. LCGoLHook gives the window its frame and its place right before it is shown for the first time, and
// puts "in a window" into the present parameters whenever the game works them out (0x5CE1F0). For everything else the game's own
// code is used: its answer to other graphics options (Init, 0x60BEC0) makes the device anew, and all that is on it.
namespace Display {
namespace {
// PCDeviceManager
constexpr std::size_t kStatus = 0x10, kWindowOf = 0x14, kDirect3D = 0x1C, kDevice = 0x20;
constexpr std::size_t kOptions = 0x15C, kOptionsBytes = 0x4C;     // the graphics options the device was made with
constexpr std::uintptr_t kGamesOptions = 0xA33920;                // the game's own copy of them (0x4325F0 takes it from there)
constexpr std::size_t kParameters = 0x1F8;                        // its D3DPRESENT_PARAMETERS
constexpr std::size_t kAdapterCount = 0x274, kAdapters = 0x27C, kAdapterBytes = 0x68C;
// (in the options)
constexpr std::size_t kAdapter = 0, kShape = 8, kVsync = 0xC, kThreeBuffers = 0x18, kBrightness = 0x2C, kContrast = 0x30;

constexpr LONG_PTR kFramed = WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
constexpr LONG_PTR kBare = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
constexpr LONG kSmallestWidth = 640, kSmallestHeight = 360;

using PresentParametersFn = bool(__thiscall*)(void* manager, void* options);
using MonitorRectFn = bool(__thiscall*)(void* manager, unsigned adapter, RECT* out);
using InitFn = bool(__thiscall*)(void* manager, HWND window, void* options);
using ShowWindowFn = BOOL(WINAPI*)(HWND, int);
using MouseEventFn = void(WINAPI*)(DWORD, DWORD, DWORD, DWORD, ULONG_PTR);
PresentParametersFn g_presentParameters = nullptr;
MonitorRectFn g_monitorRect = nullptr;
ShowWindowFn g_showWindow = nullptr;
MouseEventFn g_mouseEvent = nullptr;

bool g_available = false;
std::atomic_int g_mode{kGames};       // what the window is now
std::atomic_int g_asked{-1};          // what it is to be
Mode g_start = kBorderless;           // what the last run ended with
bool g_started = false, g_gamesNext = false;
HWND g_window = nullptr;
std::atomic_bool g_away{false};       // Windows has said so
std::atomic_bool g_cover{false};      // the screen, or the window's place on it, has changed
bool g_dressing = false;
int g_around = 0;                     // the game's own functions are at the device
SIZE g_resolution{};                  // the user's choice in the game's options
SIZE g_client{};                      // the window's last size that was one (minimised it has none)
SIZE g_refused{};                     // ... for which no device could be made
bool g_shapeOurs = false;
std::uint32_t g_usersShape = 0;

D3DPRESENT_PARAMETERS& Parameters(std::uintptr_t manager) { return Mem::At<D3DPRESENT_PARAMETERS>(manager + kParameters); }

// The game never sets this flag of its own: with it, it leaves the window's frame and place alone (0x57BAC0). It does not take
// the mouse then either, so it is off while the window's procedure has a mouse message.
void KeepGameOff(bool off) { Mem::At<std::uint32_t>(Address::kWindowed) = off ? 1u : 0u; }

SIZE ClientSize(HWND window) {
    RECT client{};
    if (!IsIconic(window) && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0) g_client = {client.right, client.bottom};
    return g_client;
}

// ---- the window's frame, size and place ----------------------------------------------------------------------------------
void KeepPlace(HWND window) {
    RECT place{}, client{};
    if (g_mode != kWindow || IsIconic(window) || IsZoomed(window) || !GetWindowRect(window, &place) || !GetClientRect(window, &client)) return;
    Settings::SetInt(L"Display", L"X", place.left);
    Settings::SetInt(L"Display", L"Y", place.top);
    Settings::SetInt(L"Display", L"Width", client.right);
    Settings::SetInt(L"Display", L"Height", client.bottom);
}

void Dress(HWND window, Mode mode) {
    if (IsZoomed(window) || IsIconic(window)) g_showWindow(window, SW_RESTORE);
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    g_dressing = true;
    const LONG_PTR shown = GetWindowLongPtrW(window, GWL_STYLE) & WS_VISIBLE;
    SetWindowLongPtrW(window, GWL_STYLE, (mode == kWindow ? kFramed : kBare) | shown);
    constexpr UINT kFlags = SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE;
    if (mode == kBorderless) {
        const RECT& all = monitor.rcMonitor;
        SetWindowPos(window, HWND_NOTOPMOST, all.left, all.top, all.right - all.left, all.bottom - all.top, kFlags);
    } else {
        // where it was the last time; at first three quarters of the screen, in its middle
        int width = Settings::GetInt(L"Display", L"Width", 0), height = Settings::GetInt(L"Display", L"Height", 0);
        bool kept = width >= kSmallestWidth && height >= kSmallestHeight && Settings::Has(L"Display", L"X") && Settings::Has(L"Display", L"Y");
        int x = Settings::GetInt(L"Display", L"X", 0), y = Settings::GetInt(L"Display", L"Y", 0);
        if (kept) {
            const RECT title{x + 40, y, x + 40 + width / 2, y + 30};   // (what it is taken hold of by must be on a screen)
            const HMONITOR there = MonitorFromRect(&title, MONITOR_DEFAULTTONULL);
            kept = there && GetMonitorInfoW(there, &monitor) && y >= monitor.rcWork.top - 8;
        }
        const RECT screen = monitor.rcMonitor, work = monitor.rcWork;
        if (width < kSmallestWidth || height < kSmallestHeight) {
            width = (screen.right - screen.left) * 3 / 4;
            height = (screen.bottom - screen.top) * 3 / 4;
        }
        RECT frame{0, 0, width, height};
        AdjustWindowRectEx(&frame, static_cast<DWORD>(kFramed), FALSE, 0);
        // (the frame's thickness is the screen's own: what it leaves for the picture is put right once it is known)
        for (int turn = 0; turn < 2; ++turn) {
            int outerWidth = std::min<int>(frame.right - frame.left, work.right - work.left);
            int outerHeight = std::min<int>(frame.bottom - frame.top, work.bottom - work.top);
            if (!kept) {
                x = work.left + (work.right - work.left - outerWidth) / 2;
                y = work.top + (work.bottom - work.top - outerHeight) / 2;
            }
            SetWindowPos(window, HWND_NOTOPMOST, x, y, outerWidth, outerHeight, kFlags);
            RECT client{};
            if (!GetClientRect(window, &client) || (client.right == width && client.bottom == height)) break;
            frame.right += width - client.right;
            frame.bottom += height - client.bottom;
        }
    }
    g_dressing = false;
    ClientSize(window);
}

bool GamesWindow(HWND window) {
    wchar_t name[16]{};
    return GetClassNameW(window, name, 16) && !std::wcscmp(name, L"LCGOL");
}
// The game has made its window and shows it, "maximised" (0x784B06). No device is there yet.
BOOL WINAPI HookShowWindow(HWND window, int how) {
    if (!g_window && how == SW_SHOWMAXIMIZED && GamesWindow(window)) {
        g_window = window;
        if (g_available && g_start != kGames) {
            g_started = true;
            g_mode = g_start;
            KeepGameOff(true);
            SetClassLongPtrW(window, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(GetStockObject(BLACK_BRUSH)));
            Dress(window, g_start);
            how = SW_SHOWNORMAL;
            RECT client{};
            GetClientRect(window, &client);
            Log::Writef("Display: %s from the start, %ld x %ld", Name(g_start), client.right, client.bottom);
        }
    }
    return g_showWindow(window, how);
}

// ---- the device ----------------------------------------------------------------------------------------------------------
// The game's present parameters for its options, made into a window's.
bool __fastcall HookPresentParameters(void* manager, void*, void* options) {
    if (!g_presentParameters(manager, options)) return false;
    const auto at = reinterpret_cast<std::uintptr_t>(manager);
    D3DPRESENT_PARAMETERS& made = Parameters(at);
    g_resolution = {LONG(made.BackBufferWidth), LONG(made.BackBufferHeight)};
    if (g_mode == kGames) return true;
    made.Windowed = TRUE;
    made.FullScreen_RefreshRateInHz = 0;
    if (made.PresentationInterval != D3DPRESENT_INTERVAL_IMMEDIATE) made.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    if (g_mode == kWindow) {
        const SIZE client = ClientSize(Mem::At<HWND>(at + kWindowOf));
        if (client.cx > 0 && client.cy > 0) {
            made.BackBufferWidth = client.cx;
            made.BackBufferHeight = client.cy;
        }
    }
    // (borderless keeps the resolution chosen in the game's options: Windows stretches it over the screen)
    auto* direct3d = Mem::At<IDirect3D9*>(at + kDirect3D);
    const auto adapter = Mem::At<std::uint32_t>(reinterpret_cast<std::uintptr_t>(options) + kAdapter);
    if (direct3d && adapter < Mem::At<std::uint32_t>(at + kAdapterCount) && made.MultiSampleType != D3DMULTISAMPLE_NONE) {
        const auto number = Mem::At<std::uint32_t>(Mem::At<std::uintptr_t>(at + kAdapters) + adapter * kAdapterBytes);
        const auto levels = [&](D3DMULTISAMPLE_TYPE type) -> DWORD {
            DWORD count = 0;
            return SUCCEEDED(direct3d->CheckDeviceMultiSampleType(number, D3DDEVTYPE_HAL, made.BackBufferFormat, TRUE, type, &count)) ? count : 0;
        };
        const DWORD there = levels(made.MultiSampleType);
        if (made.MultiSampleQuality >= there) {
            Log::Writef("Display: the graphics card has no anti-aliasing %d.%lu for a window: %s", int(made.MultiSampleType), made.MultiSampleQuality,
                        there ? "its plain one is used" : "none is used");
            if (!there) made.MultiSampleType = D3DMULTISAMPLE_NONE;
            made.MultiSampleQuality = 0;
        }
    }
    return true;
}

// Everything on the device made anew, by the game's own function for changed graphics options. It does nothing for options that
// are the ones it has: so one of those that need a new device is noted there as "on" in another way than it is.
bool Renew(std::uintptr_t manager, HWND window) {
    std::uint8_t wanted[kOptionsBytes];
    std::memcpy(wanted, reinterpret_cast<const void*>(manager + kOptions), sizeof(wanted));   // (within AroundDevice: the user's own)
    const std::size_t which = wanted[kVsync] ? kVsync : kThreeBuffers;
    auto& noted = Mem::At<std::uint8_t>(manager + kOptions + which);
    const std::uint8_t other = wanted[which] == 1 ? 2 : 1;
    noted = other;
    const InitFn init = Mem::At<InitFn>(Mem::At<std::uintptr_t>(manager));
    const bool made = init(reinterpret_cast<void*>(manager), window, wanted);
    // (Windows refused: the game went back to the options its device had, and everybody has been told of them)
    auto& games = Mem::At<std::uint8_t>(kGamesOptions + which);
    if (noted == other) noted = wanted[which];
    if (games == other) games = wanted[which];
    return made && Mem::At<int>(manager + kStatus) == 0;
}

// The picture's shape as the game reckons with it (its option "aspect ratio", in ten thousandths): in a window, the window's.
void PutShape(std::uintptr_t manager) {
    const D3DPRESENT_PARAMETERS& made = Parameters(manager);
    if (g_shapeOurs || g_mode != kWindow || !made.Windowed || !made.BackBufferHeight) return;
    auto& shape = Mem::At<std::uint32_t>(manager + kOptions + kShape);
    g_usersShape = shape;
    shape = (made.BackBufferWidth * 10000u + made.BackBufferHeight / 2) / made.BackBufferHeight;
    g_shapeOurs = true;
}
void TakeShapeBack(std::uintptr_t manager) {
    if (!g_shapeOurs) return;
    Mem::At<std::uint32_t>(manager + kOptions + kShape) = g_usersShape;
    g_shapeOurs = false;
}

// ---- the mouse -----------------------------------------------------------------------------------------------------------
// The game asks where its screen is before it holds the mouse in it and reckons its place (and once for its window).
bool __fastcall HookMonitorRect(void* manager, void*, unsigned adapter, RECT* out) {
    if (g_mode != kGames && g_window && out) {
        POINT corner{};
        const SIZE client = ClientSize(g_window);
        if (client.cx > 0 && client.cy > 0 && ClientToScreen(g_window, &corner)) {
            *out = {corner.x, corner.y, corner.x + client.cx, corner.y + client.cy};
            return true;
        }
    }
    return g_monitorRect(manager, adapter, out);
}
// Once a turn the game puts the mouse where it is and has it "moved" by nothing. Not while another window has it.
void WINAPI HookMouseEvent(DWORD flags, DWORD x, DWORD y, DWORD data, ULONG_PTR extra) {
    if (!Behind()) g_mouseEvent(flags, x, y, data, extra);
}

// ---- another window in front ---------------------------------------------------------------------------------------------
// With "Do not pause on focus loss" off the game stands still, as it does in its own full screen: only its messages are read, its
// sound is held, and its pause menu is open when it goes on (features.cpp tells it that its picture is not in front).
bool g_held = false;
bool PumpAgain() {
    static bool s_before = false;
    const bool waits = Waits();
    const bool again = waits && s_before;   // (one turn goes by first: the game opens its pause menu)
    s_before = waits;
    if (again) {
        if (!g_held) {
            g_held = true;
            reinterpret_cast<void(__cdecl*)()>(Address::HoldSound)();
            Log::Write("Display: another window is in front: the game waits");
        }
        reinterpret_cast<void(__cdecl*)(int)>(Address::StepSound)(0);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
    } else if (g_held) {
        g_held = false;
        reinterpret_cast<void(__cdecl*)()>(Address::ReleaseSound)();
        Log::Write("Display: the game goes on");
    }
    return again;
}
// Minimised, no picture waits for the screen: the game would run as fast as it can.
void PumpTick() {
    if (g_mode != kGames && g_window && IsIconic(g_window) && !Engine::Loading()) Sleep(15);
}

// The game's exe does not say that it knows screens with enlarged writing: Windows would tell it a smaller screen and enlarge
// what it draws. (In its own full screen Windows does not.)
void OwnPixels() {
    using SetContextFn = BOOL(WINAPI*)(HANDLE);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const auto set = reinterpret_cast<SetContextFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    const HANDLE perMonitor2 = reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-4));
    if ((set && set(perMonitor2)) || SetProcessDPIAware()) return;
    Log::Writef("Display: the screen's own pixels could not be asked for (%lu)", GetLastError());
}
}  // namespace

void Init() {
    const int kept = Settings::GetInt(L"Display", L"Mode", kBorderless);
    g_start = kept == kGames || kept == kWindow ? static_cast<Mode>(kept) : kBorderless;
    g_gamesNext = g_start == kGames;
    std::string why;
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const auto hookUser = [&](const char* name, void* detour, void** original) {
        void* target = reinterpret_cast<void*>(GetProcAddress(user32, name));
        return target && MH_CreateHook(target, detour, original) == MH_OK;
    };
    g_available = Engine::Matches({Address::DeviceInit, Address::HoldSound, Address::ReleaseSound, Address::StepSound}, why) &&
                  hookUser("ShowWindow", reinterpret_cast<void*>(&HookShowWindow), reinterpret_cast<void**>(&g_showWindow)) &&
                  hookUser("mouse_event", reinterpret_cast<void*>(&HookMouseEvent), reinterpret_cast<void**>(&g_mouseEvent)) &&
                  Engine::Hook(Address::MonitorRect, reinterpret_cast<void*>(&HookMonitorRect), reinterpret_cast<void**>(&g_monitorRect)) &&
                  Engine::Hook(Address::PresentParameters, reinterpret_cast<void*>(&HookPresentParameters),
                               reinterpret_cast<void**>(&g_presentParameters)) &&
                  Engine::AddPumpTick(&PumpTick);
    if (!g_available) {
        Log::Write("Display: F7 unavailable" + (why.empty() ? std::string() : " (" + why + ")") + ": the game stays in its own full screen");
        return;
    }
    Engine::PumpAgain(&PumpAgain);
    if (g_start != kGames) OwnPixels();
    Log::Writef("Display: F7 ready, the game starts in %s", Name(g_start));
}
bool Available() { return g_available; }
Mode Current() { return static_cast<Mode>(g_mode.load()); }
const char* Name(Mode mode) { return mode == kBorderless ? "borderless full screen" : mode == kWindow ? "window" : "the game's own full screen"; }
void Request(Mode mode) {
    if (g_available) g_asked = mode;
}
void RequestToggle() { Request(g_mode == kBorderless ? kWindow : kBorderless); }
bool GamesNextTime() { return g_gamesNext; }
void SetGamesNextTime(bool on) {
    g_gamesNext = on;
    const int now = g_mode == kWindow ? kWindow : kBorderless;
    Settings::SetInt(L"Display", L"Mode", on ? kGames : now);
}

bool Behind() {
    const HWND front = GetForegroundWindow();
    if (!g_window || front == g_window) return false;
    DWORD process = 0;
    if (front) GetWindowThreadProcessId(front, &process);
    return process != GetCurrentProcessId();
}
bool Waits() {
    return g_away && g_mode != kGames && !Features::DoNotPauseOnFocusLoss() && Mem::At<int>(Address::kDontSleepOnFocusLoss) == 0 && !Engine::Online();
}

bool HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) {
    result = 0;
    switch (message) {
        case WM_ACTIVATEAPP:
            if (window == g_window || !g_window) g_away = wParam == FALSE;
            break;
        case WM_MOUSEMOVE:   // (over a part of the window that others do not cover)
            return Behind();
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED: g_cover = true; break;
        case WM_MOVE:
            if (!g_dressing) g_cover = true;
            break;
        case WM_EXITSIZEMOVE:
            KeepPlace(window);
            g_cover = true;
            break;
        case WM_GETMINMAXINFO:
            if (g_mode == kWindow) {
                RECT frame{0, 0, kSmallestWidth, kSmallestHeight};
                AdjustWindowRectEx(&frame, static_cast<DWORD>(kFramed), FALSE, 0);
                reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {frame.right - frame.left, frame.bottom - frame.top};
            }
            break;
        default: break;
    }
    return false;
}
void BeforeGames(UINT message) {
    if (message == WM_MOUSEMOVE && g_mode != kGames) KeepGameOff(false);
}
void AfterGames(UINT message) {
    if (message != WM_MOUSEMOVE || g_mode == kGames) return;
    KeepGameOff(true);
    // (it hides Windows' own pointer once more with every movement: once is enough, and quickly undone)
    if (ShowCursor(TRUE) >= 0) ShowCursor(FALSE);
}

AroundDevice::AroundDevice(std::uintptr_t manager) : manager_(manager) {
    if (!g_around++) TakeShapeBack(manager_);
}
AroundDevice::~AroundDevice() {
    if (--g_around) return;
    PutShape(manager_);
    // (-3, -4: no device can be made. The game asks with a dialog of its own then, and wants its window as it was)
    const int status = Mem::At<int>(manager_ + kStatus);
    if (g_mode != kGames) KeepGameOff(status != -3 && status != -4);
}

void BeforeCheck(std::uintptr_t manager) {
    if (!g_available || g_around) return;
    HWND window = Mem::At<HWND>(manager + kWindowOf);
    auto* device = Mem::At<IDirect3DDevice9*>(manager + kDevice);
    if (!window || !device) return;
    if (!g_window) g_window = window;
    if (!g_started) {   // (the window was there before LCGoLHook)
        g_started = true;
        if (g_start != kGames) Request(g_start);
    }
    const int asked = g_asked.load();
    const bool changes = asked >= 0 && asked != g_mode;
    if (!changes) g_asked = -1;
    if (!changes && g_mode == kGames) return;
    const D3DPRESENT_PARAMETERS& made = Parameters(manager);
    const auto otherSize = [&] {
        const SIZE size = g_mode == kWindow ? ClientSize(window) : g_resolution;
        if (size.cx <= 0 || size.cy <= 0 || (size.cx == LONG(made.BackBufferWidth) && size.cy == LONG(made.BackBufferHeight))) return false;
        return size.cx != g_refused.cx || size.cy != g_refused.cy;
    };
    if (!changes && !g_cover && !otherSize()) return;
    if (device->TestCooperativeLevel() != D3D_OK) return;   // (when it is back)

    const bool wasGames = g_mode == kGames;
    if (changes) {
        g_asked = -1;
        g_refused = {};
        KeepPlace(window);
        if (asked == kGames) return;   // (from the next start only)
        g_mode = asked;
        g_gamesNext = false;
        Settings::SetInt(L"Display", L"Mode", asked);
        KeepGameOff(true);
        SetClassLongPtrW(window, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(GetStockObject(BLACK_BRUSH)));
        Dress(window, static_cast<Mode>(asked));
        g_cover = false;
    } else if (g_cover.exchange(false) && g_mode == kBorderless && !IsIconic(window)) {
        MONITORINFO monitor{sizeof(monitor)};
        RECT place{};
        if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor) && GetWindowRect(window, &place) &&
            !EqualRect(&monitor.rcMonitor, &place))
            Dress(window, kBorderless);
    }
    AroundDevice around(manager);
    bool good = true;
    if (wasGames || !made.Windowed || otherSize()) {
        const SIZE size = g_mode == kWindow ? ClientSize(window) : g_resolution;
        good = Renew(manager, window);
        if (!good) g_refused = size;
        if (wasGames) g_cover = true;   // (the screen may have another size without the game's)
        if (!changes) KeepPlace(window);
    }
    RECT client{};
    GetClientRect(window, &client);
    if (changes || !good)
        Log::Writef("Display: %s, %ld x %ld, picture %u x %u%s", Name(Current()), client.right, client.bottom, made.BackBufferWidth, made.BackBufferHeight,
                    good ? "" : ": the game could not make its device for it");
}

// ---- brightness and contrast ----------------------------------------------------------------------------------------------
// 0x565D20 makes the screen's gamma ramp of the two options (0 to 1, a half each as they come): it is a straight line. (Above
// its middle the brightness lifts the dark, below it takes from the light.)
Tone ToneOf(float brightness, float contrast) {
    const float above = std::max(0.0f, 0.5f * (brightness - 0.5f)), below = std::max(0.0f, 0.5f * (0.5f - brightness));
    return {contrast + 0.5f - above - below, above};
}
static Tone ToneFor(std::uintptr_t manager) {
    if (g_mode == kGames || !Parameters(manager).Windowed) return {1.0f, 0.0f};
    return ToneOf(Mem::At<float>(manager + kOptions + kBrightness), Mem::At<float>(manager + kOptions + kContrast));
}
bool HasColours(std::uintptr_t manager) {
    const Tone tone = ToneFor(manager);
    return std::fabs(tone.times - 1.0f) > 0.002f || tone.plus > 0.002f;
}
void Colours(std::uintptr_t manager, IDirect3DDevice9* device, unsigned width, unsigned height) {
    const Tone tone = ToneFor(manager);
    struct Corner {
        float x, y, z, w;
        D3DCOLOR colour;
    };
    const auto whole = [&](float grey, D3DBLEND source, D3DBLEND destination) {
        const int value = std::clamp(int(grey * 255.0f + 0.5f), 0, 255);
        const D3DCOLOR colour = D3DCOLOR_XRGB(value, value, value);
        const float right = float(width) - 0.5f, bottom = float(height) - 0.5f;
        const Corner corners[4] = {{-0.5f, -0.5f, 0, 1, colour}, {right, -0.5f, 0, 1, colour}, {-0.5f, bottom, 0, 1, colour}, {right, bottom, 0, 1, colour}};
        device->SetRenderState(D3DRS_SRCBLEND, source);
        device->SetRenderState(D3DRS_DESTBLEND, destination);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Corner));
    };
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    device->SetTexture(0, nullptr);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    constexpr struct {
        D3DRENDERSTATETYPE state;
        DWORD value;
    } kStates[] = {{D3DRS_ZENABLE, FALSE}, {D3DRS_ZWRITEENABLE, FALSE}, {D3DRS_STENCILENABLE, FALSE}, {D3DRS_ALPHATESTENABLE, FALSE},
                   {D3DRS_ALPHABLENDENABLE, TRUE}, {D3DRS_SEPARATEALPHABLENDENABLE, FALSE}, {D3DRS_BLENDOP, D3DBLENDOP_ADD},
                   {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_SHADEMODE, D3DSHADE_GOURAUD}, {D3DRS_LIGHTING, FALSE},
                   {D3DRS_FOGENABLE, FALSE}, {D3DRS_SCISSORTESTENABLE, FALSE}, {D3DRS_CLIPPING, TRUE}, {D3DRS_CLIPPLANEENABLE, 0},
                   {D3DRS_SRGBWRITEENABLE, FALSE}, {D3DRS_COLORWRITEENABLE, 7}};
    for (const auto& s : kStates) device->SetRenderState(s.state, s.value);
    if (tone.times > 1.0f) {   // (more than all there is in two goes)
        whole(tone.times - 1.0f, D3DBLEND_DESTCOLOR, D3DBLEND_ONE);
        if (tone.plus > 0.0f) whole(tone.plus, D3DBLEND_ONE, D3DBLEND_ONE);
    } else {
        const int part = std::clamp(int(tone.times * 255.0f + 0.5f), 0, 255);
        device->SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(part, part, part, part));
        whole(tone.plus, D3DBLEND_ONE, D3DBLEND_BLENDFACTOR);
    }
}
}  // namespace Display
