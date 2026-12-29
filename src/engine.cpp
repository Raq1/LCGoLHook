#include "engine.h"

#include "game.h"
#include "log.h"

#include <MinHook.h>
#include <intrin.h>

#include <atomic>
#include <cstring>

namespace Engine {
namespace {
struct Expected {
    const char* name;
    std::uint32_t address;
    bool hooked;
    std::uint8_t bytes[16];
    bool matches;
};
#define EXPECTED(name, hooked, ...) {#name, Address::name, hooked, {__VA_ARGS__}, false},
Expected g_expected[] = {
#include "expected.inc"
};
#undef EXPECTED

Expected* Find(std::uint32_t address) {
    for (Expected& e : g_expected)
        if (e.address == address) return &e;
    return nullptr;
}

struct Ticks {
    static constexpr int kMost = 16;
    void (*list[kMost])() = {};
    std::atomic_int count{0};
    void Run() const {
        const int n = count.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i) list[i]();
    }
    bool Add(void (*tick)()) {
        const int n = count.load(std::memory_order_relaxed);
        if (n >= kMost) {
            Log::Write("Engine: no room for one more tick: a feature will not run");
            return false;
        }
        list[n] = tick;
        count.store(n + 1, std::memory_order_release);
        return true;
    }
};
Ticks g_pumpTicks, g_frameTicks;
std::atomic_uint32_t g_frameThread{0};

// The window's messages, read once a turn of the main loop, at the end of its update (0x7A3B50: the frame before is done, the
// next one has not begun), and of the loops that wait for a load (0x5AF540, 0x5C7D80).
using PumpFn = bool(__cdecl*)(float seconds);
PumpFn g_pump = nullptr;
constexpr std::uintptr_t kPumpedByMainLoop = 0x7A3C8C;
void (*g_beforePump)() = nullptr;
void (*g_afterPump)() = nullptr;
bool (*g_pumpAgain)() = nullptr;
bool __cdecl HookPump(float seconds) {
    const bool mainLoop = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == kPumpedByMainLoop;
    do {
        if (g_beforePump) g_beforePump();
        const bool goesOn = g_pump(seconds);
        if (g_afterPump) g_afterPump();
        if (!goesOn) return false;   // (the game ends)
    } while (g_pumpAgain && g_pumpAgain());
    if (!g_frameThread.load(std::memory_order_relaxed)) {
        g_frameThread.store(GetCurrentThreadId(), std::memory_order_release);
        Log::Writef("Engine: the game's frames run on thread %u", unsigned(GetCurrentThreadId()));
    }
    g_pumpTicks.Run();
    if (mainLoop) g_frameTicks.Run();
    return true;
}

template <class R, class... Args>
R CallVirtual(std::uintptr_t object, std::size_t offset, Args... args) {
    using Fn = R(__thiscall*)(void*, Args...);
    const Fn fn = Mem::At<Fn>(Mem::At<std::uintptr_t>(object) + offset);
    return fn(reinterpret_cast<void*>(object), args...);
}
}  // namespace

bool Init() {
    if (!Game::SteamBuild()) {
        Log::Writef("Engine: not the lcgol.exe LCGoLHook knows (time stamp %08X, loaded at %08X; expected %08X at %08X)",
                    unsigned(Game::TimeStamp()), unsigned(Game::Base()), unsigned(Game::kSteamTimeStamp), unsigned(Game::kImageBase));
        return false;
    }
    int found = 0;
    for (Expected& e : g_expected) {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(e.address));
        e.matches = Game::Readable(bytes, sizeof(e.bytes)) && std::memcmp(bytes, e.bytes, sizeof(e.bytes)) == 0;
        if (e.matches) ++found;
        else Log::Writef("Engine: %s (%08X) is not as in Steam's lcgol.exe: what needs it stays off", e.name, unsigned(e.address));
    }
    Log::Writef("Engine: %d of %d game functions as expected", found, int(std::size(g_expected)));
    if (!Hook(Address::Pump, reinterpret_cast<void*>(&HookPump), reinterpret_cast<void**>(&g_pump))) {
        Log::Write("Engine: the game's main loop could not be hooked: every feature stays off");
        return false;
    }
    return true;
}

bool Matches(std::uint32_t address) {
    const Expected* e = Find(address);
    return e && e->matches;
}

bool Matches(std::initializer_list<std::uint32_t> addresses, std::string& why) {
    for (const std::uint32_t address : addresses) {
        const Expected* e = Find(address);
        if (e && e->matches) continue;
        why = std::string("the game's ") + (e ? e->name : "function") + " is not as in Steam's lcgol.exe";
        return false;
    }
    return true;
}

bool Hook(std::uint32_t address, void* detour, void** original) {
    const Expected* e = Find(address);
    if (!e || !e->matches) return false;
    if (!e->hooked) {   // (it may lie in code the game checks)
        Log::Writef("Engine: %s is only ever called, never hooked", e->name);
        return false;
    }
    const MH_STATUS status = MH_CreateHook(reinterpret_cast<void*>(static_cast<std::uintptr_t>(address)), detour, original);
    if (status != MH_OK) Log::Writef("Engine: %s could not be hooked (%s)", e->name, MH_StatusToString(status));
    return status == MH_OK;
}

void EnableHooks() {
    const MH_STATUS status = MH_EnableHook(MH_ALL_HOOKS);
    if (status != MH_OK) Log::Writef("Engine: the hooks could not be set (%s)", MH_StatusToString(status));
}

bool FunctionTable::Make(std::uint32_t table, std::size_t count, const char* name) {
    ready_ = false;
    if (count > kMost || !Game::Readable(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(table - 4)), (count + 1) * 4)) return false;
    std::memcpy(entries_, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(table - 4)), (count + 1) * 4);
    table_ = table;
    count_ = count;
    name_ = name;
    ready_ = true;
    return true;
}
bool FunctionTable::Replace(std::size_t offset, std::uint32_t expected, void* detour, void** original) {
    const std::size_t i = offset / 4;
    if (!ready_ || i >= count_ || entries_[i + 1] != expected || !Matches(expected)) {
        Log::Writef("Engine: %s's function table is not as in Steam's lcgol.exe", name_);
        ready_ = false;
        return false;
    }
    *original = reinterpret_cast<void*>(static_cast<std::uintptr_t>(expected));
    entries_[i + 1] = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(detour));
    return true;
}
bool FunctionTable::PutInto(std::uintptr_t object) const {
    if (!ready_ || !object) return false;
    const auto copy = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&entries_[1]));
    std::uint32_t now = 0;
    if (!Mem::Read(object, now)) return false;
    if (now == copy) return true;
    return now == table_ && Mem::Write(object, copy);
}

bool AddFrameTick(void (*tick)()) { return g_frameTicks.Add(tick); }
bool AddPumpTick(void (*tick)()) { return g_pumpTicks.Add(tick); }
void AroundPump(void (*before)(), void (*after)()) {
    g_beforePump = before;
    g_afterPump = after;
}
void PumpAgain(bool (*again)()) { g_pumpAgain = again; }
std::uint32_t FrameThread() { return g_frameThread.load(std::memory_order_acquire); }

std::uintptr_t PlayerManager() { return Mem::At<std::uintptr_t>(Address::kPlayerManager); }
int PlayerCount() {
    const std::uintptr_t manager = PlayerManager();
    int count = 0;
    return manager && Mem::Read(manager + 4, count) && count > 0 && count <= 8 ? count : 0;
}
std::uintptr_t PlayerAt(int index) {
    if (index < 0 || index >= PlayerCount()) return 0;
    std::uintptr_t list = 0, player = 0;
    if (!Mem::Read(PlayerManager() + 0xC, list) || !list || !Mem::Read(list + std::uintptr_t(index) * 4, player)) return 0;
    return player;
}
bool LocalPlayer(std::uintptr_t& player, std::uintptr_t& instance) {
    const int count = PlayerCount();
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t candidate = PlayerAt(i);
        int controller = -1;
        std::uintptr_t its = 0;
        if (!candidate || !Mem::Read(candidate + kPlayerController, controller) || controller < 0 ||
            !Mem::Read(candidate + kPlayerInstance, its) || !its)
            continue;
        player = candidate;
        instance = its;
        return true;
    }
    return false;
}
bool IsPlayerDead(std::uintptr_t player) {
    std::uint32_t flags = 0, flags2 = 0;
    return !player || !Mem::Read(player + kPlayerFlags, flags) || !Mem::Read(player + kPlayerFlags2, flags2) || (flags & 0x208) ||
           (flags2 & 0x10000);
}
std::uintptr_t CameraManagerOf(std::uintptr_t player) {
    if (Mem::At<std::uint32_t>(Address::kGameFlags) & 0x100000) return Mem::At<std::uintptr_t>(Address::kSharedCamera);
    std::uintptr_t manager = 0;
    return player && Mem::Read(player + kPlayerCamera, manager) ? manager : 0;
}

bool Online() {
    if (!Matches(Address::OnlineSession)) return false;
    __try {
        const std::uintptr_t session = reinterpret_cast<std::uintptr_t(__cdecl*)()>(Address::OnlineSession)();
        return session && (CallVirtual<bool>(session, 0x4C) || CallVirtual<bool>(session, 0x44));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CinematicPlaying() {
    const std::uintptr_t handler = Mem::At<std::uintptr_t>(Address::kCinematicHandler);
    if (!handler || !Matches(Address::CinematicActive)) return false;
    __try {
        return reinterpret_cast<bool(__thiscall*)(void*)>(Address::CinematicActive)(reinterpret_cast<void*>(handler));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool GamePaused() {
    return Mem::At<std::uint8_t>(Address::kGameMode) == 6 || (Mem::At<std::uint32_t>(Address::kPauseFlags) & 0x10000000) != 0;
}
bool WorldFrozen() { return (Mem::At<std::uint32_t>(Address::kStreamFlags) & 0x1000) != 0; }
bool Loading() { return (Mem::At<std::uint32_t>(Address::kStreamFlags) & 0x280000) != 0; }
float RealFrameSeconds() {
    const std::uint32_t microseconds = Mem::At<std::uint32_t>(Address::kRawElapsed);
    return microseconds > 1000000 ? 1.0f : float(microseconds) * 1.0e-6f;
}
}  // namespace Engine
