#pragma once
// lcgol.exe's functions, globals and objects as LCGoLHook uses them, and the game's own thread once a frame.
// The game is Tomb Raider Underworld's engine with moved fields; docs\notes.md says how each address was found.
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>

namespace Address {
#define ADDRESS(name, address) constexpr std::uint32_t name = address;
#define HOOKED(name, address) constexpr std::uint32_t name = address;
#include "addresses.inc"
#undef HOOKED
#undef ADDRESS

// ---- globals
constexpr std::uint32_t kDeviceManager = 0xC84554;       // PCDeviceManager*
constexpr std::uint32_t kRenderer = 0xBC0FF4;            // PCRenderDevice*
constexpr std::uint32_t kTracker = 0x10A8DE8;            // the game tracker
constexpr std::uint32_t kStreamUnit = 0x10A8DF0;         // the current stream unit's ID
constexpr std::uint32_t kGameFlags = 0x10A8DF8;          // 0x100000: every player shares one camera
constexpr std::uint32_t kFrameCounter = 0x10A8E0C;
constexpr std::uint32_t kNearPlane = 0xA4E5D8;          // (float) nothing nearer to the camera is shown (the level's, each frame)
constexpr std::uint32_t kPauseFlags = 0x10A8E14;         // 0x10000000 paused, 0x20000000 held without the menu
constexpr std::uint32_t kStreamFlags = 0x10A8E18;        // 0x1000 the world frozen, 0x80000 a level load asked for
constexpr std::uint32_t kGameState = 0x10A8E9C;          // (byte)
constexpr std::uint32_t kGameMode = 0x10A8E9F;           // (byte) 0 playing, 4 no controls, 6 paused, 10
constexpr std::uint32_t kCinematicHandler = 0x10A8EB0;
constexpr std::uint32_t kRawElapsed = 0x10A8EFC;         // the last frame's length, microseconds (at most 1,000,000)
constexpr std::uint32_t kTimeMult = 0x10A8F14;           // ... in 1/30 s, slowed with the world
constexpr std::uint32_t kWorldSlow = 0x10A8F2C;          // (float) ... by this: the cameras are not slowed
constexpr std::uint32_t kSharedCamera = 0x10A90F0;       // CameraManager* with 0x100000
constexpr std::uint32_t kPlayerManager = 0x117F8EC;
constexpr std::uint32_t kObjectTrackers = 0x1004640;     // 0x1F8 of 0x38 bytes
constexpr std::uint32_t kInputSystems = 0xBAF7A8;        // InputSystem* [2]
constexpr std::uint32_t kMouseSensitivity = 0xA33ACC;    // the game's option: a mouse axis is counts * 0.001 * it
constexpr std::uint32_t kDontSleepOnFocusLoss = 0xA335D0;   // the game's own option
constexpr std::uint32_t kCursorPlace = 0xA33AD0;         // (float x, y, 0 to 0.98 of the picture) the game's own cursor
constexpr std::uint32_t kCursorShape = 0xBAF808;         // 1 the aiming cross, 0 the menus' pointer
constexpr std::uint32_t kUiHidden = 0xE8BC50;            // (byte) the UI is not drawn
constexpr std::uint32_t kSelectedCharacters = 0xA4F3F0;  // 4 x {object ID (-1 the level's own), controller}
constexpr std::uint32_t kCharactersBank = 0x10A8D78;     // playercharactersbank's data
constexpr std::uint32_t kGameWindow = 0xB9BA10;          // HWND
constexpr std::uint32_t kWindowed = 0xB9BA04;            // never set by the game: with it its window's frame and place are left alone, and the mouse

// ---- function tables (and how many functions each has)
constexpr std::uint32_t kRenderContextTable = 0x96B368, kDeviceManagerTable = 0x9584DC, kRendererTable = 0x96A284,
                        kInputDeviceTable = 0x9686DC, kCameraManagerTable = 0x96F4E4;
constexpr std::size_t kRenderContextFunctions = 8, kDeviceManagerFunctions = 4, kRendererFunctions = 73, kInputDeviceFunctions = 20,
                      kCameraManagerFunctions = 64;
}  // namespace Address

// Memory read or written where a stale pointer may be met: false instead of a fault.
namespace Mem {
template <class T>
T& At(std::uintptr_t address) {
    return *reinterpret_cast<T*>(address);
}
template <class T>
bool Read(std::uintptr_t address, T& out) {
    __try {
        out = *reinterpret_cast<const T*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T>
bool Write(std::uintptr_t address, const T& value) {
    __try {
        *reinterpret_cast<T*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace Mem

namespace Engine {
// Compares every function of addresses.inc with Steam's exe and hooks the main loop. False: no feature can work.
bool Init();
// The function's first bytes are the ones expected.
bool Matches(std::uint32_t address);
bool Matches(std::initializer_list<std::uint32_t> addresses, std::string& why);   // why: the first that is not
// A MinHook on one of addresses.inc's HOOKED functions, when its bytes match. Enabled by EnableHooks.
bool Hook(std::uint32_t address, void* detour, void** original);
void EnableHooks();

// One of the game's function tables copied, with functions of ours in it. The copy is put into the objects that are to use
// it; the table in the exe stays as it is (the game checks it).
class FunctionTable {
public:
    static constexpr std::size_t kMost = 80;
    // Copies the table of `count` functions; name for the log.
    bool Make(std::uint32_t table, std::size_t count, const char* name);
    // The function at the byte offset, which must be `expected`, replaced; `original` gets it.
    bool Replace(std::size_t offset, std::uint32_t expected, void* detour, void** original);
    bool Ready() const { return ready_; }
    // The object uses the copy from now on, if it has the game's table (or the copy already).
    bool PutInto(std::uintptr_t object) const;

private:
    std::uint32_t table_ = 0;
    std::size_t count_ = 0;
    const char* name_ = "";
    bool ready_ = false;
    std::uint32_t entries_[kMost + 1] = {};   // [0]: what the compiler keeps before a table (its type)
};

// ---- the game's thread
// Once a frame, between two frames (the main loop).
bool AddFrameTick(void (*tick)());
// Once a turn of the main loop or of a loading loop, before the frame ticks.
bool AddPumpTick(void (*tick)());
// Called right before and right after the window's messages are read.
void AroundPump(void (*before)(), void (*after)());
// Asked after they are read: true, they are read once more, before the game goes on.
void PumpAgain(bool (*again)());
std::uint32_t FrameThread();   // the thread that runs the frames (0 before the first)

// ---- the players
std::uintptr_t PlayerManager();
int PlayerCount();
std::uintptr_t PlayerAt(int index);          // the Player object, 0 none
// The first player played on this machine: its object and its instance.
bool LocalPlayer(std::uintptr_t& player, std::uintptr_t& instance);
bool IsPlayerDead(std::uintptr_t player);
std::uintptr_t CameraManagerOf(std::uintptr_t player);

bool Online();                // a game with players on other machines
bool CinematicPlaying();
bool GamePaused();            // the game's own pause (its pause menu, or held without it)
bool WorldFrozen();           // the world's own freeze (F3)
bool Loading();               // a level load asked for or under way
float RealFrameSeconds();     // the last frame's length

// Player object
constexpr std::size_t kPlayerFlags = 0x10;              // 0x10 the developers' fly mode, 0x20 controls off, 0x208 dying or dead
constexpr std::size_t kPlayerView = 0x740;              // its render camera block
constexpr std::size_t kPlayerViewportCamera = 0xE20;    // the viewport's camera manager
constexpr std::size_t kPlayerFlags2 = 0x1B08;           // 0x20000 refuses damage, 0x10000 dead
constexpr std::size_t kPlayerInstance = 0x1E78, kPlayerController = 0x1E7C, kPlayerController2 = 0x1E80;
constexpr std::size_t kPlayerInventory = 0x1E8C, kPlayerCombat = 0x1E90, kPlayerCamera = 0x1E9C, kPlayerPair = 0x1EAC, kPlayerOwnsCamera = 0x1F22;
constexpr std::size_t kPlayerBytes = 0x2010;
// Instance
constexpr std::size_t kInstanceObject = 0x10, kInstanceFlags = 0x14, kInstancePosition = 0x20, kInstanceRotation = 0x30, kInstanceNumber = 0x48,
                      kInstanceData = 0x58, kInstanceScript = 0x5C, kInstanceUnit = 0xD0, kInstanceVelocity = 0x2D0,
                      kInstanceHealth = 0x31C;
constexpr std::uint32_t kInstanceIsPlayer = 0x8, kInstanceRemove = 0x4, kInstanceKeep = 0x100;
// CameraManager
constexpr std::size_t kManagerCurrent = 0x44, kManagerGameCamera = 0x8B0;
}  // namespace Engine
