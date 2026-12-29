#include "birth.h"

#include "engine.h"
#include "log.h"
#include "objects.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace Birth {
namespace {
using Ptr = std::uintptr_t;
using Mem::At;

constexpr ULONGLONG kLoadTime = 15000, kSayTime = 3000;   // milliseconds
constexpr int kFreeTrackers = 40;                         // (an object needs up to a dozen others, and the level some more)
constexpr std::size_t kFreeMemory = 160u << 20, kFreePiece = 32u << 20;
constexpr int kFramesAfterLoad = 300;

// (out of the stream unit, position, rotation in radians, what the level's editor said of it, object, which of its models,
// with its effects, two things of online games)
using BirthFn = Ptr(__cdecl*)(int unit, const float* position, const float* rotation, Ptr intro, Ptr object, int model, int effects, int, int);

bool g_available = false;
std::string g_status;
ULONGLONG g_statusUntil = 0;
struct {
    Objects::Id object = 0;   // 0: nothing asked for
    ULONGLONG since = 0;
} g_wanted;

void Say(std::string text, ULONGLONG forHowLong = 0) {
    g_status = std::move(text);
    g_statusUntil = forHowLong ? GetTickCount64() + forHowLong : 0;
}

// ---- the references -------------------------------------------------------------------------------------------------------
// An object stays loaded for as long as something holds a reference to it: the level's units, and here what was born of it.
// Ours is given back once another level has been loaded and none of its instances is left.
struct Held {
    Objects::Id object;
    bool old;   // a level has been loaded since the last birth
};
std::vector<Held> g_held;
int g_framesSinceLoad = 0;

Held* FindHeld(Objects::Id object) {
    const auto it = std::find_if(g_held.begin(), g_held.end(), [&](const Held& h) { return h.object == object; });
    return it == g_held.end() ? nullptr : &*it;
}
bool Hold(Objects::Id object) {
    if (Held* const held = FindHeld(object)) {
        held->old = false;
        return true;
    }
    if (!reinterpret_cast<Ptr(__cdecl*)(int)>(Address::ObjectLoad)(object)) return false;
    g_held.push_back({object, false});
    return true;
}
void LetGo(Objects::Id object) {
    const Ptr tracker = Objects::TrackerOf(object);
    if (tracker && Objects::References(object) > 0) reinterpret_cast<void(__cdecl*)(Ptr)>(Address::ObjectRelease)(tracker);
    std::erase_if(g_held, [&](const Held& h) { return h.object == object; });
}
void GiveBack() {
    if (g_held.empty() || ++g_framesSinceLoad < kFramesAfterLoad) return;
    g_framesSinceLoad = 0;
    for (std::size_t i = g_held.size(); i-- > 0;) {
        const Held held = g_held[i];
        if (!held.old || held.object == g_wanted.object || Objects::InWorld(held.object)) continue;
        LetGo(held.object);
        Log::Writef("Birth: %s given back to the game", Objects::NameOf(held.object));
    }
}
void Watch() {   // (in the loading loops too)
    if (!Engine::Loading()) return;
    g_framesSinceLoad = 0;
    for (Held& held : g_held) held.old = true;
}

// ---- one of them -----------------------------------------------------------------------------------------------------------
void Cancel(const std::string& why) {
    const Objects::Id object = g_wanted.object;
    g_wanted.object = 0;
    if (object && FindHeld(object) && !Objects::InWorld(object)) LetGo(object);
    Say("Birth cancelled: " + why);
    Log::Writef("Birth: cancelled: %s", why.c_str());
}

// The game is a 32-bit program: is there room for some more?
bool MemoryLeft() {
    std::size_t all = 0, largest = 0;
    MEMORY_BASIC_INFORMATION region{};
    for (std::uintptr_t at = 0; VirtualQuery(reinterpret_cast<const void*>(at), &region, sizeof(region));) {
        if (region.State == MEM_FREE) {
            all += region.RegionSize;
            largest = std::max<std::size_t>(largest, region.RegionSize);
        }
        const std::uintptr_t next = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
        if (next <= at) break;
        at = next;
    }
    if (all >= kFreeMemory && largest >= kFreePiece) return true;
    Log::Writef("Birth: %u MB of memory left, %u MB in one piece", unsigned(all >> 20), unsigned(largest >> 20));
    return false;
}

Ptr Make(Ptr stands, Ptr object, bool& failed) {
    alignas(16) float position[4], rotation[4]{};
    std::copy_n(&At<float>(stands + Engine::kInstancePosition), 4, position);
    rotation[2] = At<float>(stands + Engine::kInstanceRotation + 8);   // (upright)
    failed = false;
    __try {
        return reinterpret_cast<BirthFn>(Address::BirthInstance)(At<int>(stands + Engine::kInstanceUnit), position, rotation, 0, object, 0, 1, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        failed = true;
        return 0;
    }
}

void Tick() {
    GiveBack();
    const Objects::Id number = g_wanted.object;
    if (!number) return;
    const std::string name = Objects::NameOf(number);
    if (Engine::Loading()) return Cancel("a level is being loaded");
    if (!Objects::Ready(number)) {
        if (GetTickCount64() - g_wanted.since > kLoadTime) Cancel(name + " did not load");
        return;
    }
    const Ptr object = Objects::Get(number);
    if (!Objects::Models(object)) return Cancel(name + " is a list of the game's, nothing that can stand in a level");
    if (Objects::IsPlayers(object)) return Cancel(name + " is a playable character: F1 and F9 change to those");
    Ptr player = 0, stands = 0;
    if (!Engine::LocalPlayer(player, stands)) return Cancel("no player of this machine is in a level now");
    if (Engine::GamePaused() || Engine::CinematicPlaying()) return Say(name + " comes when the game goes on...");

    g_wanted.object = 0;
    const float* const at = &At<float>(stands + Engine::kInstancePosition);
    Log::Writef("Birth: %s (object %u) at (%.0f, %.0f, %.0f) in unit %d...", name.c_str(), unsigned(number), at[0], at[1], at[2],
                At<int>(stands + Engine::kInstanceUnit));
    bool failed = false;
    const Ptr instance = Make(stands, object, failed);
    if (!instance) return Cancel(failed ? "the game's own function failed on " + name : "the game has no room for another instance");
    Say("Birthed " + name + " as instance #" + std::to_string(At<std::uint32_t>(instance + Engine::kInstanceNumber)), kSayTime);
    Log::Writef("Birth: ... it is instance #%u", At<std::uint32_t>(instance + Engine::kInstanceNumber));
}
}  // namespace

void Init() {
    std::string why;
    g_available = Engine::Matches({Address::BirthInstance, Address::ObjectFileName, Address::ObjectLoad, Address::ObjectRelease}, why);
    if (g_available && !(Engine::AddFrameTick(&Tick) && Engine::AddPumpTick(&Watch))) {
        g_available = false;
        why = "the game's own thread is not known";
    }
    if (!g_available) Say("Unavailable: " + why);
    Log::Writef("Birth: %s%s", g_available ? "ready" : "off: ", why.c_str());
}

bool Available() { return g_available; }
bool Busy() { return g_wanted.object != 0; }

bool Request(const char* nameOrNumber) {
    if (!g_available || Busy() || !nameOrNumber || !*nameOrNumber) return false;
    Objects::Id object = Objects::NumberOf(nameOrNumber);
    if (!object) {
        char* end = nullptr;
        const unsigned long number = std::strtoul(nameOrNumber, &end, 10);
        if (end && !*end && number >= 1 && number <= static_cast<unsigned long>(Objects::Count())) object = static_cast<Objects::Id>(number);
    }
    const auto refuse = [](const std::string& why) {
        Cancel(why);
        return false;
    };
    if (!object) return refuse(std::string("the game has no object \"") + nameOrNumber + "\"");
    const std::string name = Objects::NameOf(object);
    if (Objects::IsPlayable(object)) return refuse(name + " is a playable character: F1 and F9 change to those");
    if (Engine::Online()) return refuse("not in a game with players on other machines");
    Ptr player = 0, instance = 0;
    if (!Engine::LocalPlayer(player, instance)) return refuse("no player of this machine is in a level now");
    const bool ready = Objects::Ready(object);
    if (!ready) {
        if (!Objects::HasFile(object)) return refuse(name + " is in the game's list, but has no file");
        if (Objects::FreeTrackers() < kFreeTrackers) return refuse("too many objects are loaded already");
        if (!MemoryLeft()) return refuse("the game has too little memory left for " + name);
    }
    if (!Hold(object)) return refuse(name + " could not be loaded");
    g_wanted = {object, GetTickCount64()};
    Say(ready ? "Birthing " + name + "..." : "Loading " + name + "...");
    if (!ready) Log::Writef("Birth: %s (object %u) is not in this level: its file is asked for", name.c_str(), unsigned(object));
    return true;
}

std::string Status() {
    if (g_statusUntil && GetTickCount64() > g_statusUntil) Say("");
    return g_status;
}

const std::vector<Choice>& Choices() {
    static std::vector<Choice> choices;
    static int count = 0;
    if (g_available && Objects::Count() != count && Objects::FilesReady()) {
        count = Objects::Count();
        choices.clear();
        for (int i = 1; i <= count; ++i) {
            const auto object = static_cast<Objects::Id>(i);
            const Ptr loaded = Objects::Get(object);
            if (Objects::IsPlayable(object) || !Objects::HasFile(object) || (loaded && !Objects::Models(loaded))) continue;
            choices.push_back({object, Objects::NameOf(object)});
        }
    }
    return choices;
}
}  // namespace Birth
