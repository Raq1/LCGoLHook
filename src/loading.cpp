#include "loading.h"

#include <MinHook.h>
#include <intrin.h>
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <utility>

#include "engine.h"
#include "features.h"
#include "log.h"
#include "settings.h"

// How the game loads by itself. The loops that wait for a load go round once a picture: they sleep 5 ms (up to 15, as fine as
// the system's timer is), draw the loading picture, which waits for the screen, and let the file system make one step. A step
// reads at most 512 KB and has at most 1 MB unpacked by the game's worker threads, and a small file takes a step of its own; so
// a level of some hundred steps takes as many pictures, however fast the disk is. The game itself makes such steps one right
// after the other where it draws no picture (0x4F8500, 0x4F82F0); that is what happens here in the place of the sleep.
// The last loop of a level's load also waits for the level's shaders: the drawing thread takes one from their list a picture and
// draws a tiny triangle with each of its variants. Here it takes as many as fit into a picture's time.
// And two loops wait on when everything is there: the first level after the program's start until 15 s have passed, a level
// started again at a checkpoint until 3 s have. They ask the game's clock, which is put forward by that time then.
namespace {
using Ptr = std::uintptr_t;
using Mem::At;

constexpr Ptr kFiles = 0xB7AC88, kFilesTable = 0x96BA8C;        // the file system: ResolveDecompressor, over the archives
constexpr std::size_t kFilesBusy = 0x18, kFilesUpdate = 0x1C;   // ... of its functions
constexpr Ptr kLevelName = 0x100C160;                           // the level asked for last
constexpr Ptr kClock = 0xE8A788, kFrameClock = 0x10A8D48;       // (64 bits, microseconds) the game's clock, and what it was at the last picture
constexpr std::size_t kRendererTarget = 0xFC;                   // of the renderer's functions
constexpr std::size_t kShadersLeft = 0x92CC4, kShaderList = 0x92CCC, kWarmUpOn = 0x92CD0;   // PCRenderDevice: the shaders still to be warmed up
constexpr std::size_t kWarmUpFirst = 0x902A0, kWarmUpSecond = 0x902AC;   // ... and what they are drawn with
constexpr Ptr kWarmedUp = Address::WarmUpDone + 0xC;            // where the drawing thread is right after one of them
constexpr double kFilesTime = 0.015, kShadersTime = 0.010;      // seconds a picture
constexpr double kStepsApart = 0.00002;

// The loops, by where they come back to from their sleep
enum Loop { kNone, kWaitFiles, kWaitUnit, kWaitPart, kWaitAll, kWaitCheckpoint };
constexpr struct {
    Ptr back;
    Loop loop;
} kLoops[] = {{Address::WaitFilesSleep + 4, kWaitFiles},
              {Address::WaitUnitSleep + 4, kWaitUnit},
              {Address::WaitPartSleep + 4, kWaitPart},
              {Address::WaitAllSleep + 4, kWaitAll},
              {Address::WaitCheckpointSleep + 8, kWaitCheckpoint}};

std::atomic_bool g_faster{true};
bool g_available = false, g_shaders = false;
std::string g_why;
std::mutex g_lastLock;
std::string g_last;   // the last load, for the menu
LONGLONG g_frequency = 1;

LONGLONG Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
LONGLONG Ticks(double seconds) { return LONGLONG(seconds * double(g_frequency)); }
double Seconds(LONGLONG ticks) { return double(ticks) / double(g_frequency); }

// ---- the load under way (the game's thread)
struct Load {
    int turns = 0;            // of the waiting loops: as many pictures
    unsigned loops = 0;       // which of them (bits)
    int steps = 0;            // of the file system, done here
    LONGLONG inSteps = 0;     // ... how long they took
    LONGLONG began = 0, filesUntil = 0;
    bool faster = false;
    bool ready = false;       // everything was there at the turn before
    int leftOut = 0;          // s: the game's least time
};
Load g_load;
LONGLONG g_lastFrame = 0, g_turnEnded = 0;
// ... for the drawing thread
std::atomic_llong g_lastTurn{0};
std::atomic_bool g_fasterNow{false};
std::atomic_int g_warmedUp{0};

bool Busy(Ptr files) {
    return reinterpret_cast<int(__thiscall*)(Ptr)>(At<Ptr>(At<Ptr>(files) + kFilesBusy))(files) == 1;
}
void Update(Ptr files) { reinterpret_cast<void(__thiscall*)(Ptr)>(At<Ptr>(At<Ptr>(files) + kFilesUpdate))(files); }
int ShadersLeft() {
    const Ptr renderer = At<Ptr>(Address::kRenderer);
    return renderer ? At<int>(renderer + kShadersLeft) : 0;
}

// The file system's steps, one after the other, for the time of a picture at most. In between, a moment for what a step waits
// for: the disk and the game's worker threads. (Not SwitchToThread: with other programs at work the turn came back half a
// millisecond later, and there are hundreds of steps.)
void Work(Ptr files) {
    LONGLONG before = Now();
    const LONGLONG until = before + Ticks(kFilesTime);
    for (; Busy(files); before = Now()) {
        Update(files);
        const LONGLONG now = Now();
        ++g_load.steps;
        g_load.inSteps += now - before;
        if (now >= until) return;
        for (const LONGLONG next = now + Ticks(kStepsApart); Now() < next;) YieldProcessor();
    }
}

// One turn of a waiting loop, in the place of its sleep. False: it is to sleep as ever.
bool Turn(Loop loop) {
    const LONGLONG now = Now();
    const Ptr files = At<Ptr>(kFiles);
    const bool known = files && At<Ptr>(files) == kFilesTable, busy = known && Busy(files);
    if (!g_load.turns++) g_load.began = g_lastFrame ? g_lastFrame : now;
    g_load.loops |= 1u << loop;
    if (busy) g_load.filesUntil = now;
    const bool faster = known && g_faster && !Engine::Online();
    g_load.faster = faster;
    g_fasterNow = faster;
    g_lastTurn = now;
    if (!faster) return false;
    if (busy) Work(files);
    // Is it only the clock that the loop still waits for? Then it is back here with everything there already.
    const bool ready = !Busy(files) && (loop == kWaitCheckpoint ||
                                        (loop == kWaitAll && ShadersLeft() == 0 && reinterpret_cast<bool(__cdecl*)()>(Address::CellsReady)()));
    if (ready && g_load.ready && !g_load.leftOut) {
        g_load.leftOut = loop == kWaitAll ? 15 : 3;
        const std::int64_t forward = std::int64_t(g_load.leftOut) * 1000000;
        At<std::int64_t>(kClock) += forward;
        At<std::int64_t>(kFrameClock) += forward;   // (so the next picture's length is what it is)
    }
    g_load.ready = ready;
    // Nothing to do but wait for the drawing thread, and no picture held the loop up: it sleeps, or it would only spin
    const bool idle = !busy && !ready && Now() - g_turnEnded < Ticks(0.002);
    g_turnEnded = Now();
    return !idle;
}

using SleepFn = void(WINAPI*)(DWORD);
SleepFn g_sleep = nullptr;
void WINAPI HookSleep(DWORD milliseconds) {   // (every thread of the process comes by here)
    const Ptr back = reinterpret_cast<Ptr>(_ReturnAddress());
    Loop loop = kNone;
    for (const auto& known : kLoops)
        if (known.back == back) loop = known.loop;
    if (loop == kNone || !Turn(loop)) g_sleep(milliseconds);
}

// ---- the shaders (the drawing thread)
int g_left = 0;   // of the list, after the last picture

// The game has just taken the last of the list, and everything is still set for it: the next ones, just as it does (0x42583B).
// The list is made by the game's thread in one go: it is whole when it is the one of the picture before, less the one taken.
void WarmUpMore(Ptr renderer) {
    int& left = At<int>(renderer + kShadersLeft);
    const int before = std::exchange(g_left, left);
    const LONGLONG now = Now();
    if (left <= 0 || left != before - 1) return;
    if (!g_fasterNow || now - g_lastTurn > Ticks(0.25)) return;   // (no load under way)
    const auto drawnWith = [&](std::size_t what) {
        const Ptr object = At<Ptr>(renderer + what);
        return reinterpret_cast<Ptr(__thiscall*)(Ptr)>(At<Ptr>(At<Ptr>(object) + 0x30))(object);
    };
    while (left > 0 && At<volatile std::uint8_t>(renderer + kWarmUpOn) && Now() - now < Ticks(kShadersTime)) {   // (the game's thread may switch it off)
        const Ptr one = At<Ptr>(renderer + kShaderList) + Ptr(left - 1) * 8;   // {the shader's table, which of it}
        const Ptr second = drawnWith(kWarmUpSecond), first = drawnWith(kWarmUpFirst);
        const Ptr shader = reinterpret_cast<Ptr(__thiscall*)(Ptr, int)>(Address::ShaderOfTable)(At<Ptr>(one), At<int>(one + 4));
        reinterpret_cast<int(__thiscall*)(Ptr, Ptr, Ptr)>(Address::WarmUpShader)(shader, first, second);
        if (left > 0) --left;
        ++g_warmedUp;
    }
    g_left = left;
}

using TargetFn = Ptr(__thiscall*)(Ptr renderer);
TargetFn g_target = nullptr;
Ptr __fastcall HookTarget(Ptr renderer, void*) {   // the picture's target, asked for several times a picture
    if (reinterpret_cast<Ptr>(_ReturnAddress()) == kWarmedUp) WarmUpMore(renderer);
    return g_target(renderer);
}

// ---- once a frame of the main loop: a load, if there was one, is over
void Tick() {
    const LONGLONG now = Now();
    const Load load = std::exchange(g_load, {});
    const int warmedUp = g_warmedUp.exchange(0);
    if (load.turns) {
        g_fasterNow = false;
        const double seconds = Seconds(now - load.began), files = load.filesUntil ? Seconds(load.filesUntil - load.began) : 0.0;
        const char* const what = load.loops & (1u << kWaitCheckpoint) ? " again from the checkpoint" : load.loops & (1u << kWaitAll) ? "" : ", a part of it,";
        char text[256];
        std::snprintf(text, sizeof(text), "%.40s%s in %.1f s: its files %.1f s, %d pictures%s", reinterpret_cast<const char*>(kLevelName), what,
                      seconds, files, load.turns, load.faster ? "" : ", at the game's own pace");
        std::string line = text;
        if (load.steps) {
            std::snprintf(text, sizeof(text), ", %d steps of them ahead (%.1f s in them)", load.steps, Seconds(load.inSteps));
            line += text;
        }
        if (warmedUp) line += ", " + std::to_string(warmedUp) + " shaders ahead of their pictures";
        if (load.leftOut) line += ", without the game's least time of " + std::to_string(load.leftOut) + " s";
        Log::Writef("Loading: %s", line.c_str());
        const std::lock_guard<std::mutex> lock(g_lastLock);
        g_last = "Last load: " + line;
    }
    g_lastFrame = now;
}
}  // namespace

namespace Loading {
void Init() {
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_frequency = frequency.QuadPart;
    g_faster = Settings::GetBool(L"General", L"FasterLoading", true);
    g_available = Engine::Matches({Address::WaitFilesSleep, Address::WaitUnitSleep, Address::WaitPartSleep, Address::WaitAllSleep,
                                   Address::WaitCheckpointSleep, Address::FilesUpdate, Address::CellsReady, Address::ClockNow, Address::FrameTimer},
                                  g_why) &&
                  Engine::AddFrameTick(&Tick);
    if (g_available) {
        const auto target = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Sleep"));
        g_available = target && MH_CreateHook(target, reinterpret_cast<void*>(&HookSleep), reinterpret_cast<void**>(&g_sleep)) == MH_OK;
        if (!g_available) g_why = "the system's Sleep could not be hooked";
    } else if (g_why.empty()) {
        g_why = "no room for it in the game's frame";
    }
    std::string why;
    g_shaders = g_available && Features::HudAvailable() &&
                Engine::Matches({Address::RendererTarget, Address::WarmUpDone, Address::ShaderOfTable, Address::WarmUpShader}, why) &&
                Features::RendererFunctions().Replace(kRendererTarget, Address::RendererTarget, reinterpret_cast<void*>(&HookTarget),
                                                      reinterpret_cast<void**>(&g_target));
    Log::Writef("Loading: %s%s%s", g_available ? (g_faster ? "faster" : "at the game's own pace") : "off: ", g_available ? "" : g_why.c_str(),
                g_available && !g_shaders ? " (the shaders one a picture, as ever)" : "");
}
bool Available() { return g_available; }
std::string Status() {
    if (!g_available) return g_why;
    const std::lock_guard<std::mutex> lock(g_lastLock);
    return g_last;
}
bool Faster() { return g_faster; }
void SetFaster(bool on) {
    g_faster = on;
    Settings::SetBool(L"General", L"FasterLoading", on);
    Log::Writef("Loading: %s from now on", on ? "faster" : "at the game's own pace");
}
}  // namespace Loading
