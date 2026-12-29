#include "features.h"

#include "display.h"
#include "engine.h"
#include "game.h"
#include "input.h"
#include "log.h"
#include "overlay.h"
#include "settings.h"
#include "third_person.h"

#include <intrin.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <utility>

namespace Features {
namespace {
// ---- the game's functions --------------------------------------------------------------------------------------------
using PostMessageFn = std::intptr_t(__cdecl*)(void* instance, int message, std::intptr_t data);
using KillPlayerFn = void(__thiscall*)(void* player, int type);
using SetPlayerModeFn = void(__thiscall*)(void* cameraManager, int mode);
using MoveMatricesFn = void(__cdecl*)(void* instance, const float* delta);
const auto g_postMessage = reinterpret_cast<PostMessageFn>(Address::PostMessage);
const auto g_killPlayer = reinterpret_cast<KillPlayerFn>(Address::KillPlayer);
const auto g_setPlayerMode = reinterpret_cast<SetPlayerModeFn>(Address::CameraSetPlayerMode);
const auto g_moveMatrices = reinterpret_cast<MoveMatricesFn>(Address::MoveMatrices);

using BeforeDamageFn = int(__cdecl*)(void* instance, std::uint8_t* damage);
using RendererFn = int(__thiscall*)(void* renderer);
using DeviceBusyFn = bool(__cdecl*)();
using CameraProcessFn = void(__thiscall*)(void* manager);
using CameraStepFn = void(__cdecl*)(void* player);
using CameraIsFreeFn = bool(__thiscall*)(void* manager);
const auto g_beforeDamage = reinterpret_cast<BeforeDamageFn>(Address::BeforeDamage);
RendererFn g_endScene = nullptr, g_endFrame = nullptr;
DeviceBusyFn g_deviceBusy = nullptr;
CameraProcessFn g_cameraProcess = nullptr;
CameraStepFn g_cameraStep = nullptr;
CameraIsFreeFn g_cameraIsFree = nullptr;
Engine::FunctionTable g_rendererTable, g_cameraTable;

constexpr int kMessageCheatMode = 0xA2;      // data 1 on, 0 off
constexpr int kPlayerModeGameplay = 0xB;
constexpr int kDeathByFall = 8;              // (the type the game gives a lethal fall)
constexpr std::uint32_t kFrozen = 0x1000;    // kStreamFlags: the world stands still
constexpr std::uint32_t kLoadAsked = 0x280000;

// ---- what is asked for -----------------------------------------------------------------------------------------------
std::atomic_bool g_infiniteHealth{false};
std::atomic_bool g_paused{false};
std::atomic_bool g_hudHidden{false};
std::atomic_bool g_noFocusPause{true};
std::atomic_bool g_flyMode{false};
std::atomic_bool g_freeCamera{false};
std::atomic_bool g_killQueued{false};
std::atomic<float> g_freeSpeed{256.0f};
std::atomic<float> g_freeSensitivity{0.0025f};
std::atomic<float> g_freeFov{1.0f};

bool g_healthAvailable = false, g_hudAvailable = false, g_focusAvailable = false, g_flyAvailable = false, g_killAvailable = false,
     g_freeAvailable = false;
std::string g_healthWhy, g_flyWhy, g_killWhy, g_freeWhy;

// ---- F3: the world's own freeze ----------------------------------------------------------------------------------------
bool g_pauseApplied = false;

void TickPause() {
    auto& flags = Mem::At<std::uint32_t>(Address::kStreamFlags);
    const bool wanted = g_paused.load(std::memory_order_acquire);
    if (wanted && (flags & kLoadAsked)) {   // a level or checkpoint loads: the new one must run
        g_paused = false;
        flags &= ~kFrozen;
        g_pauseApplied = false;
        Log::Write("World: the game loads: game pause (F3) off");
        return;
    }
    if (wanted) {
        // (the game's own pause menu takes the flag off: it is put back)
        flags |= kFrozen;
        g_pauseApplied = true;
    } else if (g_pauseApplied) {
        flags &= ~kFrozen;
        g_pauseApplied = false;
    }
}

// ---- F6: the UI -------------------------------------------------------------------------------------------------------
// 0x52D890 draws every screen of the UI (the HUD, the menus), and does nothing while the game's own "UI hidden" byte is set.
// It is always entered from 0x72E5F0, right after the renderer has finished the scene, and the frame's end follows it: the
// byte is set from the one to the other, so the game's own use of it (its menus save and change it) is not disturbed.
constexpr std::uintptr_t kSceneEndedForUi = 0x72E666;
constexpr std::size_t kRendererEndFrame = 0x10, kRendererEndScene = 0x34;
bool g_uiByteHeld = false;
std::uint8_t g_uiByte = 0;

int __fastcall HookEndScene(void* renderer, void*) {
    const bool uiNext = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == kSceneEndedForUi;
    const int result = g_endScene(renderer);
    if (uiNext && !g_uiByteHeld && g_hudHidden.load(std::memory_order_relaxed)) {
        g_uiByte = Mem::At<std::uint8_t>(Address::kUiHidden);
        Mem::At<std::uint8_t>(Address::kUiHidden) = 1;
        g_uiByteHeld = true;
    }
    return result;
}
int __fastcall HookEndFrame(void* renderer, void*) {
    if (g_uiByteHeld) {
        Mem::At<std::uint8_t>(Address::kUiHidden) = g_uiByte;
        g_uiByteHeld = false;
    }
    return g_endFrame(renderer);
}

// ---- Do not pause on focus loss ----------------------------------------------------------------------------------------
// The game's options DontPauseOnFocusLoss and DontSleepOnFocusLoss, only as far as the two places that ask for them: the
// user's own options are neither changed nor saved.
// The game takes its lost device for the sign that it is not in front. In a window or borderless (display.cpp) none is lost: with
// the option off it is told so all the same, but for its window's procedure, which asks only whether there is a picture to draw.
constexpr std::uintptr_t kPauseAsksForDevice = 0x84B93E, kWindowProcFrom = 0x8378D0, kWindowProcTo = 0x837D70;
bool __cdecl HookDeviceBusy() {
    const auto asks = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    if (g_deviceBusy()) return !(asks == kPauseAsksForDevice && g_noFocusPause.load(std::memory_order_relaxed));
    return !(asks >= kWindowProcFrom && asks < kWindowProcTo) && Display::Waits();
}
int g_usersSleep = 0;
bool g_sleepHeld = false;
void BeforePump() {
    const auto manager = Mem::At<std::uintptr_t>(Address::kDeviceManager);
    const int status = manager ? Mem::At<int>(manager + 0x10) : 0;
    // (-3, -4: no device can be made: the game's own message and its options are wanted then)
    if (!g_noFocusPause.load(std::memory_order_relaxed) || status == -3 || status == -4) return;
    g_usersSleep = Mem::At<int>(Address::kDontSleepOnFocusLoss);
    Mem::At<int>(Address::kDontSleepOnFocusLoss) = 1;
    g_sleepHeld = true;
}
void AfterPump() {
    if (!g_sleepHeld) return;
    Mem::At<int>(Address::kDontSleepOnFocusLoss) = g_usersSleep;
    g_sleepHeld = false;
}

// ---- Infinite Health ---------------------------------------------------------------------------------------------------
// A player's health component keeps a function that has the say in every hit (0x5EDEB0): it answers "no damage" while the
// player object's flag 0x20000 is set, as in the developers' fly mode. Ours stands in its place and answers the same.
constexpr std::size_t kHealthNow = 8, kHealthMost = 0xC, kHealthBeforeDamage = 0x18, kDamageAmount = 0x10;
int __cdecl HookBeforeDamage(void* instance, std::uint8_t* damage) {
    if (!g_infiniteHealth.load(std::memory_order_relaxed)) return g_beforeDamage(instance, damage);
    *reinterpret_cast<std::uint32_t*>(damage + kDamageAmount) = 0;
    return 1;
}
void TickHealth() {
    const bool on = g_infiniteHealth.load(std::memory_order_relaxed);
    const int count = Engine::PlayerCount();
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t player = Engine::PlayerAt(i);
        std::uintptr_t instance = 0, health = 0;
        int controller = -1;
        if (!player || !Mem::Read(player + Engine::kPlayerController, controller) || controller < 0 ||   // (one of this machine)
            !Mem::Read(player + Engine::kPlayerInstance, instance) || !instance ||
            !Mem::Read(instance + Engine::kInstanceHealth, health) || !health)
            continue;
        std::uint32_t before = 0;
        if (Mem::Read(health + kHealthBeforeDamage, before) && before == Address::BeforeDamage)
            Mem::Write(health + kHealthBeforeDamage, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&HookBeforeDamage)));
        int current = 0, most = 0;
        if (!on || Engine::IsPlayerDead(player) || !Mem::Read(health + kHealthNow, current) || !Mem::Read(health + kHealthMost, most)) continue;
        if (current > 0 && current < most) Mem::Write(health + kHealthNow, most);
    }
}

// ---- F2: Fly mode --------------------------------------------------------------------------------------------------------
// The developers' own cheat mode (message 0xA2 to the player): no gravity, no collision, no damage, no states. Its own
// movement (0x6955E0: the stick turns her, two actions lift her) gets no input (Input), and between two frames she is moved
// as in ROTTRFramework: W A S D along the camera, flattened to the ground, Q up, Z down, Shift three times as fast.
constexpr float kFlyMoveSpeed = 810.0f * kUnitsPerCentimetre;   // (ROTTRFramework's 810 cm/s)
std::uintptr_t g_flyPlayer = 0;       // the player it is on for
bool g_flyHasTarget = false;
float g_flyTarget[3] = {};

void FlyAxes(float forward[2], float right[2]) {
    ViewCamera camera;
    if (!GetViewCamera(camera)) return;
    float fx = camera.forward[0], fy = camera.forward[1];
    float length = std::sqrt(fx * fx + fy * fy);
    if (length < 0.05f) {   // looking straight down: the picture's up instead
        fx = -camera.down[0];
        fy = -camera.down[1];
        length = std::sqrt(fx * fx + fy * fy);
        if (length < 0.05f) return;
    }
    forward[0] = fx / length;
    forward[1] = fy / length;
    right[0] = forward[1];
    right[1] = -forward[0];
}

void MoveFlying(std::uintptr_t player, std::uintptr_t instance) {
    auto* position = reinterpret_cast<float*>(instance + Engine::kInstancePosition);
    // she is held where the last frame left her; moved by something else (a new origin of the world, a teleport), from there
    const float dx = position[0] - g_flyTarget[0], dy = position[1] - g_flyTarget[1], dz = position[2] - g_flyTarget[2];
    if (!g_flyHasTarget || dx * dx + dy * dy + dz * dz > 600.0f * 600.0f) {
        std::memcpy(g_flyTarget, position, sizeof(g_flyTarget));
        g_flyHasTarget = true;
    }
    const float dt = std::min(Engine::RealFrameSeconds(), 0.05f);
    if (!g_freeCamera.load(std::memory_order_relaxed)) {
        float f = 0.0f, r = 0.0f, u = 0.0f;
        if (KeyHeld('W')) f += 1.0f;
        if (KeyHeld('S')) f -= 1.0f;
        if (KeyHeld('D')) r += 1.0f;
        if (KeyHeld('A')) r -= 1.0f;
        if (KeyHeld('Q')) u += 1.0f;
        if (KeyHeld('Z')) u -= 1.0f;
        if (f != 0.0f || r != 0.0f || u != 0.0f) {
            const float sideways = std::sqrt(f * f + r * r);
            if (sideways > 1.0f) {
                f /= sideways;
                r /= sideways;
            }
            float forward[2]{0.0f, 1.0f}, right[2]{1.0f, 0.0f};
            if (f != 0.0f || r != 0.0f) FlyAxes(forward, right);
            const float step = kFlyMoveSpeed * (KeyHeld(VK_SHIFT) ? 3.0f : 1.0f) * dt;
            g_flyTarget[0] += (forward[0] * f + right[0] * r) * step;
            g_flyTarget[1] += (forward[1] * f + right[1] * r) * step;
            g_flyTarget[2] += u * step;
        }
    }
    alignas(16) const float delta[4]{g_flyTarget[0] - position[0], g_flyTarget[1] - position[1], g_flyTarget[2] - position[2], 0.0f};
    for (int i = 0; i < 3; ++i) position[i] += delta[i];
    g_moveMatrices(reinterpret_cast<void*>(instance), delta);
    auto* velocity = reinterpret_cast<float*>(instance + Engine::kInstanceVelocity);
    velocity[0] = velocity[1] = velocity[2] = 0.0f;
    Mem::At<int>(player + 0x1B0C) = 1;   // (as the developers' movement leaves it)
}

void EndFly(const char* why) {
    g_flyMode = false;
    g_flyPlayer = 0;
    g_flyHasTarget = false;
    if (why) Log::Writef("Player: Fly mode off (%s)", why);
}

void TickFly() {
    const bool on = g_flyMode.load(std::memory_order_acquire);
    if (!on && !g_flyPlayer) return;
    std::uintptr_t player = 0, instance = 0;
    const bool there = Engine::LocalPlayer(player, instance);
    if (g_flyPlayer && (!there || player != g_flyPlayer)) {   // her object is gone (a level load, another character)
        g_flyPlayer = 0;
        g_flyHasTarget = false;
        if (!on) return;
    }
    if (!there) return;
    if (on && !g_flyPlayer) {
        if (Engine::IsPlayerDead(player)) {
            EndFly("she is dying");
            return;
        }
        if (Engine::GamePaused() || Engine::Loading()) return;   // once the game goes on
        g_flyPlayer = player;
        g_flyHasTarget = false;
        g_postMessage(reinterpret_cast<void*>(instance), kMessageCheatMode, 1);
        // (the message also picks the developers' own cheat camera: the game's camera back)
        if (const std::uintptr_t manager = Engine::CameraManagerOf(player)) g_setPlayerMode(reinterpret_cast<void*>(manager), kPlayerModeGameplay);
        const auto* p = reinterpret_cast<const float*>(instance + Engine::kInstancePosition);
        Log::Writef("Player: Fly mode on at (%.0f, %.0f, %.0f), player flags %08X", p[0], p[1], p[2],
                    unsigned(Mem::At<std::uint32_t>(player + Engine::kPlayerFlags)));
    } else if (!on && g_flyPlayer) {
        g_flyPlayer = 0;
        g_flyHasTarget = false;
        g_postMessage(reinterpret_cast<void*>(instance), kMessageCheatMode, 0);
        const auto* p = reinterpret_cast<const float*>(instance + Engine::kInstancePosition);
        Log::Writef("Player: Fly mode off at (%.0f, %.0f, %.0f), player flags %08X", p[0], p[1], p[2],
                    unsigned(Mem::At<std::uint32_t>(player + Engine::kPlayerFlags)));
    }
    if (g_flyPlayer && !g_paused.load(std::memory_order_relaxed) && !Engine::GamePaused()) MoveFlying(player, instance);
}

// ---- F11 ---------------------------------------------------------------------------------------------------------------
void TickKill() {
    if (!g_killQueued.exchange(false, std::memory_order_acq_rel)) return;
    std::uintptr_t player = 0, instance = 0;
    if (!Engine::LocalPlayer(player, instance)) {
        Log::Write("Player: F11 kill: no player of this machine in the game now");
        return;
    }
    if (Engine::IsPlayerDead(player)) {
        Log::Write("Player: F11 kill: she is already dying");
        return;
    }
    if (g_paused || Engine::GamePaused() || Engine::Loading() || Engine::CinematicPlaying()) {
        Log::Write("Player: F11 kill: not while the game is paused, loads or plays a cutscene");
        return;
    }
    if (g_flyPlayer) {
        g_flyMode = false;
        TickFly();
    }
    g_killPlayer(reinterpret_cast<void*>(player), kDeathByFall);
    Log::Writef("Player: F11 kill: the game's own death (type %d); player flags %08X", kDeathByFall,
                unsigned(Mem::At<std::uint32_t>(player + Engine::kPlayerFlags)));
}

// ---- F4: the free camera --------------------------------------------------------------------------------------------------
// The engine draws, culls and lights with a camera that can be put in its place: 0x158 bytes into a player's view block
// (player + 0x740, or 0x10A9D10 when the players share one) a byte says so, and before it lie the replacement's matrix
// (+0xC0), its inverse (+0x100), its rotation (+0x140) and its field of view (+0x150): every reader in the exe asks for it
// (0x6FE4C0, 0x811F70, 0x519CC0, 0x5D5A10, 0x68B030, 0x48A8E0, 0x6D4510), nothing in the released game sets it. The game's
// own camera goes on meanwhile.
constexpr std::size_t kViewMatrix = 0xC0, kViewInverse = 0x100, kViewRotation = 0x140, kViewFov = 0x150, kViewReplaced = 0x158;
constexpr std::size_t kManagerProcess = 0x28;   // (in its function table)
constexpr std::size_t kCameraTransform = 0x10, kCameraInverse = 0x50, kCameraRotation = 0x120, kCameraFov = 0x130;
constexpr float kPi = 3.14159265358979f;

struct FreePose {
    float position[3];
    float yaw, pitch, roll;      // yaw 0 looks along +Y, more turns to the right (+X)
};
FreePose g_pose{};
bool g_poseValid = false;        // the free camera has its place
std::uintptr_t g_poseManager = 0;
std::uintptr_t g_overlaid = 0;   // this camera's own fields hold another view, for the rest of the camera step
float g_overlaidPosition[4] = {};
float* g_overlaidPositionAt = nullptr;
std::uint8_t g_overlaidFields[0x80 + 0x10 + 4] = {};
alignas(16) float g_freeMatrix[16] = {}, g_freeInverse[16] = {}, g_freeRotation[4] = {};
float g_freeFovNow = 0.8f;
struct View {
    alignas(16) float matrix[16], inverse[16], rotation[4];
    float fov;
    bool on;
} g_raised{};                    // F5's view while she aims, when this step shows it
int g_cameraSteps = 0;           // the game's own camera steps since the last frame's end
struct {
    bool on = false;             // the camera step is ours: the world stands still
    bool camerasGoOn = false;    // the game's cameras are worked out in it all the same
    float time = 0.0f;           // the frame's time, which the views' shakes do not get
} g_standing;

std::uintptr_t ViewBlock(std::uintptr_t player) {
    if (Mem::At<std::uint32_t>(Address::kGameFlags) & 0x100000) return 0x10A9D10;
    if (!player || Mem::At<std::uint8_t>(0xA4F3ED)) player = Engine::PlayerAt(0);
    return player ? player + Engine::kPlayerView : 0;
}

void MatrixOf(const FreePose& pose, float m[16]) {
    const float cy = std::cos(pose.yaw), sy = std::sin(pose.yaw), cp = std::cos(pose.pitch), sp = std::sin(pose.pitch),
                cr = std::cos(pose.roll), sr = std::sin(pose.roll);
    const float forward[3]{sy * cp, cy * cp, sp};
    const float right0[3]{cy, -sy, 0.0f};
    const float up0[3]{-sy * sp, -cy * sp, cp};
    for (int i = 0; i < 3; ++i) {
        const float right = right0[i] * cr + up0[i] * sr, up = up0[i] * cr - right0[i] * sr;
        m[i] = right;
        m[4 + i] = -up;
        m[8 + i] = forward[i];
        m[12 + i] = pose.position[i];
    }
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}
void InverseOf(const float m[16], float out[16]) {
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) out[i * 4 + j] = m[j * 4 + i];
    for (int j = 0; j < 3; ++j) out[12 + j] = -(m[12] * m[j * 4] + m[13] * m[j * 4 + 1] + m[14] * m[j * 4 + 2]);
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}
// The rotation the engine keeps beside a camera's matrix (0x630690 makes it from the matrix).
using RotationOfFn = void*(__stdcall*)(float* out, const float* matrix);
const auto g_rotationOf = reinterpret_cast<RotationOfFn>(Address::CameraRotation);

void TakePoseFrom(const float m[16]) {
    std::memcpy(g_pose.position, m + 12, sizeof(g_pose.position));
    const float* down = m + 4;
    const float* forward = m + 8;
    const float flat = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1]);
    g_pose.pitch = std::atan2(forward[2], flat);
    g_pose.yaw = flat > 1.0e-4f ? std::atan2(forward[0], forward[1]) : std::atan2(-down[0] * (forward[2] < 0 ? 1.0f : -1.0f),
                                                                                  -down[1] * (forward[2] < 0 ? 1.0f : -1.0f));
    // the roll left over: the matrix's up seen in the level camera's right and up
    const float cy = std::cos(g_pose.yaw), sy = std::sin(g_pose.yaw), cp = std::cos(g_pose.pitch), sp = std::sin(g_pose.pitch);
    const float up[3]{-down[0], -down[1], -down[2]};
    const float alongRight = up[0] * cy - up[1] * sy, alongUp = up[0] * -sy * sp + up[1] * -cy * sp + up[2] * cp;
    g_pose.roll = std::atan2(-alongRight, alongUp);
}

void MoveFreeCamera() {
    const float dt = std::min(Engine::RealFrameSeconds(), 0.05f);
    float mouse[2]{};
    Input::TakeMouse(mouse[0], mouse[1]);
    if (Overlay::OwnsInput() || !GameWindowInFront()) return;
    const float sensitivity = g_freeSensitivity.load(std::memory_order_relaxed);
    g_pose.yaw += mouse[0] * sensitivity;
    g_pose.pitch = std::clamp(g_pose.pitch - mouse[1] * sensitivity, -0.495f * kPi, 0.495f * kPi);
    if (g_pose.yaw > kPi) g_pose.yaw -= 2.0f * kPi;
    if (g_pose.yaw < -kPi) g_pose.yaw += 2.0f * kPi;
    if (KeyHeld('Z')) g_pose.roll -= 0.5f * kPi * dt;
    if (KeyHeld('X')) g_pose.roll += 0.5f * kPi * dt;
    float f = 0.0f, r = 0.0f, u = 0.0f;
    if (KeyHeld('W')) f += 1.0f;
    if (KeyHeld('S')) f -= 1.0f;
    if (KeyHeld('D')) r += 1.0f;
    if (KeyHeld('A')) r -= 1.0f;
    if (KeyHeld('E')) u += 1.0f;
    if (KeyHeld('Q')) u -= 1.0f;
    float speed = g_freeSpeed.load(std::memory_order_relaxed) * kUnitsPerCentimetre;
    if (KeyHeld(VK_SHIFT)) speed *= 4.0f;
    if (KeyHeld(VK_CONTROL)) speed *= 0.25f;
    const float length = std::sqrt(f * f + r * r + u * u);
    if (length > 0.0f) {
        float m[16];
        MatrixOf(g_pose, m);
        const float step = speed * dt / std::max(1.0f, length);
        for (int i = 0; i < 3; ++i) g_pose.position[i] += (m[8 + i] * f + m[i] * r - m[4 + i] * u) * step;
    }
    // the picture's angle: numpad + and -
    static bool s_plus = false, s_minus = false;
    const bool plus = KeyHeld(VK_ADD), minus = KeyHeld(VK_SUBTRACT);
    float fov = g_freeFov.load(std::memory_order_relaxed);
    if (plus && !s_plus) fov += 0.05f;
    else if (plus) fov += 0.75f * dt;
    if (minus && !s_minus) fov -= 0.05f;
    else if (minus) fov -= 0.75f * dt;
    s_plus = plus;
    s_minus = minus;
    g_freeFov = std::clamp(fov, 0.25f, 4.0f);
}

// A camera's fields kept for the end of the step, another view's in their place: the step makes the player's view block of them.
// And after the step the view block says that the view is replaced, by this one: who reads the block without looking at that
// finds the same view.
void ShowInstead(std::uintptr_t camera, const float matrix[16], const float inverse[16], const float rotation[4], float fov) {
    using PositionOfFn = float*(__thiscall*)(void*);
    float* position = Mem::At<PositionOfFn>(Mem::At<std::uintptr_t>(camera) + 0x34)(reinterpret_cast<void*>(camera));
    std::memcpy(g_overlaidFields, reinterpret_cast<const void*>(camera + kCameraTransform), 0x80);
    std::memcpy(g_overlaidFields + 0x80, reinterpret_cast<const void*>(camera + kCameraRotation), 0x14);
    std::memcpy(g_overlaidPosition, position, sizeof(g_overlaidPosition));
    g_overlaidPositionAt = position;
    g_overlaid = camera;
    std::memcpy(reinterpret_cast<void*>(camera + kCameraTransform), matrix, 0x40);
    std::memcpy(reinterpret_cast<void*>(camera + kCameraInverse), inverse, 0x40);
    std::memcpy(reinterpret_cast<void*>(camera + kCameraRotation), rotation, 0x10);
    Mem::At<float>(camera + kCameraFov) = fov;
    std::memcpy(position, matrix + 12, 0x10);
}

// CameraManager::Process, in the camera step: the game's camera has just been worked out. With the free camera on, the
// current camera's fields hold the free camera's while the step makes the player's view block from them; with F5 and while she
// aims, the raised view.
void __fastcall HookCameraProcess(void* managerObject, void*) {
    if (g_standing.on) Mem::At<float>(Address::kTimeMult) = g_standing.time;
    if (!g_standing.on || g_standing.camerasGoOn) {
        ThirdPerson::BeforeProcess(reinterpret_cast<std::uintptr_t>(managerObject));
        g_cameraProcess(managerObject);
        ThirdPerson::AfterProcess(reinterpret_cast<std::uintptr_t>(managerObject));
    }
    const auto manager = reinterpret_cast<std::uintptr_t>(managerObject);
    const std::uintptr_t camera = Mem::At<std::uintptr_t>(manager + Engine::kManagerCurrent);
    g_raised.on = camera && ThirdPerson::RaisedView(camera, g_raised.matrix);
    if (!g_freeCamera.load(std::memory_order_acquire)) {
        g_poseValid = false;
        if (g_raised.on) {
            InverseOf(g_raised.matrix, g_raised.inverse);
            g_rotationOf(g_raised.rotation, g_raised.matrix);
            g_raised.fov = Mem::At<float>(camera + kCameraFov);
            ShowInstead(camera, g_raised.matrix, g_raised.inverse, g_raised.rotation, g_raised.fov);
        }
        return;
    }
    if (!camera) return;
    if (!g_poseValid || g_poseManager != manager) {
        TakePoseFrom(g_raised.on ? g_raised.matrix : reinterpret_cast<const float*>(camera + kCameraTransform));
        g_poseValid = true;
        g_poseManager = manager;
        float drop[2];
        Input::TakeMouse(drop[0], drop[1]);
        Log::Writef("Camera: the free camera begins at (%.0f, %.0f, %.0f), yaw %.1f, pitch %.1f, roll %.1f, field of view %.1f",
                    g_pose.position[0], g_pose.position[1], g_pose.position[2], g_pose.yaw * 180.0f / kPi, g_pose.pitch * 180.0f / kPi,
                    g_pose.roll * 180.0f / kPi, Mem::At<float>(camera + kCameraFov) * 180.0f / kPi);
    } else {
        MoveFreeCamera();
    }
    MatrixOf(g_pose, g_freeMatrix);
    InverseOf(g_freeMatrix, g_freeInverse);
    g_rotationOf(g_freeRotation, g_freeMatrix);
    g_freeFovNow = std::clamp(Mem::At<float>(camera + kCameraFov) * g_freeFov.load(std::memory_order_relaxed), 0.02f, 3.0f);
    ShowInstead(camera, g_freeMatrix, g_freeInverse, g_freeRotation, g_freeFovNow);
}

// The player's camera step (0x584AC0): the manager's cameras processed, the view block made. It does nothing for a
// replaced camera, so the replacement is off while it runs and on again after it.
void __cdecl HookCameraStep(void* playerObject) {
    if (!g_standing.on) ++g_cameraSteps;
    g_cameraTable.PutInto(Engine::CameraManagerOf(reinterpret_cast<std::uintptr_t>(playerObject)));
    const std::uintptr_t block = ViewBlock(reinterpret_cast<std::uintptr_t>(playerObject));
    if (block) Mem::At<std::uint8_t>(block + kViewReplaced) = 0;
    g_raised.on = false;
    g_cameraStep(playerObject);
    if (g_overlaid) {   // the game's camera given its own fields back
        std::memcpy(reinterpret_cast<void*>(g_overlaid + kCameraTransform), g_overlaidFields, 0x80);
        std::memcpy(reinterpret_cast<void*>(g_overlaid + kCameraRotation), g_overlaidFields + 0x80, 0x14);
        std::memcpy(g_overlaidPositionAt, g_overlaidPosition, sizeof(g_overlaidPosition));
        g_overlaid = 0;
    }
    if (!block) return;
    const auto replace = [&](const float matrix[16], const float inverse[16], const float rotation[4], float fov) {
        std::memcpy(reinterpret_cast<void*>(block + kViewMatrix), matrix, 0x40);
        std::memcpy(reinterpret_cast<void*>(block + kViewInverse), inverse, 0x40);
        std::memcpy(reinterpret_cast<void*>(block + kViewRotation), rotation, 0x10);
        Mem::At<float>(block + kViewFov) = fov;
        Mem::At<std::uint8_t>(block + kViewReplaced) = 1;
    };
    if (g_freeCamera.load(std::memory_order_acquire)) {
        if (g_poseValid) replace(g_freeMatrix, g_freeInverse, g_freeRotation, g_freeFovNow);
    } else if (g_raised.on) {
        replace(g_raised.matrix, g_raised.inverse, g_raised.rotation, g_raised.fov);
    }
}

// In a world that stands still. The camera step comes from the player's own processing (0x5B1490), and with F3's freeze, or
// in the game's own pause, no player is processed: up to 0.1.3 the free camera could not begin, move or end there, and only
// took the keys away. The step is called from here then, between two frames: what the frame draws is made from the view
// block, standing world or not. The shakes of a view, which the step does first, get no time. The game's cameras stay as they
// are, but for the one behind her (F5) with F3: the time goes on with that, and she can be looked at from all sides.
void StepInStandingWorld(bool camerasGoOn) {
    std::uintptr_t player = 0, instance = 0;
    if (!Engine::LocalPlayer(player, instance)) return;
    const std::uintptr_t manager = Engine::CameraManagerOf(player);
    if (!manager || !Mem::At<std::uintptr_t>(manager + Engine::kManagerCurrent) || !g_cameraTable.PutInto(manager)) return;
    float& time = Mem::At<float>(Address::kTimeMult);
    g_standing.on = true;
    g_standing.camerasGoOn = camerasGoOn;
    g_standing.time = time;
    time = 0.0f;
    HookCameraStep(reinterpret_cast<void*>(player));
    time = g_standing.time;
    g_standing.on = false;
}

// ---- the picture's edges ---------------------------------------------------------------------------------------------------
// After a player's physics 0x4C77D0 (ProcessCollisionWithCameraEdges, as the exe calls it) keeps them inside the picture, a
// little in from each edge: one who is past that, and nearer to the edge than a frame ago, is moved back over the ground,
// along the view. Made for a camera high above, where that is a step of centimetres. Behind her the view is so flat that it
// is up to half a metre a frame, and as the camera follows her, she is past the edge again in the next: she slid on and on by
// herself (0.1.0, 0.1.1). The game holds nobody while its own free camera is in use, and asks the manager for that first: the
// answer is the same for F5, F4 and Fly mode.
constexpr std::size_t kManagerIsFree = 0xC4;     // (in the manager's function table)
constexpr std::uintptr_t kEdgesAsk = 0x4C7850;
bool __fastcall HookCameraIsFree(void* manager, void*) {
    const bool forTheEdges = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == kEdgesAsk;
    if (forTheEdges && (ThirdPerson::Active() || g_freeCamera.load(std::memory_order_relaxed) ||
                        (g_flyPlayer && Engine::CameraManagerOf(g_flyPlayer) == reinterpret_cast<std::uintptr_t>(manager))))
        return true;
    return g_cameraIsFree(manager);
}

// ---- how near the picture begins -------------------------------------------------------------------------------------------
// A view shows nothing nearer to the camera than the level's settings say, and all levels but one say 500 units, 1.58 m. From
// high above that is never seen; with F4 and F5 Lara was cut open long before the camera reached her (0.1.0 to 0.1.2). In
// Underworld it is 16 units, 5 cm, everywhere, and so is this exe's own number before a level sets its. A frame's drawing puts
// the level's number there at its end (0x6C0F80), and the next one's view is made from it (0x7049C0): right before that it is
// made Underworld's, for the frames of our cameras only.
constexpr float kNearPlane = 16.0f;
using SetViewFn = void(__cdecl*)(void* view, int first, int clear);
SetViewFn g_setView = nullptr;
void __cdecl HookSetView(void* view, int first, int clear) {
    if (view && ((g_poseValid && g_freeCamera.load(std::memory_order_relaxed)) || ThirdPerson::Shows()))
        if (float& level = Mem::At<float>(Address::kNearPlane); level > kNearPlane) level = kNearPlane;
    g_setView(view, first, clear);
}

void TickCameras() {
    const int steps = std::exchange(g_cameraSteps, 0);
    const bool free = g_freeCamera.load(std::memory_order_acquire);
    if (Engine::Loading()) {
        if (!free) return;
        g_freeCamera = false;
        g_poseValid = false;
        Log::Write("Camera: the game loads: the free camera off");
        return;
    }
    const bool paused = Engine::GamePaused();
    if (steps || (!paused && !Engine::WorldFrozen())) return;   // (the game sees to it itself)
    const bool behindHer = g_pauseApplied && !paused && !Engine::CinematicPlaying() && (ThirdPerson::Enabled() || ThirdPerson::Active());
    // (g_poseValid without F4: it was just turned off, and the game's picture is still to be put back)
    if (free || g_poseValid || behindHer) StepInStandingWorld(behindHer);
}

// ---- the game's thread, before each frame -----------------------------------------------------------------------------------
void Tick() {
    if (g_hudAvailable) g_rendererTable.PutInto(Mem::At<std::uintptr_t>(Address::kRenderer));
    TickPause();
    if (g_killAvailable) TickKill();
    if (g_flyAvailable) TickFly();
    if (g_healthAvailable) TickHealth();
    if (g_freeAvailable) TickCameras();
}
}  // namespace

void Init() {
    g_infiniteHealth = Settings::GetBool(L"Player", L"InfiniteHealth", false);
    g_noFocusPause = Settings::GetBool(L"General", L"DoNotPauseOnFocusLoss", true);
    g_freeSpeed = std::clamp(Settings::GetFloat(L"Camera", L"FreeCameraSpeed", 256.0f), 0.1f, 4096.0f);
    g_freeSensitivity = std::clamp(Settings::GetFloat(L"Camera", L"MouseSensitivity", 0.0025f), 0.0001f, 0.02f);

    g_healthAvailable = Engine::Matches({Address::BeforeDamage}, g_healthWhy);
    g_hudAvailable = g_rendererTable.Make(Address::kRendererTable, Address::kRendererFunctions, "the renderer") &&
                     g_rendererTable.Replace(kRendererEndScene, Address::RendererEndScene, reinterpret_cast<void*>(&HookEndScene),
                                             reinterpret_cast<void**>(&g_endScene)) &&
                     g_rendererTable.Replace(kRendererEndFrame, Address::RendererEndFrame, reinterpret_cast<void*>(&HookEndFrame),
                                             reinterpret_cast<void**>(&g_endFrame));
    g_focusAvailable = Engine::Hook(Address::DeviceBusy, reinterpret_cast<void*>(&HookDeviceBusy), reinterpret_cast<void**>(&g_deviceBusy));
    if (g_focusAvailable) Engine::AroundPump(&BeforePump, &AfterPump);
    g_killAvailable = Engine::Matches({Address::KillPlayer, Address::PostMessage}, g_killWhy);
    g_flyAvailable = Engine::Matches({Address::PostMessage, Address::CameraSetPlayerMode, Address::MoveMatrices}, g_flyWhy);
    g_freeAvailable = Engine::Matches({Address::CameraProcess, Address::CameraStep, Address::CameraRotation, Address::CameraIsFree}, g_freeWhy) &&
                      g_cameraTable.Make(Address::kCameraManagerTable, Address::kCameraManagerFunctions, "the camera manager") &&
                      g_cameraTable.Replace(kManagerProcess, Address::CameraProcess, reinterpret_cast<void*>(&HookCameraProcess),
                                            reinterpret_cast<void**>(&g_cameraProcess)) &&
                      g_cameraTable.Replace(kManagerIsFree, Address::CameraIsFree, reinterpret_cast<void*>(&HookCameraIsFree),
                                            reinterpret_cast<void**>(&g_cameraIsFree)) &&
                      Engine::Hook(Address::CameraStep, reinterpret_cast<void*>(&HookCameraStep), reinterpret_cast<void**>(&g_cameraStep));
    if (!g_freeAvailable && g_freeWhy.empty()) g_freeWhy = "the game's cameras are not as in Steam's lcgol.exe";
    if (!Engine::Hook(Address::SetView, reinterpret_cast<void*>(&HookSetView), reinterpret_cast<void**>(&g_setView)))
        Log::Write("Camera: what is nearer than the level's 1.6 m stays cut off with F4 and F5: the view's function is not as in Steam's lcgol.exe");
    Engine::AddFrameTick(&Tick);
    Log::Writef("Features: Infinite Health %s, UI %s, focus %s, F2 %s, F11 %s, F4 %s", g_healthAvailable ? "ready" : "off",
                g_hudAvailable ? "ready" : "off", g_focusAvailable ? "ready" : "off", g_flyAvailable ? "ready" : "off",
                g_killAvailable ? "ready" : "off", g_freeAvailable ? "ready" : "off");
}

bool InfiniteHealthAvailable() { return g_healthAvailable; }
std::string InfiniteHealthStatus() { return g_healthAvailable ? "" : g_healthWhy; }
bool InfiniteHealth() { return g_infiniteHealth; }
void SetInfiniteHealth(bool on) {
    g_infiniteHealth = on;
    Settings::SetBool(L"Player", L"InfiniteHealth", on);
    Log::Writef("Player: Infinite Health %s", on ? "on" : "off");
}

std::vector<PlayerInfo> Players() {
    std::vector<PlayerInfo> out;
    const int count = Engine::PlayerCount();
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t player = Engine::PlayerAt(i);
        std::uintptr_t instance = 0, health = 0, object = 0, name = 0;
        int controller = -1, current = 0, most = 0;
        if (!player || !Mem::Read(player + Engine::kPlayerInstance, instance) || !instance) continue;
        Mem::Read(player + Engine::kPlayerController, controller);
        if (Mem::Read(instance + Engine::kInstanceHealth, health) && health) {
            Mem::Read(health + 8, current);
            Mem::Read(health + 0xC, most);
        }
        PlayerInfo info{i, current, most, controller >= 0, "?"};
        if (Mem::Read(instance + Engine::kInstanceObject, object) && object && Mem::Read(object + 0x60, name) && name &&
            Game::Readable(reinterpret_cast<const void*>(name), 32))
            info.character = std::string(reinterpret_cast<const char*>(name), strnlen(reinterpret_cast<const char*>(name), 31));
        out.push_back(info);
    }
    return out;
}

bool PauseAvailable() { return Engine::FrameThread() != 0; }
std::string PauseStatus() { return PauseAvailable() ? "" : "the game has not drawn a frame yet"; }
bool GamePaused() { return g_paused; }
bool SetGamePaused(bool on) {
    if (!PauseAvailable()) return false;
    g_paused = on;
    return true;
}

Engine::FunctionTable& RendererFunctions() { return g_rendererTable; }
bool HudAvailable() { return g_hudAvailable; }
bool HudHidden() { return g_hudHidden; }
void SetHudHidden(bool hidden) { g_hudHidden = hidden; }

bool DoNotPauseOnFocusLoss() { return g_noFocusPause; }
void SetDoNotPauseOnFocusLoss(bool on) {
    g_noFocusPause = on;
    Settings::SetBool(L"General", L"DoNotPauseOnFocusLoss", on);
    Log::Writef("General: do not pause on focus loss %s", on ? "on" : "off");
}

bool FlyModeAvailable() { return g_flyAvailable; }
std::string FlyModeStatus() {
    if (!g_flyAvailable) return g_flyWhy;
    std::uintptr_t player = 0, instance = 0;
    return Engine::LocalPlayer(player, instance) ? "" : "no player of this machine in the game now";
}
bool FlyModeEnabled() { return g_flyMode; }
bool SetFlyMode(bool on) {
    if (on) {
        std::uintptr_t player = 0, instance = 0;
        if (!g_flyAvailable || !Engine::LocalPlayer(player, instance)) return false;
    }
    g_flyMode = on;
    return true;
}

bool PlayerKillAvailable() { return g_killAvailable; }
std::string PlayerKillStatus() { return g_killAvailable ? "" : g_killWhy; }
bool RequestKillPlayer() {
    if (!g_killAvailable) return false;
    g_killQueued = true;
    return true;
}

bool FreeCameraAvailable() { return g_freeAvailable; }
std::string FreeCameraStatus() { return g_freeAvailable ? "" : g_freeWhy; }
bool FreeCamera() { return g_freeCamera; }
bool SetFreeCamera(bool on) {
    if (on && !g_freeAvailable) return false;
    g_freeCamera = on;
    return true;
}
float FreeCameraMoveSpeed() { return g_freeSpeed; }
void SetFreeCameraMoveSpeed(float speed) {
    g_freeSpeed = std::clamp(speed, 0.1f, 4096.0f);
    Settings::SetFloat(L"Camera", L"FreeCameraSpeed", g_freeSpeed);
}
float FreeCameraMouseSensitivity() { return g_freeSensitivity; }
void SetFreeCameraMouseSensitivity(float value) {
    g_freeSensitivity = std::clamp(value, 0.0001f, 0.02f);
    Settings::SetFloat(L"Camera", L"MouseSensitivity", g_freeSensitivity);
}
float FreeCameraFovMultiplier() { return g_freeFov; }
void NotifyFreeCameraFocusLost() {
    float drop[2];
    Input::TakeMouse(drop[0], drop[1]);
}

bool GetViewCamera(ViewCamera& out) {
    std::uintptr_t player = 0, instance = 0;
    if (!Engine::LocalPlayer(player, instance)) return false;
    const std::uintptr_t manager = Engine::CameraManagerOf(player), block = ViewBlock(player);
    std::uintptr_t camera = 0;
    float m[16];
    std::uint8_t replaced = 0;
    if (block && Mem::Read(block + kViewReplaced, replaced) && replaced) {
        std::memcpy(m, reinterpret_cast<const void*>(block + kViewMatrix), sizeof(m));
        out.fov = Mem::At<float>(block + kViewFov);
    } else {
        if (!manager || !Mem::Read(manager + Engine::kManagerCurrent, camera) || !camera) return false;
        std::memcpy(m, reinterpret_cast<const void*>(camera + kCameraTransform), sizeof(m));
        out.fov = Mem::At<float>(camera + kCameraFov);
    }
    std::memcpy(out.right, m, 12);
    std::memcpy(out.down, m + 4, 12);
    std::memcpy(out.forward, m + 8, 12);
    std::memcpy(out.position, m + 12, 12);
    return std::isfinite(m[0]) && std::isfinite(m[12]);
}

bool GameWindowInFront() {
    HWND front = GetForegroundWindow();
    DWORD process = 0;
    if (front) GetWindowThreadProcessId(front, &process);
    return process == GetCurrentProcessId();
}
bool KeyHeld(int key) { return !Overlay::OwnsInput() && (GetAsyncKeyState(key) & 0x8000) != 0 && GameWindowInFront(); }
}  // namespace Features
