#include "objects.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "engine.h"

namespace Objects {
namespace {
using Ptr = std::uintptr_t;
using Mem::At;

constexpr Ptr kList = 0x100C0A0;                 // the count, then {name, ...} of 8 bytes, from number 1
constexpr int kTrackers = 0x1F8;                 // Address::kObjectTrackers:
constexpr std::size_t kTrackerBytes = 0x38;      // +0 what is loaded of it, +8 the object, +0xC number, +0xE 1 loading, 2 loaded
constexpr std::size_t kObjectNumber = 0x14, kObjectNeeds = 0x2C, kObjectKind = 0x34, kObjectModels = 0x3A;
constexpr Ptr kKinds = 0xA4F990;                 // "physical", "particle", "enemy", "player": each its name, then its functions
constexpr int kKindCount = 4;
constexpr std::size_t kKindBytes = 0x1C, kKindStart = 0x4;
constexpr Ptr kFiles = 0xB7AC88;                 // the game's file system
constexpr std::size_t kFileExists = 0x8;         // in its function table
}  // namespace

int Count() {
    const Ptr list = At<Ptr>(kList);
    return list ? At<int>(list) : 0;
}
Id NumberOf(const char* name) {
    const Ptr list = At<Ptr>(kList);
    const int count = Count();
    for (int i = 1; i <= count; ++i) {
        const char* its = At<const char*>(list + Ptr(i) * 8);
        if (its && _stricmp(its, name) == 0) return static_cast<Id>(i);
    }
    return 0;
}
const char* NameOf(Id object) {
    const char* name = object && object <= Count() ? At<const char*>(At<Ptr>(kList) + Ptr(object) * 8) : nullptr;
    return name ? name : "?";
}

bool FilesReady() { return At<Ptr>(kFiles) != 0 && At<Ptr>(Address::kCharactersBank) != 0; }
bool HasFile(Id object) {
    const Ptr files = At<Ptr>(kFiles);
    if (!files || !object || object > Count() || !At<const char*>(At<Ptr>(kList) + Ptr(object) * 8)) return false;
    char path[MAX_PATH]{};
    reinterpret_cast<void(__cdecl*)(char*, const char*)>(Address::ObjectFileName)(path, NameOf(object));
    return reinterpret_cast<bool(__thiscall*)(Ptr, const char*)>(At<Ptr>(At<Ptr>(files) + kFileExists))(files, path);
}
bool IsPlayable(Id object) {
    const Ptr bank = At<Ptr>(Address::kCharactersBank);   // (how many, then where their numbers are)
    if (!bank || !object) return false;   // (a list made longer by a mod may have gaps: zeros)
    const auto* const numbers = At<const Id*>(bank + 4);
    for (int i = 0; i < At<std::int16_t>(bank); ++i)
        if (numbers[i] == object) return true;
    return false;
}

Ptr TrackerOf(Id object) {
    for (int i = 0; i < kTrackers; ++i) {
        const Ptr tracker = Address::kObjectTrackers + Ptr(i) * kTrackerBytes;
        if (At<std::uint16_t>(tracker + 0xE) && At<Id>(tracker + 0xC) == object) return tracker;
    }
    return 0;
}
int References(Id object) {
    const Ptr tracker = TrackerOf(object), loaded = tracker ? At<Ptr>(tracker) : 0;
    return loaded ? At<int>(loaded + 0x18) : 0;
}
bool Loaded(Ptr tracker) {
    return tracker && At<std::uint16_t>(tracker + 0xE) == 2 && (!At<Ptr>(tracker) || !At<Ptr>(At<Ptr>(tracker) + 8));
}
bool Ready(Id object) {
    std::vector<Id> all{object};
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Ptr tracker = TrackerOf(all[i]);
        if (!Loaded(tracker)) return false;
        for (auto need = At<const Id*>(At<Ptr>(tracker + 8) + kObjectNeeds); need && *need; ++need)
            if (std::find(all.begin(), all.end(), *need) == all.end()) all.push_back(*need);
    }
    return true;
}
Ptr Get(Id object) {
    const Ptr tracker = TrackerOf(object);
    return Loaded(tracker) ? At<Ptr>(tracker + 8) : 0;
}
int FreeTrackers() {
    int free = 0;
    for (int i = 0; i < kTrackers; ++i) free += At<std::uint16_t>(Address::kObjectTrackers + Ptr(i) * kTrackerBytes + 0xE) == 0;
    return free;
}
int Models(Ptr object) { return object && At<Ptr>(object) ? At<std::int16_t>(object + kObjectModels) : 0; }
bool IsPlayers(Ptr object) {
    const int kind = At<int>(object + kObjectKind);
    return kind >= 0 && kind < kKindCount && At<Ptr>(kKinds + Ptr(kind) * kKindBytes + kKindStart) == Address::PlayerInit;
}

Id Of(Ptr instance) {
    const Ptr object = instance ? At<Ptr>(instance + Engine::kInstanceObject) : 0;
    return object ? At<Id>(object + kObjectNumber) : Id(0);
}
bool InWorld(Id object) {
    for (const Ptr list : kInstanceLists)
        for (Ptr instance = At<Ptr>(list); instance; instance = At<Ptr>(instance + kNextInstance))
            if (Of(instance) == object) return true;
    return false;
}
}  // namespace Objects
