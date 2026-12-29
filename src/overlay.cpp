#include "overlay.h"

#include "character.h"
#include "display.h"
#include "engine.h"
#include "features.h"
#include "input.h"
#include "log.h"
#include "third_person.h"
#include "ui.h"

#include <MinHook.h>
#include <d3d9.h>
#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace Overlay {
namespace {
// ---- the game's Direct3D (Underworld's PCDeviceManager, PCRenderDevice and PCRenderContext) -----------------------------
// The game makes a frame on its main thread and has it drawn and shown by a render thread. Its device manager and its
// window's render context get function tables with ours in them: the manager's to let the menu's own Direct3D objects go
// before the device is reset or made again, the context's to draw the menu before the picture is shown.
constexpr std::size_t kManagerStatus = 0x10;    // 0 the device works, -2 lost ...
constexpr std::size_t kManagerWindow = 0x14, kManagerDevice = 0x20, kManagerJobs = 0x28C;
constexpr std::size_t kManagerInit = 0, kManagerCheck = 8;      // (in its function table)
constexpr std::size_t kRendererContext = 0xFC94;                // PCRenderDevice: the window's PCRenderContext*
constexpr std::size_t kContextSwapChain = 0x40, kContextPresent = 0x18;

using PresentFn = int(__thiscall*)(void* context, const RECT*, const RECT*, HWND);
using DeviceInitFn = bool(__thiscall*)(void* manager, HWND window, void* options);
using DeviceCheckFn = bool(__thiscall*)(void* manager);
using WaitForDrawingFn = void(__thiscall*)(void* jobs);
using RegisterClassFn = ATOM(WINAPI*)(const WNDCLASSW*);
using SetCursorPosFn = BOOL(WINAPI*)(int, int);
using ClipCursorFn = BOOL(WINAPI*)(const RECT*);
using SetCursorFn = HCURSOR(WINAPI*)(HCURSOR);
PresentFn g_present = nullptr;
DeviceInitFn g_deviceInit = nullptr;
DeviceCheckFn g_deviceCheck = nullptr;
const auto g_waitForDrawing = reinterpret_cast<WaitForDrawingFn>(Address::WaitForDrawing);
RegisterClassFn g_registerClass = nullptr;
SetCursorPosFn g_setCursorPos = nullptr;
ClipCursorFn g_clipCursor = nullptr;
SetCursorFn g_setCursor = nullptr;
Engine::FunctionTable g_managerTable, g_contextTable;

HWND g_window = nullptr;
WNDPROC g_windowProc = reinterpret_cast<WNDPROC>(Address::WindowProc);   // the game's own
std::atomic_bool g_windowOurs{false};   // the window's messages come to HookWindowProc first
// ImGui: its frames are made on the game's main thread and drawn on the render thread. The lock covers all of it.
std::recursive_mutex g_imgui;
IDirect3DDevice9* g_device = nullptr;   // the device the menu draws with (the backend holds a reference)
bool g_menuDrawn = false;               // a frame of the menu is ready to be drawn
std::atomic_bool g_context{false};      // ImGui's context and the window's part
std::atomic_bool g_failed{false};
std::atomic_bool g_menuOpen{false};
std::atomic_bool g_menuPassThrough{false};
std::atomic_bool g_playerInputLocked{false};
bool g_autoLockedPlayerInput = false;
HCURSOR g_arrowCursor = nullptr;
bool g_styleApplied = false;
int g_appliedUiTheme = -1;
float g_appliedUiScale = 1.0f;
std::atomic_uint g_pictureWidth{0}, g_pictureHeight{0};

bool OverlayOwnsInput() { return g_menuOpen && !g_menuPassThrough; }
// The mouse turns a camera of ours: the free camera, the 3rd person camera (the game's target is not used then).
bool CameraHasMouse() { return !OverlayOwnsInput() && (Features::FreeCamera() || ThirdPerson::TakesMouse()); }

// While the menu has the mouse the game neither holds the cursor in place nor in its window; while another program's window
// is in front the mouse is that program's.
BOOL WINAPI HookSetCursorPos(int x, int y) { return OverlayOwnsInput() || Display::Behind() ? TRUE : g_setCursorPos(x, y); }
BOOL WINAPI HookClipCursor(const RECT* rect) { return Display::Behind() ? TRUE : g_clipCursor(OverlayOwnsInput() ? nullptr : rect); }
HCURSOR WINAPI HookSetCursor(HCURSOR cursor) { return g_setCursor(CameraHasMouse() && !Display::Behind() ? nullptr : cursor); }
// The mouse free to go anywhere, and seen over the game's window as well.
void LetMouseGo() {
    if (g_clipCursor) g_clipCursor(nullptr);
    for (int i = 0; i < 100000 && ShowCursor(TRUE) < 0; ++i) {}
}

// The game's aiming cross goes where the mouse is moved, and stops at the picture's edges. It says nothing while the mouse
// turns a camera of ours, nor in the cutscenes between: it is not drawn then. The menus' pointer, its other shape, is.
using DrawCursorFn = void(__cdecl*)();
DrawCursorFn g_drawCursor = nullptr;
void __cdecl HookDrawCursor() {
    if (Mem::At<int>(Address::kCursorShape) == 1 &&
        (Features::FreeCamera() || ThirdPerson::TakesMouse() || (ThirdPerson::Enabled() && Engine::CinematicPlaying())))
        return;
    g_drawCursor();
}

void ApplyMenuFocusState() {
    if (!g_context) return;
    ImGuiIO& io = ImGui::GetIO();
    // (in a window it is Windows' own pointer: it must also be seen on the window's frame)
    const bool framed = Display::Current() == Display::kWindow;
    io.MouseDrawCursor = OverlayOwnsInput() && !framed;
    ImGui::GetStyle().MouseCursorScale = 1.0f;
    if (OverlayOwnsInput() && !Display::Behind()) {
        if (framed) LetMouseGo();
        else if (g_clipCursor) g_clipCursor(nullptr);
        if (!g_arrowCursor) g_arrowCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (g_arrowCursor) SetCursor(g_arrowCursor);
    }
}

// ROTTRFramework's style: ImGui's Dark (or Light, Classic) colors.
void ApplyStyle() {
    const int theme = std::clamp(UI::Theme(), 0, 2);
    if (g_styleApplied && g_appliedUiTheme == theme) return;
    switch (theme) {
        case 1: ImGui::StyleColorsLight(); break;
        case 2: ImGui::StyleColorsClassic(); break;
        default: ImGui::StyleColorsDark(); break;
    }
    g_styleApplied = true;
    g_appliedUiTheme = theme;
}
void ApplyUiScale() {
    const float requested = std::clamp(UI::Scale(), 1.0f, 2.5f);
    if (std::fabs(requested - g_appliedUiScale) <= 0.0001f) return;
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(requested / g_appliedUiScale);
    style.MouseCursorScale = 1.0f;
    ImGui::GetIO().FontGlobalScale = requested;
    g_appliedUiScale = requested;
}
// The first run: the menu's scale from the game's picture once its size has held for 120 frames, 1080 lines = 100%, the
// nearest of Settings > UI scale's sizes; saved, so the user's later choice is used from then on.
void ChooseFirstRunUiScale(UINT width, UINT height) {
    if (UI::ScaleSaved() || !width || !height) return;
    static UINT s_height = 0, s_width = 0;
    static int s_steady = 0;
    if (height != s_height || width != s_width) {
        s_height = height;
        s_width = width;
        s_steady = 0;
        return;
    }
    if (++s_steady < 120) return;
    static constexpr float kScales[] = {1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f};
    const float wanted = static_cast<float>(s_height) / 1080.0f;
    float best = kScales[0];
    for (const float scale : kScales)
        if (std::fabs(scale - wanted) < std::fabs(best - wanted)) best = scale;
    UI::SetScale(best, true);
    Log::Writef("UI: first run: the menu's scale %.0f%% for the game's %u x %u picture (Settings > UI scale changes it)", best * 100.0f,
                s_width, s_height);
}

// ---- the keys ------------------------------------------------------------------------------------------------------------
bool IsInputMessage(UINT msg) {
    return (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_INPUT;
}

// One of the hook's own keys, acted on when it is let go: true when it was one (the game never sees them).
bool OwnKey(WPARAM key, bool up) {
    switch (key) {
        case VK_F1:
            if (up) {
                if (Character::RequestNext()) Log::Write("Input: F1 the other part's character");
                else Log::Write("Input: F1 ignored; characters unavailable (" + Character::Status() + ")");
            }
            return true;
        case VK_F2:
            if (up) {
                const bool next = !Features::FlyModeEnabled();
                if (SetFlyModeEnabled(next)) Log::Writef("Input: F2 fly mode %s", next ? "enabled" : "disabled");
                else Log::Write("Input: F2 ignored; fly mode unavailable (" + Features::FlyModeStatus() + ")");
            }
            return true;
        case VK_F3:
            if (up) {
                const bool next = !Features::GamePaused();
                if (Features::SetGamePaused(next)) Log::Writef("Input: F3 %s game pause", next ? "enabled" : "disabled");
                else Log::Write("Input: F3 ignored; pause control unavailable (" + Features::PauseStatus() + ")");
            }
            return true;
        case VK_F4:
            if (up) {
                const bool next = !Features::FreeCamera();
                if (Features::FreeCameraAvailable() && SetFreeCameraEnabled(next))
                    Log::Writef("Input: F4 free camera %s", next ? "enabled" : "disabled");
                else Log::Write("Input: F4 ignored; free camera unavailable (" + Features::FreeCameraStatus() + ")");
            }
            return true;
        case VK_F5:
            if (up) {
                if (ThirdPerson::Available()) {
                    ThirdPerson::SetEnabled(!ThirdPerson::Enabled());
                    Log::Writef("Input: F5 3rd person camera %s", ThirdPerson::Enabled() ? "on" : "off");
                } else {
                    Log::Write("Input: F5 ignored; 3rd person camera unavailable (" + ThirdPerson::Status() + ")");
                }
            }
            return true;
        case VK_F6:
            if (up) {
                if (Features::HudAvailable()) {
                    const bool next = !Features::HudHidden();
                    Features::SetHudHidden(next);
                    Log::Writef("Input: F6 game UI %s", next ? "hidden" : "shown");
                } else {
                    Log::Write("Input: F6 ignored; game UI control unavailable");
                }
            }
            return true;
        case VK_F7:
            if (up) {
                if (Display::Available()) {
                    Log::Writef("Input: F7 %s", Display::Name(Display::Current() == Display::kBorderless ? Display::kWindow : Display::kBorderless));
                    Display::RequestToggle();
                } else {
                    Log::Write("Input: F7 ignored; the window cannot be changed");
                }
            }
            return true;
        case VK_F9:
            if (up) {
                if (Character::RequestNextOutfit()) Log::Write("Input: F9 next outfit or character");
                else Log::Write("Input: F9 ignored; nobody to change to, or busy (" + Character::Status() + ")");
            }
            return true;
        case VK_F11:
            if (up && !Features::RequestKillPlayer())
                Log::Write("Input: F11 ignored; kill unavailable (" + Features::PlayerKillStatus() + ")");
            return true;
        default: return false;
    }
}

DWORD g_windowThread = 0;

LRESULT WINAPI HookWindowProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (!g_windowThread) {
        g_windowThread = GetCurrentThreadId();
        Log::Writef("Overlay: the game window's thread %u", unsigned(g_windowThread));
    }
    LRESULT answer = 0;
    if (Display::HandleMessage(window, msg, wParam, lParam, answer)) return answer;
    if (msg == WM_KILLFOCUS || (msg == WM_ACTIVATEAPP && wParam == FALSE) || (msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE)) {
        LetMouseGo();
        Features::NotifyFreeCameraFocusLost();
    }
    const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN, up = msg == WM_KEYUP || msg == WM_SYSKEYUP;
    const bool repeat = (static_cast<unsigned>(lParam) & (1u << 30)) != 0;
    // Alt + F4: the game closed at once, its quit question skipped (ROTTRFramework's)
    if (down && wParam == VK_F4 && (((static_cast<unsigned long>(lParam) & (1ul << 29)) != 0) || ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0))) {
        Log::Write("Input: ALT+F4 received; exiting the game immediately (quit confirmation bypassed)");
        TerminateProcess(GetCurrentProcess(), 0);
    }
    if ((down || up) && OwnKey(wParam, up)) return 0;
    if (down && wParam == VK_F8 && !repeat) {
        const bool shiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        if (g_menuOpen && shiftHeld) {
            g_menuPassThrough = !g_menuPassThrough;
        } else {
            g_menuOpen = !g_menuOpen;
            g_menuPassThrough = false;
        }
        ApplyMenuFocusState();
        return 0;
    }
    if ((down || up) && wParam == VK_F8) return 0;
    // a camera of ours has the mouse: no cursor over the game's window
    if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT && g_setCursor && CameraHasMouse() && !Display::Behind()) {
        g_setCursor(nullptr);
        return TRUE;
    }
    if (g_context && OverlayOwnsInput()) {
        {
            std::lock_guard lock(g_imgui);
            ImGui_ImplWin32_WndProcHandler(window, msg, wParam, lParam);
        }
        if (msg == WM_INPUT) return DefWindowProcW(window, msg, wParam, lParam);
        if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
            if (g_arrowCursor) SetCursor(g_arrowCursor);
            return TRUE;
        }
        if (IsInputMessage(msg) || msg == WM_CHAR) return 0;
    }
    // the player's input locked (the free camera, Fly mode): the game gets no keys or mouse by messages either
    if (g_playerInputLocked && (IsInputMessage(msg) || msg == WM_CHAR)) {
        if (msg == WM_INPUT) return DefWindowProcW(window, msg, wParam, lParam);
        return 0;
    }
    Display::BeforeGames(msg);
    const LRESULT games = CallWindowProcW(g_windowProc, window, msg, wParam, lParam);
    Display::AfterGames(msg);
    return games;
}

// The game registers its window's class with its own procedure (0x8378D0): the window is born with ours, which passes on
// to the game's. So whatever else puts a procedure over it later (Direct3D does, in full screen) finds it in its place.
ATOM WINAPI HookRegisterClass(const WNDCLASSW* windowClass) {
    if (!windowClass || windowClass->lpfnWndProc != reinterpret_cast<WNDPROC>(Address::WindowProc)) return g_registerClass(windowClass);
    WNDCLASSW ours = *windowClass;
    ours.lpfnWndProc = &HookWindowProc;
    g_windowOurs = true;
    Log::Write("Overlay: the game registers its window's class: its messages come to LCGoLHook first");
    return g_registerClass(&ours);
}
// The window was already there when LCGoLHook got to run.
void TakeWindow(HWND window) {
    if (g_windowOurs || !window) return;
    const LONG_PTR now = GetWindowLongPtrW(window, GWLP_WNDPROC);
    g_windowProc = reinterpret_cast<WNDPROC>(now);
    SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HookWindowProc));
    g_windowOurs = true;
    Log::Writef("Overlay: the game's window was already there (procedure %08X): its messages come to LCGoLHook first",
                unsigned(static_cast<std::uint32_t>(now)));
}

void UpdatePlayerInputLock() {
    const bool wanted = Features::FreeCamera() || Features::FlyModeEnabled();
    if (wanted && !g_playerInputLocked) {
        g_playerInputLocked = true;
        g_autoLockedPlayerInput = true;
    } else if (!wanted && g_autoLockedPlayerInput) {
        g_playerInputLocked = false;
        g_autoLockedPlayerInput = false;
    }
}

// ---- the picture -----------------------------------------------------------------------------------------------------------
bool StartContext(HWND window) {
    std::lock_guard lock(g_imgui);
    g_window = window;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.MouseDrawCursor = OverlayOwnsInput();
    ImGui::GetStyle().MouseCursorScale = 1.0f;
    if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();
    if (!ImGui_ImplWin32_Init(g_window)) {
        Log::Write("Overlay: Dear ImGui could not start on the game's window");
        return false;
    }
    return true;
}

// (with the lock held, as everything below that touches ImGui)
void StopRenderer() {
    g_menuDrawn = false;
    if (!g_device) return;
    ImGui_ImplDX9_Shutdown();   // (releases everything it made and its reference to the device)
    g_device = nullptr;
}
bool StartRenderer(IDirect3DDevice9* device, const D3DSURFACE_DESC& picture) {
    if (!ImGui_ImplDX9_Init(device)) return false;
    g_device = device;
    D3DDEVICE_CREATION_PARAMETERS made{};
    device->GetCreationParameters(&made);
    RECT client{};
    GetClientRect(g_window, &client);
    Log::Writef("Overlay: ready (Direct3D 9, picture %u x %u format %u, window %ld x %ld, device flags %08lX, thread %lu); F8 opens the menu",
                picture.Width, picture.Height, unsigned(picture.Format), client.right, client.bottom, made.BehaviorFlags, GetCurrentThreadId());
    return true;
}

// The menu's next frame, on the game's main thread.
void BuildMenu() {
    std::lock_guard lock(g_imgui);
    g_menuDrawn = false;
    const UINT width = g_pictureWidth, height = g_pictureHeight;
    if (!g_context || !g_device || !g_menuOpen || !width || !height) return;
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    ApplyMenuFocusState();
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    // (the window's own size can differ from the picture's: the menu is laid out in the picture's)
    RECT client{};
    GetClientRect(g_window, &client);
    if (client.right > 0 && client.bottom > 0 && (client.right != LONG(width) || client.bottom != LONG(height))) {
        POINT mouse{};
        if (OverlayOwnsInput() && GetCursorPos(&mouse) && ScreenToClient(g_window, &mouse))
            io.AddMousePosEvent(float(mouse.x) * width / client.right, float(mouse.y) * height / client.bottom);
        io.DisplaySize = ImVec2(float(width), float(height));
    }
    if (g_menuPassThrough) SetCursor(nullptr);
    ImGui::NewFrame();
    ApplyStyle();
    ApplyUiScale();
    UI::Draw();
    ImGui::Render();
    g_menuDrawn = true;
}

// Something drawn over the picture about to be shown, on the render thread. The game has finished its own drawing: its render
// targets and its whole state are put back afterwards.
template <class Draw>
void OverPicture(IDirect3DDevice9* device, IDirect3DSurface9* picture, Draw draw) {
    // (the viewport and the scissor rectangle follow the render target: the state is kept from before that)
    IDirect3DStateBlock9* state = nullptr;
    const HRESULT kept = device->CreateStateBlock(D3DSBT_ALL, &state);
    static bool s_stateLogged = false;
    if (!s_stateLogged) {
        s_stateLogged = true;
        Log::Writef("Overlay: the game's drawing state %s (%08lX)", SUCCEEDED(kept) ? "is kept around LCGoLHook's" : "could not be kept", kept);
    }
    IDirect3DSurface9* target[4]{};
    IDirect3DSurface9* depth = nullptr;
    for (DWORD i = 0; i < 4; ++i)
        if (FAILED(device->GetRenderTarget(i, &target[i]))) target[i] = nullptr;
    if (FAILED(device->GetDepthStencilSurface(&depth))) depth = nullptr;
    for (DWORD i = 1; i < 4; ++i)
        if (target[i]) device->SetRenderTarget(i, nullptr);
    device->SetRenderTarget(0, picture);
    device->SetDepthStencilSurface(nullptr);
    const bool began = SUCCEEDED(device->BeginScene());
    draw();
    if (began) device->EndScene();
    if (target[0]) device->SetRenderTarget(0, target[0]);
    for (DWORD i = 1; i < 4; ++i)
        if (target[i]) device->SetRenderTarget(i, target[i]);
    device->SetDepthStencilSurface(depth);
    if (state) {
        state->Apply();
        state->Release();
    }
    for (auto* surface : target)
        if (surface) surface->Release();
    if (depth) depth->Release();
}

void BeforePresent(void* context) {
    const std::uintptr_t manager = Mem::At<std::uintptr_t>(Address::kDeviceManager);
    if (!manager || Mem::At<int>(manager + kManagerStatus) != 0) return;
    auto* device = Mem::At<IDirect3DDevice9*>(manager + kManagerDevice);
    auto* swapChain = Mem::At<IDirect3DSwapChain9*>(reinterpret_cast<std::uintptr_t>(context) + kContextSwapChain);
    if (!device || !swapChain) return;
    std::lock_guard lock(g_imgui);
    if (g_device && g_device != device) StopRenderer();   // (a device made again)
    const bool colours = Display::HasColours(manager);
    if (g_device && !g_menuDrawn && !colours && g_pictureWidth) return;
    IDirect3DSurface9* picture = nullptr;
    if (FAILED(swapChain->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &picture)) || !picture) return;
    D3DSURFACE_DESC size{};
    picture->GetDesc(&size);
    if (size.Width != g_pictureWidth || size.Height != g_pictureHeight) {
        g_pictureWidth = size.Width;
        g_pictureHeight = size.Height;
        Log::Writef("Overlay: the game's picture is %u x %u", size.Width, size.Height);
    }
    if (g_context && !g_device && !g_failed && !StartRenderer(device, size)) {
        Log::Write("Overlay: Dear ImGui could not start on the game's device: no menu");
        g_failed = true;
    }
    const bool menu = g_device && g_menuDrawn;
    if (colours || menu)
        OverPicture(device, picture, [&] {
            if (colours) Display::Colours(manager, device, size.Width, size.Height);
            if (menu) ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        });
    picture->Release();
}

int __fastcall HookPresent(void* context, void*, const RECT* source, const RECT* dest, HWND window) {
    BeforePresent(context);
    return g_present(context, source, dest, window);
}

// The device is about to be looked after by the game: lost and to be reset, or made again. Everything of the menu's is let
// go first, and made again with the next picture.
void BeforeDevice(std::uintptr_t manager, bool newOptions) {
    std::lock_guard lock(g_imgui);
    if (!g_device) return;
    if (!newOptions && Mem::At<IDirect3DDevice9*>(manager + kManagerDevice) == g_device && g_device->TestCooperativeLevel() == D3D_OK) return;
    StopRenderer();
    g_pictureWidth = g_pictureHeight = 0;
    Log::Writef("Overlay: the game %s: the menu's own objects let go", newOptions ? "takes new graphics options" : "looks after its lost device");
}
bool __fastcall HookDeviceInit(void* manager, void*, HWND window, void* options) {
    // (as the game's own function begins: the render thread has nothing left to draw)
    if (void* jobs = Mem::At<void*>(reinterpret_cast<std::uintptr_t>(manager) + kManagerJobs)) g_waitForDrawing(jobs);
    BeforeDevice(reinterpret_cast<std::uintptr_t>(manager), true);
    Display::AroundDevice around(reinterpret_cast<std::uintptr_t>(manager));
    return g_deviceInit(manager, window, options);
}
bool __fastcall HookDeviceCheck(void* manager, void*) {
    const auto at = reinterpret_cast<std::uintptr_t>(manager);
    Display::BeforeCheck(at);   // (F7, or the window has another size)
    BeforeDevice(at, false);
    auto* device = Mem::At<IDirect3DDevice9*>(at + kManagerDevice);
    if (device && device->TestCooperativeLevel() == D3D_OK) return g_deviceCheck(manager);
    Display::AroundDevice around(at);
    return g_deviceCheck(manager);
}

// Once a turn of the game's loops, right after the window's messages.
void Pump() {
    const std::uintptr_t manager = Mem::At<std::uintptr_t>(Address::kDeviceManager), renderer = Mem::At<std::uintptr_t>(Address::kRenderer);
    std::uintptr_t context = 0;
    static bool s_tables = false;
    const bool managerOurs = manager && g_managerTable.PutInto(manager);
    const bool contextOurs = renderer && Mem::Read(renderer + kRendererContext, context) && g_contextTable.PutInto(context);
    if (!s_tables && managerOurs && contextOurs) {
        s_tables = true;
        Log::Write("Overlay: the game's device manager and render context answer through LCGoLHook");
    }
    if (manager && !g_context && !g_failed) {
        if (HWND window = Mem::At<HWND>(manager + kManagerWindow)) {
            TakeWindow(window);
            g_context = StartContext(window);
            g_failed = !g_context;
        }
    }
    UpdatePlayerInputLock();
    if (!g_context) return;
    if (CameraHasMouse() && Features::GameWindowInFront()) {
        // the camera reads the mouse's own movement: the cursor stays in the middle of the window, away from its edges
        RECT client{};
        if (GetClientRect(g_window, &client)) {
            POINT middle{client.right / 2, client.bottom / 2};
            if (ClientToScreen(g_window, &middle)) g_setCursorPos(middle.x, middle.y);
        }
        // ... and the game's own waits in the middle of the picture, for when its camera or a menu is back
        Mem::At<float>(Address::kCursorPlace) = Mem::At<float>(Address::kCursorPlace + 4) = 0.5f;
    }
    ChooseFirstRunUiScale(g_pictureWidth, g_pictureHeight);
    BuildMenu();
}
}  // namespace

bool Install() {
    UI::LoadSettings();
    bool ok = g_contextTable.Make(Address::kRenderContextTable, Address::kRenderContextFunctions, "the render context") &&
              g_contextTable.Replace(kContextPresent, Address::Present, reinterpret_cast<void*>(&HookPresent), reinterpret_cast<void**>(&g_present)) &&
              g_managerTable.Make(Address::kDeviceManagerTable, Address::kDeviceManagerFunctions, "the device manager") &&
              g_managerTable.Replace(kManagerInit, Address::DeviceInit, reinterpret_cast<void*>(&HookDeviceInit), reinterpret_cast<void**>(&g_deviceInit)) &&
              g_managerTable.Replace(kManagerCheck, Address::DeviceCheck, reinterpret_cast<void*>(&HookDeviceCheck),
                                     reinterpret_cast<void**>(&g_deviceCheck)) &&
              Engine::Matches(Address::WindowProc) && Engine::Matches(Address::WaitForDrawing);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto hookUser = [&](const char* name, void* detour, void** original) {
        void* target = reinterpret_cast<void*>(GetProcAddress(user32, name));
        return target && MH_CreateHook(target, detour, original) == MH_OK;
    };
    ok = ok && hookUser("RegisterClassW", reinterpret_cast<void*>(&HookRegisterClass), reinterpret_cast<void**>(&g_registerClass)) &&
         hookUser("SetCursorPos", reinterpret_cast<void*>(&HookSetCursorPos), reinterpret_cast<void**>(&g_setCursorPos)) &&
         hookUser("ClipCursor", reinterpret_cast<void*>(&HookClipCursor), reinterpret_cast<void**>(&g_clipCursor)) &&
         hookUser("SetCursor", reinterpret_cast<void*>(&HookSetCursor), reinterpret_cast<void**>(&g_setCursor));
    ok = ok && Engine::AddPumpTick(&Pump);
    if (!Engine::Hook(Address::DrawCursor, reinterpret_cast<void*>(&HookDrawCursor), reinterpret_cast<void**>(&g_drawCursor)))
        Log::Write("Overlay: the game's aiming cross stays in the picture while a camera of LCGoLHook has the mouse");
    Log::Write(ok ? "Overlay: hooks ready (RegisterClassW, SetCursorPos, ClipCursor, SetCursor; the picture and the device by their tables)"
                  : "Overlay: a hook could not be made: no menu, no hotkeys");
    return ok;
}

bool MenuOpen() { return g_menuOpen; }
bool OwnsInput() { return OverlayOwnsInput(); }
bool PlayerInputLocked() { return g_playerInputLocked; }
bool SetFreeCameraEnabled(bool on) {
    if (!Features::SetFreeCamera(on)) return false;
    UpdatePlayerInputLock();
    return true;
}
bool SetFlyModeEnabled(bool on) {
    if (!Features::SetFlyMode(on)) return false;
    UpdatePlayerInputLock();
    return true;
}
const char* RendererName() { return "Direct3D 9"; }
}  // namespace Overlay
